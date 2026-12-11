#include "DspGraph.h"
#include "SafetyLimiter.h"
#include <cmath>
#include <algorithm>
#include <unordered_map>

namespace vvst
{

namespace
{
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

inline float dbToGain (float db) noexcept
{
    return std::pow (10.0f, std::clamp (db, -96.0f, 36.0f) * 0.05f);
}

inline float midiToHz (float midiNote) noexcept
{
    return 440.0f * std::pow (2.0f, (midiNote - 69.0f) / 12.0f);
}

inline float polyBlep (float t, float dt) noexcept
{
    if (dt <= 0.0f) return 0.0f;
    if (t < dt)
    {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt)
    {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

inline float hermiteRead (const std::vector<float>& buf, int mask, float readPos) noexcept
{
    const int size = mask + 1;
    while (readPos < 0.0f) readPos += static_cast<float> (size);
    const int i1 = static_cast<int> (std::floor (readPos)) & mask;
    const float frac = readPos - std::floor (readPos);
    const int i0 = (i1 - 1) & mask;
    const int i2 = (i1 + 1) & mask;
    const int i3 = (i1 + 2) & mask;

    const float y0 = buf[static_cast<size_t> (i0)];
    const float y1 = buf[static_cast<size_t> (i1)];
    const float y2 = buf[static_cast<size_t> (i2)];
    const float y3 = buf[static_cast<size_t> (i3)];

    const float c0 = y1;
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * frac + c2) * frac + c1) * frac + c0;
}

enum class NodeKind
{
    Osc, Noise, Adsr, Lfo, EnvFollower,
    Svf, Biquad, Comb, Formant,
    Saturator, Bitcrush, Waveshaper,
    Delay, Chorus, Phaser, Reverb, Granular,
    Compressor, Gate, Stereo, Gain, RingMod
};

NodeKind parseNodeKind (const juce::String& t)
{
    if (t == "osc") return NodeKind::Osc;
    if (t == "noise") return NodeKind::Noise;
    if (t == "adsr") return NodeKind::Adsr;
    if (t == "lfo") return NodeKind::Lfo;
    if (t == "env_follower") return NodeKind::EnvFollower;
    if (t == "svf") return NodeKind::Svf;
    if (t == "biquad") return NodeKind::Biquad;
    if (t == "comb") return NodeKind::Comb;
    if (t == "formant") return NodeKind::Formant;
    if (t == "saturator") return NodeKind::Saturator;
    if (t == "bitcrush") return NodeKind::Bitcrush;
    if (t == "waveshaper") return NodeKind::Waveshaper;
    if (t == "delay") return NodeKind::Delay;
    if (t == "chorus") return NodeKind::Chorus;
    if (t == "phaser") return NodeKind::Phaser;
    if (t == "reverb") return NodeKind::Reverb;
    if (t == "granular") return NodeKind::Granular;
    if (t == "compressor") return NodeKind::Compressor;
    if (t == "gate") return NodeKind::Gate;
    if (t == "stereo") return NodeKind::Stereo;
    if (t == "ringmod") return NodeKind::RingMod;
    return NodeKind::Gain;
}

struct CompiledBinding
{
    int slot = -1; // -1 => constant
    float constantValue = 0.0f;
    float scale = 1.0f;
    float offset = 0.0f;
    int enumValue = 0;
    bool present = false;

    inline float eval (const std::array<float, kMaxAutomatableSlots>& realParams, float fallback) const noexcept
    {
        if (! present) return fallback;
        if (slot >= 0 && slot < kMaxAutomatableSlots)
            return realParams[static_cast<size_t> (slot)] * scale + offset;
        return constantValue;
    }
};

struct SvfFilterState
{
    float ic1eq = 0.0f;
    float ic2eq = 0.0f;

    inline float process (float v0, float cutoffHz, float res01, int mode, float sr) noexcept
    {
        const float fc = std::clamp (cutoffHz, 20.0f, sr * 0.45f);
        const float g = std::tan (kPi * fc / sr);
        const float k = 2.0f - 1.96f * std::clamp (res01, 0.0f, 0.99f);
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;

        const float v3 = v0 - ic2eq;
        const float v1 = a1 * ic1eq + a2 * v3;
        const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
        ic1eq = SafetyLimiter::sanitize (2.0f * v1 - ic1eq);
        ic2eq = SafetyLimiter::sanitize (2.0f * v2 - ic2eq);

        switch (mode)
        {
            case 1: return v0 - k * v1 - v2; // HP
            case 2: return v1;               // BP
            case 3: return v0 - k * v1;      // Notch
            case 4: return v0 - k * v1 - 2.0f * v2; // Peak
            default: return v2;              // LP
        }
    }
};

struct BiquadState
{
    float z1 = 0.0f, z2 = 0.0f;
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float lastFreq = -1.0f, lastQ = -1.0f, lastGain = -999.0f;
    int lastMode = -1;

    void updateIfNeeded (float freq, float q, float gainDb, int mode, float sr) noexcept
    {
        freq = std::clamp (freq, 20.0f, sr * 0.46f);
        q = std::clamp (q, 0.1f, 24.0f);
        gainDb = std::clamp (gainDb, -24.0f, 24.0f);
        if (std::abs (freq - lastFreq) < 0.05f && std::abs (q - lastQ) < 0.002f
            && std::abs (gainDb - lastGain) < 0.02f && mode == lastMode)
            return;

        lastFreq = freq; lastQ = q; lastGain = gainDb; lastMode = mode;
        const float w0 = kTwoPi * freq / sr;
        const float cosW0 = std::cos (w0);
        const float sinW0 = std::sin (w0);
        const float alpha = sinW0 / (2.0f * q);
        const float A = std::pow (10.0f, gainDb / 40.0f);

        float nb0 = 1.0f, nb1 = 0.0f, nb2 = 0.0f, na0 = 1.0f, na1 = 0.0f, na2 = 0.0f;
        switch (mode)
        {
            case 0: // LP
                nb0 = (1.0f - cosW0) * 0.5f; nb1 = 1.0f - cosW0; nb2 = nb0;
                na0 = 1.0f + alpha; na1 = -2.0f * cosW0; na2 = 1.0f - alpha;
                break;
            case 1: // HP
                nb0 = (1.0f + cosW0) * 0.5f; nb1 = -(1.0f + cosW0); nb2 = nb0;
                na0 = 1.0f + alpha; na1 = -2.0f * cosW0; na2 = 1.0f - alpha;
                break;
            case 2: // BP
                nb0 = alpha; nb1 = 0.0f; nb2 = -alpha;
                na0 = 1.0f + alpha; na1 = -2.0f * cosW0; na2 = 1.0f - alpha;
                break;
            case 3: // Notch
                nb0 = 1.0f; nb1 = -2.0f * cosW0; nb2 = 1.0f;
                na0 = 1.0f + alpha; na1 = -2.0f * cosW0; na2 = 1.0f - alpha;
                break;
            case 4: // Peak
                nb0 = 1.0f + alpha * A; nb1 = -2.0f * cosW0; nb2 = 1.0f - alpha * A;
                na0 = 1.0f + alpha / A; na1 = -2.0f * cosW0; na2 = 1.0f - alpha / A;
                break;
            case 5: // LowShelf
            {
                const float twoSqrtAAlpha = 2.0f * std::sqrt (A) * alpha;
                nb0 = A * ((A + 1.0f) - (A - 1.0f) * cosW0 + twoSqrtAAlpha);
                nb1 = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * cosW0);
                nb2 = A * ((A + 1.0f) - (A - 1.0f) * cosW0 - twoSqrtAAlpha);
                na0 = (A + 1.0f) + (A - 1.0f) * cosW0 + twoSqrtAAlpha;
                na1 = -2.0f * ((A - 1.0f) + (A + 1.0f) * cosW0);
                na2 = (A + 1.0f) + (A - 1.0f) * cosW0 - twoSqrtAAlpha;
                break;
            }
            case 6: // HighShelf
            {
                const float twoSqrtAAlpha = 2.0f * std::sqrt (A) * alpha;
                nb0 = A * ((A + 1.0f) + (A - 1.0f) * cosW0 + twoSqrtAAlpha);
                nb1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cosW0);
                nb2 = A * ((A + 1.0f) + (A - 1.0f) * cosW0 - twoSqrtAAlpha);
                na0 = (A + 1.0f) - (A - 1.0f) * cosW0 + twoSqrtAAlpha;
                na1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * cosW0);
                na2 = (A + 1.0f) - (A - 1.0f) * cosW0 - twoSqrtAAlpha;
                break;
            }
            default: // Allpass
                nb0 = 1.0f - alpha; nb1 = -2.0f * cosW0; nb2 = 1.0f + alpha;
                na0 = 1.0f + alpha; na1 = -2.0f * cosW0; na2 = 1.0f - alpha;
                break;
        }
        const float invA0 = 1.0f / std::max (1e-6f, na0);
        b0 = nb0 * invA0; b1 = nb1 * invA0; b2 = nb2 * invA0;
        a1 = na1 * invA0; a2 = na2 * invA0;
    }

    inline float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = SafetyLimiter::sanitize (b1 * x - a1 * y + z2);
        z2 = SafetyLimiter::sanitize (b2 * x - a2 * y);
        return y;
    }
};

struct RuntimeNode
{
    juce::String id;
    NodeKind kind = NodeKind::Gain;
    std::vector<int> inputNodeIndices; // -1 means external audio input; empty means previous node
    bool bypassed = false;
    float baseMix = 1.0f;

    // Pre-resolved common bindings for fast O(1) audio-thread access
    CompiledBinding pWave, pWaveSelect, pDetune, pOctave, pSemi, pLevel, pPw, pFmRatio, pFmIndex;
    CompiledBinding pColor;
    CompiledBinding pAttackMs, pDecayMs, pSustain, pReleaseMs;
    CompiledBinding pRate, pDepth, pPhase, pSyncDiv;
    CompiledBinding pMode, pCutoff, pRes, pFreq, pQ, pGainDb, pVowel;
    CompiledBinding pDrive, pAsymmetry, pBits, pDownsample, pFold, pHarm2, pHarm3;
    CompiledBinding pTimeMs, pFeedback, pDamping, pPingPong, pMix;
    CompiledBinding pSize, pShimmer, pFreeze, pWidth, pPan, pBassMonoHz, pHaasMs;
    CompiledBinding pThreshDb, pRatio, pMakeupDb, pGrainMs, pReverse, pStutter;

    // Runtime audio state (allocated in compile())
    float oscPhases[5] = { 0.0f, 0.13f, 0.37f, 0.61f, 0.83f };
    float fmModPhase = 0.0f;
    uint32_t rngState = 0x12345678u;
    float pinkB[7] = {};

    // ADSR state
    int adsrStage = 0; // 0 idle, 1 attack, 2 decay, 3 sustain, 4 release
    float adsrVal = 0.0f;

    // LFO / EnvFollower state
    float lfoPhase = 0.0f;
    float lfoHoldVal = 0.0f;
    float envVal = 0.0f;
    float lastModOut = 0.0f;

    // Filter states (stereo)
    SvfFilterState svf[2];
    SvfFilterState formantSvf[2][3];
    BiquadState biquad[2];
    BiquadState bassMonoLp[2];
    BiquadState bassMonoHp[2];

    // Bitcrush state
    float crushHold[2] = { 0.0f, 0.0f };
    float crushCounter = 0.0f;

    // Delay / Comb / Chorus / Haas / Granular buffers
    std::vector<float> delayBufL, delayBufR;
    int delayMask = 0;
    int delayWriteIdx = 0;
    float delayDampState[2] = { 0.0f, 0.0f };

    // Phaser allpass states (6 stages stereo)
    float phaserAp[2][6] = {};
    float phaserFb[2] = { 0.0f, 0.0f };

    // Reverb 4x4 FDN buffers + shimmer pitch buffer
    std::vector<float> revLines[4];
    int revWrite[4] = {};
    float revDamp[4] = {};
    std::vector<float> shimmerBuf;
    int shimmerWrite = 0;
    float shimmerReadA = 0.0f;
    float shimmerReadB = 1024.0f;

    // Granular state
    float grainReadPos = 0.0f;
    int grainSampleCounter = 0;

    // Compressor / Gate envelope
    float dynEnv = 0.0f;

    // Ring mod phase
    float ringPhase = 0.0f;

    // Last stereo output of this node (for DAG inputs)
    float outL = 0.0f;
    float outR = 0.0f;

    // Per-sample accumulated modulation deltas
    float modCutoff = 0.0f;
    float modRes = 0.0f;
    float modTimeMs = 0.0f;
    float modDrive = 0.0f;
    float modGainDb = 0.0f;
    float modPan = 0.0f;
    float modPitchSemi = 0.0f;
    float modLevel = 0.0f;
    float modVowel = 0.0f;

    void clearModDeltas() noexcept
    {
        modCutoff = modRes = modTimeMs = modDrive = modGainDb = modPan = modPitchSemi = modLevel = modVowel = 0.0f;
    }

    inline float nextRandBi() noexcept
    {
        rngState = rngState * 1664525u + 1013904223u;
        return static_cast<float> (static_cast<int32_t> (rngState)) * (1.0f / 2147483648.0f);
    }

    void allocateBuffers (double sr)
    {
        const int maxDelayPow2 = 1 << 18; // 262144 samples (~5.4s @ 48kHz)
        if (kind == NodeKind::Delay || kind == NodeKind::Granular)
        {
            delayBufL.assign (static_cast<size_t> (maxDelayPow2), 0.0f);
            delayBufR.assign (static_cast<size_t> (maxDelayPow2), 0.0f);
            delayMask = maxDelayPow2 - 1;
        }
        else if (kind == NodeKind::Chorus || kind == NodeKind::Comb || kind == NodeKind::Stereo)
        {
            constexpr int smallPow2 = 1 << 14; // 16384 samples (~340 ms)
            delayBufL.assign (smallPow2, 0.0f);
            delayBufR.assign (smallPow2, 0.0f);
            delayMask = smallPow2 - 1;
        }
        else if (kind == NodeKind::Reverb)
        {
            // Prime delay lengths scaled to sample rate for dense non-metallic FDN tail
            const double scale = sr / 44100.0;
            const int baseLens[4] = { 1687, 2113, 2719, 3463 };
            for (int i = 0; i < 4; ++i)
            {
                const int len = std::max (64, static_cast<int> (std::round (baseLens[i] * scale)));
                revLines[i].assign (static_cast<size_t> (len), 0.0f);
                revWrite[i] = 0;
                revDamp[i] = 0.0f;
            }
            shimmerBuf.assign (4096, 0.0f);
            shimmerWrite = 0;
            shimmerReadA = 0.0f;
            shimmerReadB = 2048.0f;
        }
    }
};

enum class ModTargetField { Cutoff, Res, TimeMs, Drive, GainDb, Pan, PitchSemi, Level, Vowel };
enum class ModSourceKind { FxNode, VoiceNode, Velocity, ModWheel, NotePitch };

struct CompiledModRoute
{
    ModSourceKind srcKind = ModSourceKind::FxNode;
    int srcNodeIdx = -1;
    bool targetIsVoice = false;
    int targetNodeIdx = -1;
    ModTargetField targetField = ModTargetField::Cutoff;
    float baseAmount = 0.0f;
    int amountParamSlot = -1;
    bool bipolar = true;
};

int parseWaveEnum (const juce::String& s)
{
    const auto w = s.toLowerCase().trim();
    if (w == "sine" || w == "sin") return 0;
    if (w == "saw" || w == "sawtooth") return 1;
    if (w == "square" || w == "sqr") return 2;
    if (w == "triangle" || w == "tri") return 3;
    if (w == "pulse" || w == "pwm") return 4;
    if (w == "supersaw" || w == "unison") return 5;
    if (w == "fm") return 6;
    if (w == "sample_hold" || w == "sh" || w == "random") return 4;
    return 1;
}

int parseFilterModeEnum (const juce::String& s)
{
    const auto m = s.toLowerCase().trim();
    if (m == "hp" || m == "highpass") return 1;
    if (m == "bp" || m == "bandpass") return 2;
    if (m == "notch" || m == "bandstop") return 3;
    if (m == "peak" || m == "bell") return 4;
    if (m == "lowshelf" || m == "ls") return 5;
    if (m == "highshelf" || m == "hs") return 6;
    if (m == "allpass" || m == "ap") return 7;
    return 0; // lp
}

int parseSatModeEnum (const juce::String& s)
{
    const auto m = s.toLowerCase().trim();
    if (m == "tube" || m == "warm") return 1;
    if (m == "tape" || m == "cassette") return 2;
    if (m == "hard" || m == "clip") return 3;
    if (m == "fold" || m == "wavefold") return 4;
    if (m == "rectify" || m == "rect") return 5;
    return 0; // soft tanh
}

int parseNoiseColorEnum (const juce::String& s)
{
    const auto c = s.toLowerCase().trim();
    if (c == "pink") return 1;
    if (c == "vinyl" || c == "crackle" || c == "dust") return 2;
    return 0; // white
}

ModTargetField parseModTargetField (const juce::String& p)
{
    const auto k = p.toLowerCase().trim();
    if (k == "cutoff" || k == "freq" || k == "frequency") return ModTargetField::Cutoff;
    if (k == "res" || k == "resonance" || k == "q") return ModTargetField::Res;
    if (k == "timems" || k == "time" || k == "delayms") return ModTargetField::TimeMs;
    if (k == "drive" || k == "grit") return ModTargetField::Drive;
    if (k == "gaindb" || k == "gain") return ModTargetField::GainDb;
    if (k == "pan") return ModTargetField::Pan;
    if (k == "pitch" || k == "semi" || k == "detune") return ModTargetField::PitchSemi;
    if (k == "vowel" || k == "morph") return ModTargetField::Vowel;
    return ModTargetField::Level;
}

CompiledBinding compileBinding (const DspNodeSpec& nodeSpec, const PluginSpec& spec,
                                const juce::String& key, const juce::String& alias = {})
{
    CompiledBinding out;
    auto it = nodeSpec.params.find (key);
    if (it == nodeSpec.params.end() && alias.isNotEmpty())
        it = nodeSpec.params.find (alias);
    if (it == nodeSpec.params.end())
        return out;

    const auto& src = it->second;
    out.present = true;
    if (src.isBoundToParam)
    {
        out.slot = spec.findSlotForParamId (src.paramId);
        out.scale = src.scale;
        out.offset = src.offset;
    }
    else
    {
        out.constantValue = src.constantValue;
        if (src.stringValue.isNotEmpty())
        {
            if (key == "wave" || key == "waveform")
                out.enumValue = parseWaveEnum (src.stringValue);
            else if (key == "mode")
                out.enumValue = (nodeSpec.type == "saturator") ? parseSatModeEnum (src.stringValue)
                                                               : parseFilterModeEnum (src.stringValue);
            else if (key == "color")
                out.enumValue = parseNoiseColorEnum (src.stringValue);
        }
        else
        {
            out.enumValue = static_cast<int> (std::round (src.constantValue));
        }
    }
    return out;
}

RuntimeNode compileNode (const DspNodeSpec& nSpec, const PluginSpec& spec,
                         const std::unordered_map<juce::String, int>& idMap, double sr)
{
    RuntimeNode n;
    n.id = nSpec.id;
    n.kind = parseNodeKind (nSpec.type);
    n.bypassed = nSpec.bypassed;
    n.baseMix = nSpec.mix;
    n.rngState = static_cast<uint32_t> (nSpec.id.hashCode()) ^ 0x9E3779B9u;

    for (const auto& inId : nSpec.inputs)
    {
        if (inId.equalsIgnoreCase ("in") || inId.equalsIgnoreCase ("input"))
            n.inputNodeIndices.push_back (-1);
        else
        {
            auto it = idMap.find (inId);
            if (it != idMap.end())
                n.inputNodeIndices.push_back (it->second);
        }
    }

    n.pWave       = compileBinding (nSpec, spec, "wave", "waveform");
    n.pWaveSelect = compileBinding (nSpec, spec, "waveSelect");
    n.pDetune     = compileBinding (nSpec, spec, "detuneCents", "detune");
    n.pOctave     = compileBinding (nSpec, spec, "octave");
    n.pSemi       = compileBinding (nSpec, spec, "semi", "semitones");
    n.pLevel      = compileBinding (nSpec, spec, "level", "amp");
    n.pPw         = compileBinding (nSpec, spec, "pw", "pulseWidth");
    n.pFmRatio    = compileBinding (nSpec, spec, "fmRatio");
    n.pFmIndex    = compileBinding (nSpec, spec, "fmIndex");
    n.pColor      = compileBinding (nSpec, spec, "color");
    n.pAttackMs   = compileBinding (nSpec, spec, "attackMs", "attack");
    n.pDecayMs    = compileBinding (nSpec, spec, "decayMs", "decay");
    n.pSustain    = compileBinding (nSpec, spec, "sustain");
    n.pReleaseMs  = compileBinding (nSpec, spec, "releaseMs", "release");
    n.pRate       = compileBinding (nSpec, spec, "rate", "freq");
    n.pDepth      = compileBinding (nSpec, spec, "depth");
    n.pPhase      = compileBinding (nSpec, spec, "phase");
    n.pSyncDiv    = compileBinding (nSpec, spec, "syncDiv");
    n.pMode       = compileBinding (nSpec, spec, "mode");
    n.pCutoff     = compileBinding (nSpec, spec, "cutoff", "freq");
    n.pRes        = compileBinding (nSpec, spec, "resonance", "res");
    n.pFreq       = compileBinding (nSpec, spec, "freq", "frequency");
    n.pQ          = compileBinding (nSpec, spec, "q", "Q");
    n.pGainDb     = compileBinding (nSpec, spec, "gainDb", "gain");
    n.pVowel      = compileBinding (nSpec, spec, "vowel", "morph");
    n.pDrive      = compileBinding (nSpec, spec, "drive");
    n.pAsymmetry  = compileBinding (nSpec, spec, "asymmetry");
    n.pBits       = compileBinding (nSpec, spec, "bits", "bitDepth");
    n.pDownsample = compileBinding (nSpec, spec, "downsample", "rateReduce");
    n.pFold       = compileBinding (nSpec, spec, "fold");
    n.pHarm2      = compileBinding (nSpec, spec, "harm2");
    n.pHarm3      = compileBinding (nSpec, spec, "harm3");
    n.pTimeMs     = compileBinding (nSpec, spec, "timeMs", "time");
    n.pFeedback   = compileBinding (nSpec, spec, "feedback", "fb");
    n.pDamping    = compileBinding (nSpec, spec, "damping", "damp");
    n.pPingPong   = compileBinding (nSpec, spec, "pingPong");
    n.pMix        = compileBinding (nSpec, spec, "mix");
    n.pSize       = compileBinding (nSpec, spec, "size", "roomSize");
    n.pShimmer    = compileBinding (nSpec, spec, "shimmer");
    n.pFreeze     = compileBinding (nSpec, spec, "freeze");
    n.pWidth      = compileBinding (nSpec, spec, "width");
    n.pPan        = compileBinding (nSpec, spec, "pan");
    n.pBassMonoHz = compileBinding (nSpec, spec, "bassMonoHz");
    n.pHaasMs     = compileBinding (nSpec, spec, "haasMs");
    n.pThreshDb   = compileBinding (nSpec, spec, "thresholdDb", "threshold");
    n.pRatio      = compileBinding (nSpec, spec, "ratio");
    n.pMakeupDb   = compileBinding (nSpec, spec, "makeupDb", "makeup");
    n.pGrainMs    = compileBinding (nSpec, spec, "grainMs");
    n.pReverse    = compileBinding (nSpec, spec, "reverse");
    n.pStutter    = compileBinding (nSpec, spec, "stutter");

    n.allocateBuffers (sr);
    return n;
}

void processNodeSample (RuntimeNode& n, float inL, float inR,
                        const std::array<float, kMaxAutomatableSlots>& realParams,
                        float sr, float voiceFreqHz, float voiceVel, bool voiceGate,
                        double bpm, bool& outVoiceAlive) noexcept
{
    if (n.bypassed)
    {
        n.outL = inL;
        n.outR = inR;
        return;
    }

    const float mix = n.pMix.present ? std::clamp (n.pMix.eval (realParams, n.baseMix), 0.0f, 1.0f) : n.baseMix;
    float wL = inL;
    float wR = inR;

    switch (n.kind)
    {
        case NodeKind::Osc:
        {
            const float semi = n.pSemi.eval (realParams, 0.0f) + 12.0f * n.pOctave.eval (realParams, 0.0f) + n.modPitchSemi;
            const float baseFreq = (voiceFreqHz > 0.0f ? voiceFreqHz : n.pFreq.eval (realParams, 110.0f))
                                   * std::pow (2.0f, semi / 12.0f);
            const float level = std::clamp (n.pLevel.eval (realParams, 0.7f) + n.modLevel, 0.0f, 2.0f);
            int wave = n.pWave.enumValue;
            if (n.pWaveSelect.present)
                wave = static_cast<int> (std::round (n.pWaveSelect.eval (realParams, static_cast<float> (wave)))) + (wave == 1 ? 1 : 0);
            if (n.pWave.slot >= 0)
                wave = static_cast<int> (std::round (n.pWave.eval (realParams, 0.0f)));
            // Normalize waveSelect for 2-choice Saw/Square patches
            if (n.pWaveSelect.present)
            {
                const int sel = static_cast<int> (std::round (n.pWaveSelect.eval (realParams, 0.0f)));
                wave = (sel == 0) ? 1 : 2;
            }

            float oL = 0.0f, oR = 0.0f;
            if (wave == 5) // 5-voice Supersaw stereo unison
            {
                const float detuneCents = std::clamp (n.pDetune.eval (realParams, 15.0f), 0.0f, 100.0f);
                static constexpr float kDetuneMul[5] = { -1.0f, -0.45f, 0.0f, 0.45f, 1.0f };
                static constexpr float kPanL[5] = { 0.85f, 0.70f, 0.50f, 0.30f, 0.15f };
                for (int u = 0; u < 5; ++u)
                {
                    const float f = std::clamp (baseFreq * std::pow (2.0f, (kDetuneMul[u] * detuneCents) / 1200.0f), 10.0f, sr * 0.45f);
                    const float dt = f / sr;
                    float& ph = n.oscPhases[u];
                    ph += dt;
                    if (ph >= 1.0f) ph -= 1.0f;
                    float s = (2.0f * ph - 1.0f) - polyBlep (ph, dt);
                    oL += s * kPanL[u];
                    oR += s * (1.0f - kPanL[u]);
                }
                oL *= 0.42f;
                oR *= 0.42f;
            }
            else if (wave == 6) // 2-op FM
            {
                const float ratio = std::clamp (n.pFmRatio.eval (realParams, 2.0f), 0.125f, 16.0f);
                const float idx = std::clamp (n.pFmIndex.eval (realParams, 2.5f), 0.0f, 20.0f);
                n.fmModPhase += (baseFreq * ratio) / sr;
                if (n.fmModPhase >= 1.0f) n.fmModPhase -= 1.0f;
                n.oscPhases[0] += baseFreq / sr;
                if (n.oscPhases[0] >= 1.0f) n.oscPhases[0] -= 1.0f;
                const float modSig = std::sin (kTwoPi * n.fmModPhase) * idx;
                const float s = std::sin (kTwoPi * n.oscPhases[0] + modSig);
                oL = oR = s;
            }
            else
            {
                const float f = std::clamp (baseFreq, 10.0f, sr * 0.45f);
                const float dt = f / sr;
                float& ph = n.oscPhases[0];
                ph += dt;
                if (ph >= 1.0f) ph -= 1.0f;

                float s = 0.0f;
                if (wave == 0) // Sine
                    s = std::sin (kTwoPi * ph);
                else if (wave == 1) // PolyBLEP Saw
                    s = (2.0f * ph - 1.0f) - polyBlep (ph, dt);
                else if (wave == 2) // PolyBLEP Square
                    s = (ph < 0.5f ? 1.0f : -1.0f) + polyBlep (ph, dt) - polyBlep (std::fmod (ph + 0.5f, 1.0f), dt);
                else if (wave == 3) // Triangle
                    s = 4.0f * std::abs (ph - 0.5f) - 1.0f;
                else // PWM Pulse
                {
                    const float pw = std::clamp (n.pPw.eval (realParams, 0.35f), 0.05f, 0.95f);
                    s = (ph < pw ? 1.0f : -1.0f) + polyBlep (ph, dt) - polyBlep (std::fmod (ph + (1.0f - pw), 1.0f), dt);
                }
                oL = oR = s;
            }

            wL = inL + oL * level;
            wR = inR + oR * level;
            break;
        }

        case NodeKind::Noise:
        {
            const float level = std::clamp (n.pLevel.eval (realParams, 0.05f) + n.modLevel, 0.0f, 1.0f);
            const float white = n.nextRandBi();
            float ns = white;
            if (n.pColor.enumValue == 1) // Pink
            {
                n.pinkB[0] = 0.99886f * n.pinkB[0] + white * 0.0555179f;
                n.pinkB[1] = 0.99332f * n.pinkB[1] + white * 0.0750759f;
                n.pinkB[2] = 0.96900f * n.pinkB[2] + white * 0.1538520f;
                n.pinkB[3] = 0.86650f * n.pinkB[3] + white * 0.3104856f;
                n.pinkB[4] = 0.55000f * n.pinkB[4] + white * 0.5329522f;
                n.pinkB[5] = -0.7616f * n.pinkB[5] - white * 0.0168980f;
                ns = (n.pinkB[0] + n.pinkB[1] + n.pinkB[2] + n.pinkB[3] + n.pinkB[4] + n.pinkB[5] + n.pinkB[6] + white * 0.5362f) * 0.14f;
                n.pinkB[6] = white * 0.115926f;
            }
            else if (n.pColor.enumValue == 2) // Vinyl hiss + crackle
            {
                const float r2 = n.nextRandBi();
                const float crackle = (std::abs (r2) > 0.9985f) ? (r2 * 14.0f) : 0.0f;
                ns = white * 0.25f + crackle;
            }
            wL = inL + ns * level;
            wR = inR + (ns * 0.85f + n.nextRandBi() * 0.15f) * level;
            break;
        }

        case NodeKind::Adsr:
        {
            const float atkSec = std::max (0.001f, n.pAttackMs.eval (realParams, 10.0f) * 0.001f);
            const float decSec = std::max (0.002f, n.pDecayMs.eval (realParams, 200.0f) * 0.001f);
            const float sus = std::clamp (n.pSustain.eval (realParams, 0.7f), 0.0f, 1.0f);
            const float relSec = std::max (0.003f, n.pReleaseMs.eval (realParams, 250.0f) * 0.001f);

            if (! voiceGate && n.adsrStage != 0 && n.adsrStage != 4)
                n.adsrStage = 4;

            if (n.adsrStage == 1)
            {
                n.adsrVal += 1.0f / (atkSec * sr);
                if (n.adsrVal >= 1.0f) { n.adsrVal = 1.0f; n.adsrStage = 2; }
            }
            else if (n.adsrStage == 2)
            {
                const float coeff = std::exp (-3.5f / (decSec * sr));
                n.adsrVal = sus + (n.adsrVal - sus) * coeff;
                if (std::abs (n.adsrVal - sus) < 1e-4f) { n.adsrVal = sus; n.adsrStage = 3; }
            }
            else if (n.adsrStage == 3)
            {
                n.adsrVal = sus;
            }
            else if (n.adsrStage == 4)
            {
                const float coeff = std::exp (-4.5f / (relSec * sr));
                n.adsrVal *= coeff;
                if (n.adsrVal < 1e-4f) { n.adsrVal = 0.0f; n.adsrStage = 0; }
            }

            n.lastModOut = n.adsrVal;
            if (n.adsrStage > 0)
                outVoiceAlive = true;

            const float amp = n.adsrVal * (0.25f + 0.75f * voiceVel);
            wL = inL * amp;
            wR = inR * amp;
            break;
        }

        case NodeKind::Lfo:
        {
            float rateHz = std::clamp (n.pRate.eval (realParams, 1.0f), 0.02f, 40.0f);
            if (n.pSyncDiv.present)
            {
                const float div = std::max (0.125f, n.pSyncDiv.eval (realParams, 1.0f));
                rateHz = static_cast<float> ((bpm / 60.0) / div);
            }
            const float prevPh = n.lfoPhase;
            n.lfoPhase += rateHz / sr;
            if (n.lfoPhase >= 1.0f)
            {
                n.lfoPhase -= 1.0f;
                n.lfoHoldVal = n.nextRandBi();
            }
            const int w = n.pWave.enumValue;
            float val = 0.0f;
            if (w == 0) val = std::sin (kTwoPi * n.lfoPhase);
            else if (w == 1) val = 2.0f * n.lfoPhase - 1.0f;
            else if (w == 2) val = (n.lfoPhase < 0.5f) ? 1.0f : -1.0f;
            else if (w == 3) val = 4.0f * std::abs (n.lfoPhase - 0.5f) - 1.0f;
            else val = (prevPh == 0.0f) ? n.nextRandBi() : n.lfoHoldVal;
            n.lastModOut = val;
            // LFO passes audio untouched so it can sit anywhere in chain
            wL = inL;
            wR = inR;
            break;
        }

        case NodeKind::EnvFollower:
        {
            const float atk = std::exp (-1.0f / (std::max (0.5f, n.pAttackMs.eval (realParams, 10.0f)) * 0.001f * sr));
            const float rel = std::exp (-1.0f / (std::max (5.0f, n.pReleaseMs.eval (realParams, 150.0f)) * 0.001f * sr));
            const float mag = 0.5f * (std::abs (inL) + std::abs (inR));
            n.envVal = (mag > n.envVal) ? (atk * n.envVal + (1.0f - atk) * mag)
                                        : (rel * n.envVal + (1.0f - rel) * mag);
            n.lastModOut = std::clamp (n.envVal * 2.5f, 0.0f, 1.0f);
            wL = inL;
            wR = inR;
            break;
        }

        case NodeKind::Svf:
        {
            const float cutoff = std::clamp (n.pCutoff.eval (realParams, 1800.0f) + n.modCutoff, 25.0f, sr * 0.44f);
            const float res = std::clamp (n.pRes.eval (realParams, 0.25f) + n.modRes, 0.0f, 0.96f);
            const int mode = (n.pMode.slot >= 0) ? static_cast<int> (std::round (n.pMode.eval (realParams, 0.0f))) : n.pMode.enumValue;
            wL = n.svf[0].process (inL, cutoff, res, mode, sr);
            wR = n.svf[1].process (inR, cutoff, res, mode, sr);
            break;
        }

        case NodeKind::Biquad:
        {
            const float freq = std::clamp (n.pFreq.eval (realParams, 1000.0f) + n.modCutoff, 25.0f, sr * 0.45f);
            const float q = std::clamp (n.pQ.eval (realParams, 0.707f) + n.modRes * 8.0f, 0.1f, 20.0f);
            const float gainDb = n.pGainDb.eval (realParams, 0.0f) + n.modGainDb;
            const int mode = (n.pMode.slot >= 0) ? static_cast<int> (std::round (n.pMode.eval (realParams, 0.0f))) : n.pMode.enumValue;
            n.biquad[0].updateIfNeeded (freq, q, gainDb, mode, sr);
            n.biquad[1].updateIfNeeded (freq, q, gainDb, mode, sr);
            wL = n.biquad[0].process (inL);
            wR = n.biquad[1].process (inR);
            break;
        }

        case NodeKind::Formant:
        {
            // Morph across 5 vowels: A, E, I, O, U
            static constexpr float f1[5] = { 730.0f, 530.0f, 270.0f, 570.0f, 300.0f };
            static constexpr float f2[5] = { 1090.0f, 1840.0f, 2290.0f, 840.0f, 870.0f };
            static constexpr float f3[5] = { 2440.0f, 2480.0f, 3010.0f, 2410.0f, 2240.0f };
            const float v = std::clamp (n.pVowel.eval (realParams, 0.0f) + n.modVowel, 0.0f, 1.0f) * 4.0f;
            const int i0 = std::clamp (static_cast<int> (std::floor (v)), 0, 3);
            const float frac = v - static_cast<float> (i0);
            const float c1 = f1[i0] + (f1[i0 + 1] - f1[i0]) * frac;
            const float c2 = f2[i0] + (f2[i0 + 1] - f2[i0]) * frac;
            const float c3 = f3[i0] + (f3[i0 + 1] - f3[i0]) * frac;
            const float res = std::clamp (n.pRes.eval (realParams, 0.78f), 0.3f, 0.94f);
            wL = n.formantSvf[0][0].process (inL, c1, res, 2, sr) * 0.9f
               + n.formantSvf[0][1].process (inL, c2, res, 2, sr) * 0.7f
               + n.formantSvf[0][2].process (inL, c3, res, 2, sr) * 0.45f;
            wR = n.formantSvf[1][0].process (inR, c1, res, 2, sr) * 0.9f
               + n.formantSvf[1][1].process (inR, c2, res, 2, sr) * 0.7f
               + n.formantSvf[1][2].process (inR, c3, res, 2, sr) * 0.45f;
            break;
        }

        case NodeKind::Comb:
        {
            if (! n.delayBufL.empty())
            {
                const float freq = std::clamp (n.pFreq.eval (realParams, 220.0f) + n.modCutoff, 25.0f, 4000.0f);
                const float fb = std::clamp (n.pFeedback.eval (realParams, 0.65f), -0.96f, 0.96f);
                const float delaySamps = std::clamp (sr / freq, 2.0f, static_cast<float> (n.delayMask - 4));
                const float readPos = static_cast<float> (n.delayWriteIdx) - delaySamps;
                const float dL = hermiteRead (n.delayBufL, n.delayMask, readPos);
                const float dR = hermiteRead (n.delayBufR, n.delayMask, readPos);
                wL = inL + dL * fb;
                wR = inR + dR * fb;
                n.delayBufL[static_cast<size_t> (n.delayWriteIdx)] = std::tanh (wL);
                n.delayBufR[static_cast<size_t> (n.delayWriteIdx)] = std::tanh (wR);
                n.delayWriteIdx = (n.delayWriteIdx + 1) & n.delayMask;
            }
            break;
        }

        case NodeKind::Saturator:
        {
            const float driveDb = std::clamp (n.pDrive.eval (realParams, 6.0f) + n.modDrive, 0.0f, 36.0f);
            const float g = dbToGain (driveDb);
            const float asym = std::clamp (n.pAsymmetry.eval (realParams, 0.0f), -0.5f, 0.5f);
            const int mode = (n.pMode.slot >= 0) ? static_cast<int> (std::round (n.pMode.eval (realParams, 0.0f))) : n.pMode.enumValue;
            const float comp = 1.0f / (1.0f + 0.12f * driveDb);

            auto shape = [=] (float x) noexcept -> float
            {
                float v = x * g + asym * 0.15f;
                switch (mode)
                {
                    case 1: // Tube asymmetric
                        v = (v >= 0.0f) ? std::tanh (v) : (std::tanh (v * 0.8f) * 1.12f);
                        break;
                    case 2: // Tape warm saturation
                        v = std::tanh (v * 0.85f) + 0.06f * std::tanh (v * v * 0.4f);
                        break;
                    case 3: // Hard clip
                        v = std::clamp (v, -0.85f, 0.85f) * 1.15f;
                        break;
                    case 4: // Wavefold
                        v = std::sin (v * 1.5707963f);
                        break;
                    case 5: // Rectify
                        v = std::tanh (std::abs (v) * 1.2f - 0.35f);
                        break;
                    default: // Soft tanh
                        v = std::tanh (v);
                        break;
                }
                return v * comp;
            };
            wL = shape (inL);
            wR = shape (inR);
            break;
        }

        case NodeKind::Bitcrush:
        {
            const float bits = std::clamp (n.pBits.eval (realParams, 8.0f), 1.5f, 24.0f);
            const float down = std::clamp (n.pDownsample.eval (realParams, 1.0f), 1.0f, 64.0f);
            n.crushCounter += 1.0f;
            if (n.crushCounter >= down)
            {
                n.crushCounter -= down;
                const float steps = std::pow (2.0f, bits);
                n.crushHold[0] = std::round (inL * steps) / steps;
                n.crushHold[1] = std::round (inR * steps) / steps;
            }
            wL = n.crushHold[0];
            wR = n.crushHold[1];
            break;
        }

        case NodeKind::Waveshaper:
        {
            const float drive = dbToGain (std::clamp (n.pDrive.eval (realParams, 3.0f) + n.modDrive, 0.0f, 30.0f));
            const float fold = std::clamp (n.pFold.eval (realParams, 0.0f), 0.0f, 1.0f);
            const float h2 = std::clamp (n.pHarm2.eval (realParams, 0.2f), 0.0f, 1.0f);
            const float h3 = std::clamp (n.pHarm3.eval (realParams, 0.1f), 0.0f, 1.0f);
            auto ws = [=] (float x) noexcept
            {
                const float d = std::tanh (x * drive);
                const float cheb2 = 2.0f * d * d - 1.0f;
                const float cheb3 = 4.0f * d * d * d - 3.0f * d;
                const float folded = std::sin (d * (1.0f + fold * 4.0f));
                return std::tanh (d * (1.0f - fold * 0.5f) + folded * fold * 0.5f + cheb2 * h2 * 0.25f + cheb3 * h3 * 0.25f);
            };
            wL = ws (inL);
            wR = ws (inR);
            break;
        }

        case NodeKind::Delay:
        {
            if (! n.delayBufL.empty())
            {
                float timeMs = n.pTimeMs.eval (realParams, 250.0f) + n.modTimeMs;
                if (n.pSyncDiv.present)
                {
                    const float div = std::max (0.0625f, n.pSyncDiv.eval (realParams, 0.5f));
                    timeMs = static_cast<float> ((60000.0 / bpm) * div) + n.modTimeMs;
                }
                timeMs = std::clamp (timeMs, 0.5f, 4500.0f);
                const float fb = std::clamp (n.pFeedback.eval (realParams, 0.35f), 0.0f, 0.95f);
                const float dampHz = std::clamp (n.pDamping.eval (realParams, 8000.0f), 200.0f, sr * 0.45f);
                const bool pingPong = n.pPingPong.eval (realParams, 0.0f) >= 0.5f;

                const float delaySamps = std::clamp (timeMs * 0.001f * sr, 1.0f, static_cast<float> (n.delayMask - 4));
                const float readPos = static_cast<float> (n.delayWriteIdx) - delaySamps;

                float dL = hermiteRead (n.delayBufL, n.delayMask, readPos);
                float dR = hermiteRead (n.delayBufR, n.delayMask, readPos);

                // One-pole damping LP in feedback path
                const float lpCoeff = std::exp (-kTwoPi * dampHz / sr);
                n.delayDampState[0] = (1.0f - lpCoeff) * dL + lpCoeff * n.delayDampState[0];
                n.delayDampState[1] = (1.0f - lpCoeff) * dR + lpCoeff * n.delayDampState[1];

                if (pingPong)
                {
                    n.delayBufL[static_cast<size_t> (n.delayWriteIdx)] = std::tanh (inL + n.delayDampState[1] * fb);
                    n.delayBufR[static_cast<size_t> (n.delayWriteIdx)] = std::tanh (inR * 0.5f + n.delayDampState[0] * fb);
                }
                else
                {
                    n.delayBufL[static_cast<size_t> (n.delayWriteIdx)] = std::tanh (inL + n.delayDampState[0] * fb);
                    n.delayBufR[static_cast<size_t> (n.delayWriteIdx)] = std::tanh (inR + n.delayDampState[1] * fb);
                }
                n.delayWriteIdx = (n.delayWriteIdx + 1) & n.delayMask;
                wL = dL;
                wR = dR;
            }
            break;
        }

        case NodeKind::Chorus:
        {
            if (! n.delayBufL.empty())
            {
                const float rate = std::clamp (n.pRate.eval (realParams, 0.7f), 0.05f, 10.0f);
                const float depth = std::clamp (n.pDepth.eval (realParams, 0.45f), 0.0f, 1.0f);
                const float fb = std::clamp (n.pFeedback.eval (realParams, 0.1f), -0.8f, 0.8f);
                n.lfoPhase += rate / sr;
                if (n.lfoPhase >= 1.0f) n.lfoPhase -= 1.0f;

                const float modL = 0.5f + 0.5f * std::sin (kTwoPi * n.lfoPhase);
                const float modR = 0.5f + 0.5f * std::sin (kTwoPi * (n.lfoPhase + 0.33f));
                const float baseMs = 6.0f;
                const float swingMs = depth * 12.0f;

                const float dL = hermiteRead (n.delayBufL, n.delayMask, static_cast<float> (n.delayWriteIdx) - (baseMs + modL * swingMs) * 0.001f * sr);
                const float dR = hermiteRead (n.delayBufR, n.delayMask, static_cast<float> (n.delayWriteIdx) - (baseMs + modR * swingMs) * 0.001f * sr);

                n.delayBufL[static_cast<size_t> (n.delayWriteIdx)] = std::tanh (inL + dL * fb);
                n.delayBufR[static_cast<size_t> (n.delayWriteIdx)] = std::tanh (inR + dR * fb);
                n.delayWriteIdx = (n.delayWriteIdx + 1) & n.delayMask;
                wL = 0.5f * (inL + dL);
                wR = 0.5f * (inR + dR);
            }
            break;
        }

        case NodeKind::Phaser:
        {
            const float rate = std::clamp (n.pRate.eval (realParams, 0.5f), 0.05f, 12.0f);
            const float depth = std::clamp (n.pDepth.eval (realParams, 0.7f), 0.0f, 1.0f);
            const float fb = std::clamp (n.pFeedback.eval (realParams, 0.5f), -0.9f, 0.9f);
            n.lfoPhase += rate / sr;
            if (n.lfoPhase >= 1.0f) n.lfoPhase -= 1.0f;

            const float lfoL = 0.5f + 0.5f * std::sin (kTwoPi * n.lfoPhase);
            const float lfoR = 0.5f + 0.5f * std::sin (kTwoPi * (n.lfoPhase + 0.25f));
            const float fL = 180.0f + depth * lfoL * 3200.0f;
            const float fR = 180.0f + depth * lfoR * 3200.0f;

            auto runStages = [&] (int ch, float x, float fc) noexcept
            {
                const float tanW = std::tan (kPi * std::clamp (fc, 40.0f, sr * 0.42f) / sr);
                const float a = (tanW - 1.0f) / (tanW + 1.0f);
                float s = x + n.phaserFb[ch] * fb;
                for (int st = 0; st < 6; ++st)
                {
                    const float y = a * s + n.phaserAp[ch][st];
                    n.phaserAp[ch][st] = SafetyLimiter::sanitize (s - a * y);
                    s = y;
                }
                n.phaserFb[ch] = std::tanh (s);
                return 0.5f * (x + s);
            };
            wL = runStages (0, inL, fL);
            wR = runStages (1, inR, fR);
            break;
        }

        case NodeKind::Reverb:
        {
            if (! n.revLines[0].empty())
            {
                const bool freeze = n.pFreeze.eval (realParams, 0.0f) >= 0.5f;
                const float size = std::clamp (n.pSize.eval (realParams, 0.7f), 0.05f, 1.0f);
                const float damp = std::clamp (n.pDamping.eval (realParams, 0.35f), 0.0f, 0.95f);
                const float shimmer = std::clamp (n.pShimmer.eval (realParams, 0.0f), 0.0f, 1.0f);
                const float fbGain = freeze ? 0.9992f : (0.55f + 0.425f * size);

                float tap[4];
                for (int i = 0; i < 4; ++i)
                {
                    const auto& line = n.revLines[i];
                    const float raw = line[static_cast<size_t> (n.revWrite[i])];
                    n.revDamp[i] = (1.0f - damp * 0.65f) * raw + (damp * 0.65f) * n.revDamp[i];
                    tap[i] = n.revDamp[i];
                }

                // Octave-up shimmer pitch shifter (dual crossfaded reading heads at 2x speed)
                float shimSample = 0.0f;
                if (shimmer > 0.005f && ! n.shimmerBuf.empty())
                {
                    const int sMask = static_cast<int> (n.shimmerBuf.size()) - 1;
                    n.shimmerBuf[static_cast<size_t> (n.shimmerWrite)] = 0.25f * (tap[0] + tap[1] + tap[2] + tap[3]);
                    n.shimmerWrite = (n.shimmerWrite + 1) & sMask;

                    n.shimmerReadA = std::fmod (n.shimmerReadA + 2.0f, static_cast<float> (n.shimmerBuf.size()));
                    n.shimmerReadB = std::fmod (n.shimmerReadB + 2.0f, static_cast<float> (n.shimmerBuf.size()));

                    const float distA = std::fmod (static_cast<float> (n.shimmerWrite) - n.shimmerReadA + static_cast<float> (n.shimmerBuf.size()),
                                                   static_cast<float> (n.shimmerBuf.size())) / static_cast<float> (n.shimmerBuf.size());
                    const float winA = std::sin (kPi * distA);
                    const float winB = std::cos (kPi * (distA - 0.5f));
                    const float sA = hermiteRead (n.shimmerBuf, sMask, n.shimmerReadA);
                    const float sB = hermiteRead (n.shimmerBuf, sMask, n.shimmerReadB);
                    shimSample = (sA * winA * winA + sB * winB * winB) * shimmer * 0.55f;
                }

                // Orthogonal 4x4 Hadamard feedback matrix
                const float h0 = 0.5f * (tap[0] + tap[1] + tap[2] + tap[3]);
                const float h1 = 0.5f * (tap[0] - tap[1] + tap[2] - tap[3]);
                const float h2 = 0.5f * (tap[0] + tap[1] - tap[2] - tap[3]);
                const float h3 = 0.5f * (tap[0] - tap[1] - tap[2] + tap[3]);

                const float inScale = freeze ? 0.0f : 0.45f;
                const float nextIn[4] = {
                    std::tanh (inL * inScale + (h0 + shimSample) * fbGain),
                    std::tanh (inR * inScale + (h1 - shimSample) * fbGain),
                    std::tanh (inL * inScale + (h2 + shimSample) * fbGain),
                    std::tanh (inR * inScale + (h3 - shimSample) * fbGain)
                };

                for (int i = 0; i < 4; ++i)
                {
                    n.revLines[i][static_cast<size_t> (n.revWrite[i])] = nextIn[i];
                    n.revWrite[i] = (n.revWrite[i] + 1) % static_cast<int> (n.revLines[i].size());
                }

                wL = 0.55f * (tap[0] + tap[2]);
                wR = 0.55f * (tap[1] + tap[3]);
            }
            break;
        }

        case NodeKind::Granular:
        {
            if (! n.delayBufL.empty())
            {
                const float grainMs = std::clamp (n.pGrainMs.eval (realParams, 80.0f), 12.0f, 600.0f);
                const bool reverse = n.pReverse.eval (realParams, 0.0f) >= 0.5f;
                const bool freeze = n.pFreeze.eval (realParams, 0.0f) >= 0.5f || n.pStutter.eval (realParams, 0.0f) >= 0.5f;
                const int grainLen = std::max (64, static_cast<int> (grainMs * 0.001f * sr));

                if (! freeze)
                {
                    n.delayBufL[static_cast<size_t> (n.delayWriteIdx)] = inL;
                    n.delayBufR[static_cast<size_t> (n.delayWriteIdx)] = inR;
                    n.delayWriteIdx = (n.delayWriteIdx + 1) & n.delayMask;
                }

                n.grainSampleCounter = (n.grainSampleCounter + 1) % grainLen;
                if (n.grainSampleCounter == 0)
                    n.grainReadPos = static_cast<float> ((n.delayWriteIdx - grainLen) & n.delayMask);

                const float posInGrain = static_cast<float> (n.grainSampleCounter) / static_cast<float> (grainLen);
                const float env = std::sin (kPi * posInGrain);
                const float readIdx = reverse
                    ? (n.grainReadPos + static_cast<float> (grainLen - n.grainSampleCounter))
                    : (n.grainReadPos + static_cast<float> (n.grainSampleCounter));

                wL = hermiteRead (n.delayBufL, n.delayMask, readIdx) * env;
                wR = hermiteRead (n.delayBufR, n.delayMask, readIdx) * env;
            }
            break;
        }

        case NodeKind::Compressor:
        {
            const float threshDb = std::clamp (n.pThreshDb.eval (realParams, -16.0f), -60.0f, 0.0f);
            const float ratio = std::clamp (n.pRatio.eval (realParams, 4.0f), 1.0f, 20.0f);
            const float atk = std::exp (-1.0f / (std::max (0.5f, n.pAttackMs.eval (realParams, 10.0f)) * 0.001f * sr));
            const float rel = std::exp (-1.0f / (std::max (10.0f, n.pReleaseMs.eval (realParams, 120.0f)) * 0.001f * sr));
            const float makeup = dbToGain (n.pMakeupDb.eval (realParams, 0.0f));

            const float det = std::max (std::abs (inL), std::abs (inR));
            n.dynEnv = (det > n.dynEnv) ? (atk * n.dynEnv + (1.0f - atk) * det)
                                        : (rel * n.dynEnv + (1.0f - rel) * det);
            const float envDb = 20.0f * std::log10 (std::max (1e-5f, n.dynEnv));
            float grDb = 0.0f;
            if (envDb > threshDb)
                grDb = (threshDb - envDb) * (1.0f - 1.0f / ratio);
            const float gain = dbToGain (grDb) * makeup;
            wL = inL * gain;
            wR = inR * gain;
            break;
        }

        case NodeKind::Gate:
        {
            const float threshDb = std::clamp (n.pThreshDb.eval (realParams, -36.0f), -80.0f, 0.0f);
            const float atk = std::exp (-1.0f / (std::max (0.5f, n.pAttackMs.eval (realParams, 4.0f)) * 0.001f * sr));
            const float rel = std::exp (-1.0f / (std::max (10.0f, n.pReleaseMs.eval (realParams, 120.0f)) * 0.001f * sr));
            const float det = std::max (std::abs (inL), std::abs (inR));
            const float target = (20.0f * std::log10 (std::max (1e-5f, det)) >= threshDb) ? 1.0f : 0.0f;
            n.dynEnv = (target > n.dynEnv) ? (atk * n.dynEnv + (1.0f - atk) * target)
                                           : (rel * n.dynEnv + (1.0f - rel) * target);
            wL = inL * n.dynEnv;
            wR = inR * n.dynEnv;
            break;
        }

        case NodeKind::Stereo:
        {
            const float width = std::clamp (n.pWidth.eval (realParams, 1.0f), 0.0f, 2.5f);
            const float pan = std::clamp (n.pPan.eval (realParams, 0.0f) + n.modPan, -1.0f, 1.0f);
            const float bassMonoHz = n.pBassMonoHz.eval (realParams, 0.0f);
            const float haasMs = std::clamp (n.pHaasMs.eval (realParams, 0.0f), 0.0f, 30.0f);

            float sL = inL, sR = inR;
            if (haasMs > 0.1f && ! n.delayBufR.empty())
            {
                n.delayBufR[static_cast<size_t> (n.delayWriteIdx)] = sR;
                sR = hermiteRead (n.delayBufR, n.delayMask, static_cast<float> (n.delayWriteIdx) - haasMs * 0.001f * sr);
                n.delayWriteIdx = (n.delayWriteIdx + 1) & n.delayMask;
            }

            const float mid = 0.5f * (sL + sR);
            float side = 0.5f * (sL - sR) * width;

            if (bassMonoHz > 25.0f)
            {
                n.bassMonoHp[0].updateIfNeeded (bassMonoHz, 0.707f, 0.0f, 1, sr);
                side = n.bassMonoHp[0].process (side);
            }

            const float angle = (pan + 1.0f) * 0.25f * kPi;
            const float gL = std::cos (angle) * 1.41421356f;
            const float gR = std::sin (angle) * 1.41421356f;
            wL = (mid + side) * gL;
            wR = (mid - side) * gR;
            break;
        }

        case NodeKind::RingMod:
        {
            const float freq = std::clamp (n.pFreq.eval (realParams, 180.0f) + n.modCutoff, 1.0f, sr * 0.45f);
            n.ringPhase += freq / sr;
            if (n.ringPhase >= 1.0f) n.ringPhase -= 1.0f;
            const float car = std::sin (kTwoPi * n.ringPhase);
            wL = inL * car;
            wR = inR * car;
            break;
        }

        case NodeKind::Gain:
        default:
        {
            const float g = dbToGain (n.pGainDb.eval (realParams, 0.0f) + n.modGainDb);
            wL = inL * g;
            wR = inR * g;
            break;
        }
    }

    n.outL = SafetyLimiter::sanitize (inL * (1.0f - mix) + wL * mix);
    n.outR = SafetyLimiter::sanitize (inR * (1.0f - mix) + wR * mix);
}

struct SynthVoice
{
    bool active = false;
    bool gate = false;
    int midiNote = -1;
    float velocity = 0.0f;
    float currentFreqHz = 220.0f;
    float targetFreqHz = 220.0f;
    uint64_t age = 0;
    std::vector<RuntimeNode> nodes;
};

} // namespace

struct CompiledDspEngine::Impl
{
    double sampleRate = 44100.0;
    bool monoLegato = false;
    int maxPolyphony = 8;
    float glideMs = 0.0f;
    float pitchBendSemis = 0.0f;
    float modWheel = 0.0f;
    uint64_t voiceAgeCounter = 0;

    std::array<CompiledParamSlot, kMaxAutomatableSlots> paramSlots {};
    std::array<float, kMaxAutomatableSlots> smoothedNorm {};
    std::array<float, kMaxAutomatableSlots> realParams {};
    bool firstBlock = true;

    std::vector<RuntimeNode> fxNodes;
    std::vector<SynthVoice> voices;
    std::vector<CompiledModRoute> modRoutes;
    bool hasVoiceNodes = false;

    void applyModulationToNode (RuntimeNode& target, ModTargetField field, float delta) noexcept
    {
        switch (field)
        {
            case ModTargetField::Cutoff:    target.modCutoff += delta; break;
            case ModTargetField::Res:       target.modRes += delta; break;
            case ModTargetField::TimeMs:    target.modTimeMs += delta; break;
            case ModTargetField::Drive:     target.modDrive += delta; break;
            case ModTargetField::GainDb:    target.modGainDb += delta; break;
            case ModTargetField::Pan:       target.modPan += delta; break;
            case ModTargetField::PitchSemi: target.modPitchSemi += delta; break;
            case ModTargetField::Vowel:     target.modVowel += delta; break;
            case ModTargetField::Level:     target.modLevel += delta; break;
        }
    }

    void triggerNoteOn (int note, float vel) noexcept
    {
        if (! hasVoiceNodes || voices.empty())
            return;

        SynthVoice* chosen = nullptr;
        if (monoLegato || maxPolyphony == 1)
        {
            chosen = &voices[0];
        }
        else
        {
            // Prefer inactive voice, else steal oldest voice
            for (int i = 0; i < maxPolyphony && i < static_cast<int> (voices.size()); ++i)
            {
                if (! voices[static_cast<size_t> (i)].active)
                {
                    chosen = &voices[static_cast<size_t> (i)];
                    break;
                }
            }
            if (chosen == nullptr)
            {
                chosen = &voices[0];
                for (int i = 1; i < maxPolyphony && i < static_cast<int> (voices.size()); ++i)
                    if (voices[static_cast<size_t> (i)].age < chosen->age)
                        chosen = &voices[static_cast<size_t> (i)];
            }
        }

        const bool wasLegato = chosen->active && chosen->gate && (monoLegato || maxPolyphony == 1);
        chosen->active = true;
        chosen->gate = true;
        chosen->midiNote = note;
        chosen->velocity = vel;
        chosen->targetFreqHz = midiToHz (static_cast<float> (note));
        if (! wasLegato || glideMs <= 0.5f)
            chosen->currentFreqHz = chosen->targetFreqHz;
        chosen->age = ++voiceAgeCounter;

        for (auto& vn : chosen->nodes)
        {
            if (vn.kind == NodeKind::Adsr)
            {
                if (! wasLegato)
                    vn.adsrStage = 1; // Attack
            }
        }
    }

    void triggerNoteOff (int note) noexcept
    {
        for (auto& v : voices)
        {
            if (v.active && v.midiNote == note)
                v.gate = false;
        }
    }
};

CompiledDspEngine::CompiledDspEngine() : impl (std::make_unique<Impl>()) {}
CompiledDspEngine::~CompiledDspEngine() = default;

bool CompiledDspEngine::compile (const PluginSpec& spec, double sampleRate, int /*maxBlockSize*/)
{
    impl->sampleRate = (sampleRate > 8000.0) ? sampleRate : 44100.0;
    impl->maxPolyphony = juce::jlimit (1, kMaxVoices, spec.dsp.polyphony);
    impl->glideMs = spec.dsp.glideMs;
    impl->monoLegato = spec.dsp.monoLegato;
    impl->firstBlock = true;

    for (auto& s : impl->paramSlots) s.active = false;
    for (const auto& p : spec.parameters)
    {
        if (p.slot >= 0 && p.slot < kMaxAutomatableSlots)
        {
            impl->paramSlots[static_cast<size_t> (p.slot)].active = true;
            impl->paramSlots[static_cast<size_t> (p.slot)].def = p;
            impl->smoothedNorm[static_cast<size_t> (p.slot)] = p.realToNormalized (p.defaultValue);
            impl->realParams[static_cast<size_t> (p.slot)] = p.defaultValue;
        }
    }

    // Build ID lookup tables
    std::unordered_map<juce::String, int> fxIdMap;
    for (size_t i = 0; i < spec.dsp.fxNodes.size(); ++i)
        fxIdMap[spec.dsp.fxNodes[i].id] = static_cast<int> (i);

    std::unordered_map<juce::String, int> voiceIdMap;
    for (size_t i = 0; i < spec.dsp.voiceNodes.size(); ++i)
        voiceIdMap[spec.dsp.voiceNodes[i].id] = static_cast<int> (i);

    impl->fxNodes.clear();
    impl->fxNodes.reserve (spec.dsp.fxNodes.size());
    for (const auto& nSpec : spec.dsp.fxNodes)
        impl->fxNodes.push_back (compileNode (nSpec, spec, fxIdMap, impl->sampleRate));

    impl->hasVoiceNodes = ! spec.dsp.voiceNodes.empty();
    synthActive = impl->hasVoiceNodes || spec.mode == "synth" || spec.mode == "hybrid";

    impl->voices.clear();
    if (impl->hasVoiceNodes)
    {
        impl->voices.resize (static_cast<size_t> (impl->maxPolyphony));
        for (int v = 0; v < impl->maxPolyphony; ++v)
        {
            impl->voices[static_cast<size_t> (v)].nodes.reserve (spec.dsp.voiceNodes.size());
            for (const auto& nSpec : spec.dsp.voiceNodes)
                impl->voices[static_cast<size_t> (v)].nodes.push_back (compileNode (nSpec, spec, voiceIdMap, impl->sampleRate));
        }
    }

    // Compile modulation matrix
    impl->modRoutes.clear();
    for (const auto& m : spec.dsp.modulations)
    {
        CompiledModRoute r;
        r.baseAmount = m.amount;
        r.bipolar = m.bipolar;
        r.targetField = parseModTargetField (m.targetParam);
        if (m.amountParamId.isNotEmpty())
            r.amountParamSlot = spec.findSlotForParamId (m.amountParamId);

        if (m.source.equalsIgnoreCase ("velocity")) r.srcKind = ModSourceKind::Velocity;
        else if (m.source.equalsIgnoreCase ("modwheel")) r.srcKind = ModSourceKind::ModWheel;
        else if (m.source.equalsIgnoreCase ("note")) r.srcKind = ModSourceKind::NotePitch;
        else if (voiceIdMap.count (m.source) > 0) { r.srcKind = ModSourceKind::VoiceNode; r.srcNodeIdx = voiceIdMap[m.source]; }
        else if (fxIdMap.count (m.source) > 0) { r.srcKind = ModSourceKind::FxNode; r.srcNodeIdx = fxIdMap[m.source]; }
        else continue;

        if (voiceIdMap.count (m.targetNode) > 0) { r.targetIsVoice = true; r.targetNodeIdx = voiceIdMap[m.targetNode]; }
        else if (fxIdMap.count (m.targetNode) > 0) { r.targetIsVoice = false; r.targetNodeIdx = fxIdMap[m.targetNode]; }
        else continue;

        impl->modRoutes.push_back (r);
    }

    return true;
}

void CompiledDspEngine::process (float* left, float* right, int numSamples,
                                 const std::array<float, kMaxAutomatableSlots>& normalizedParams,
                                 const juce::MidiBuffer& midiMessages,
                                 double bpm)
{
    const float sr = static_cast<float> (impl->sampleRate);
    const float smoothCoeff = std::exp (-1.0f / (0.008f * sr)); // 8ms de-zipper
    const float glideCoeff = (impl->glideMs > 0.5f) ? std::exp (-1.0f / (impl->glideMs * 0.001f * sr)) : 0.0f;
    const double safeBpm = (bpm > 20.0 && bpm < 400.0) ? bpm : 120.0;

    if (impl->firstBlock)
    {
        for (int s = 0; s < kMaxAutomatableSlots; ++s)
        {
            if (impl->paramSlots[static_cast<size_t> (s)].active)
            {
                impl->smoothedNorm[static_cast<size_t> (s)] = normalizedParams[static_cast<size_t> (s)];
                impl->realParams[static_cast<size_t> (s)] = impl->paramSlots[static_cast<size_t> (s)].def.normalizedToReal (normalizedParams[static_cast<size_t> (s)]);
            }
        }
        impl->firstBlock = false;
    }

    auto midiIt = midiMessages.cbegin();
    const auto midiEnd = midiMessages.cend();

    for (int i = 0; i < numSamples; ++i)
    {
        // Sample-accurate MIDI dispatch
        while (midiIt != midiEnd && (*midiIt).samplePosition <= i)
        {
            const auto msg = (*midiIt).getMessage();
            if (msg.isNoteOn())
            {
                impl->triggerNoteOn (msg.getNoteNumber(), msg.getFloatVelocity());
                lastMidiFreqHz = midiToHz (static_cast<float> (msg.getNoteNumber()));
            }
            else if (msg.isNoteOff())
            {
                impl->triggerNoteOff (msg.getNoteNumber());
            }
            else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            {
                for (auto& v : impl->voices) v.gate = false;
            }
            else if (msg.isPitchWheel())
            {
                impl->pitchBendSemis = ((static_cast<float> (msg.getPitchWheelValue()) - 8192.0f) / 8192.0f) * 2.0f;
            }
            else if (msg.isControllerOfType (1))
            {
                impl->modWheel = static_cast<float> (msg.getControllerValue()) / 127.0f;
            }
            ++midiIt;
        }

        // Smooth all active automatable parameters
        for (int s = 0; s < kMaxAutomatableSlots; ++s)
        {
            if (impl->paramSlots[static_cast<size_t> (s)].active)
            {
                float& sm = impl->smoothedNorm[static_cast<size_t> (s)];
                sm = smoothCoeff * sm + (1.0f - smoothCoeff) * normalizedParams[static_cast<size_t> (s)];
                impl->realParams[static_cast<size_t> (s)] = impl->paramSlots[static_cast<size_t> (s)].def.normalizedToReal (sm);
            }
        }

        float busL = left[i];
        float busR = right ? right[i] : left[i];

        // 1) Process polyphonic synth voices (if any)
        if (impl->hasVoiceNodes)
        {
            float synthSumL = 0.0f;
            float synthSumR = 0.0f;
            const float bendRatio = std::pow (2.0f, impl->pitchBendSemis / 12.0f);

            for (auto& voice : impl->voices)
            {
                if (! voice.active)
                    continue;

                if (glideCoeff > 0.0f)
                    voice.currentFreqHz = glideCoeff * voice.currentFreqHz + (1.0f - glideCoeff) * voice.targetFreqHz;
                else
                    voice.currentFreqHz = voice.targetFreqHz;

                const float vFreq = voice.currentFreqHz * bendRatio;
                for (auto& vn : voice.nodes)
                    vn.clearModDeltas();

                // Apply voice-targeted modulations from previous sample
                for (const auto& r : impl->modRoutes)
                {
                    if (! r.targetIsVoice || r.targetNodeIdx < 0 || r.targetNodeIdx >= static_cast<int> (voice.nodes.size()))
                        continue;
                    float srcVal = 0.0f;
                    if (r.srcKind == ModSourceKind::VoiceNode && r.srcNodeIdx < static_cast<int> (voice.nodes.size()))
                        srcVal = voice.nodes[static_cast<size_t> (r.srcNodeIdx)].lastModOut;
                    else if (r.srcKind == ModSourceKind::FxNode && r.srcNodeIdx < static_cast<int> (impl->fxNodes.size()))
                        srcVal = impl->fxNodes[static_cast<size_t> (r.srcNodeIdx)].lastModOut;
                    else if (r.srcKind == ModSourceKind::Velocity)
                        srcVal = voice.velocity;
                    else if (r.srcKind == ModSourceKind::ModWheel)
                        srcVal = impl->modWheel;
                    else if (r.srcKind == ModSourceKind::NotePitch)
                        srcVal = (static_cast<float> (voice.midiNote) - 60.0f) / 60.0f;

                    if (! r.bipolar)
                        srcVal = std::max (0.0f, srcVal);
                    const float amt = (r.amountParamSlot >= 0) ? (r.baseAmount * impl->realParams[static_cast<size_t> (r.amountParamSlot)]) : r.baseAmount;
                    impl->applyModulationToNode (voice.nodes[static_cast<size_t> (r.targetNodeIdx)], r.targetField, srcVal * amt);
                }

                float vL = 0.0f, vR = 0.0f;
                bool hasAdsr = false;
                bool adsrAlive = false;

                for (size_t ni = 0; ni < voice.nodes.size(); ++ni)
                {
                    auto& vn = voice.nodes[ni];
                    if (vn.kind == NodeKind::Adsr)
                        hasAdsr = true;

                    float nInL = vL, nInR = vR;
                    if (! vn.inputNodeIndices.empty())
                    {
                        nInL = 0.0f; nInR = 0.0f;
                        for (int idx : vn.inputNodeIndices)
                        {
                            if (idx >= 0 && idx < static_cast<int> (ni))
                            {
                                nInL += voice.nodes[static_cast<size_t> (idx)].outL;
                                nInR += voice.nodes[static_cast<size_t> (idx)].outR;
                            }
                        }
                    }

                    processNodeSample (vn, nInL, nInR, impl->realParams, sr, vFreq, voice.velocity, voice.gate, safeBpm, adsrAlive);
                    vL = vn.outL;
                    vR = vn.outR;
                }

                if ((hasAdsr && ! adsrAlive) || (! hasAdsr && ! voice.gate))
                    voice.active = false;

                synthSumL += vL;
                synthSumR += vR;
            }

            busL += synthSumL * 0.45f;
            busR += synthSumR * 0.45f;
        }

        // 2) Process FX bus graph
        const float extInL = busL;
        const float extInR = busR;
        for (auto& fn : impl->fxNodes)
            fn.clearModDeltas();

        for (const auto& r : impl->modRoutes)
        {
            if (r.targetIsVoice || r.targetNodeIdx < 0 || r.targetNodeIdx >= static_cast<int> (impl->fxNodes.size()))
                continue;
            float srcVal = 0.0f;
            if (r.srcKind == ModSourceKind::FxNode && r.srcNodeIdx < static_cast<int> (impl->fxNodes.size()))
                srcVal = impl->fxNodes[static_cast<size_t> (r.srcNodeIdx)].lastModOut;
            else if (r.srcKind == ModSourceKind::ModWheel)
                srcVal = impl->modWheel;
            else
                continue;

            if (! r.bipolar)
                srcVal = std::max (0.0f, srcVal);
            const float amt = (r.amountParamSlot >= 0) ? (r.baseAmount * impl->realParams[static_cast<size_t> (r.amountParamSlot)]) : r.baseAmount;
            impl->applyModulationToNode (impl->fxNodes[static_cast<size_t> (r.targetNodeIdx)], r.targetField, srcVal * amt);
        }

        float curL = extInL;
        float curR = extInR;
        bool dummyAlive = false;
        for (size_t ni = 0; ni < impl->fxNodes.size(); ++ni)
        {
            auto& fn = impl->fxNodes[ni];
            float nInL = curL, nInR = curR;
            if (! fn.inputNodeIndices.empty())
            {
                nInL = 0.0f; nInR = 0.0f;
                for (int idx : fn.inputNodeIndices)
                {
                    if (idx == -1) { nInL += extInL; nInR += extInR; }
                    else if (idx >= 0 && idx < static_cast<int> (ni))
                    {
                        nInL += impl->fxNodes[static_cast<size_t> (idx)].outL;
                        nInR += impl->fxNodes[static_cast<size_t> (idx)].outR;
                    }
                }
            }
            processNodeSample (fn, nInL, nInR, impl->realParams, sr, 0.0f, 1.0f, true, safeBpm, dummyAlive);
            curL = fn.outL;
            curR = fn.outR;
        }

        left[i] = curL;
        if (right)
            right[i] = curR;
    }
}

} // namespace vvst
