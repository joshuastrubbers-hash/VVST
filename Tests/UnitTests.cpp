#include "../Source/Common/PluginSpec.h"
#include "../Source/Common/ThemePresets.h"
#include "../Source/Common/StarterPresets.h"
#include "../Source/Common/GlobalConfig.h"
#include "../Source/DSP/SafetyLimiter.h"
#include "../Source/DSP/AudioAnalysis.h"
#include "../Source/DSP/DspGraph.h"
#include "../Source/AI/GeminiClient.h"

#include <iostream>
#include <cmath>
#include <limits>
#include <vector>

using namespace vvst;

static int gFailures = 0;

#define VVST_ASSERT(cond, msg) \
    do { \
        if (! (cond)) { \
            std::cerr << "[FAIL] " << (msg) << " (line " << __LINE__ << ")\n"; \
            ++gFailures; \
        } \
    } while (0)

static void testStarterPresetsAndDsp()
{
    std::cout << "Running testStarterPresetsAndDsp...\n";
    const auto& starters = getStarterPresets();
    VVST_ASSERT (starters.size() == 6, "Expected 6 starter presets");

    constexpr double sr = 48000.0;
    constexpr int blockSize = 512;

    for (const auto& entry : starters)
    {
        PluginSpec spec;
        ValidationResult val;
        const bool parsed = parsePluginSpecFromJson (entry.jsonSpec, spec, val);
        VVST_ASSERT (parsed && val.ok, "Starter preset failed validation: " + entry.name.toStdString() + " -> " + val.toSummary().toStdString());

        // Round-trip JSON test
        spec.localManual = "Keep warm analog vibe for " + spec.name;
        const auto roundTripJson = pluginSpecToJson (spec, true, true);
        PluginSpec spec2;
        ValidationResult val2;
        VVST_ASSERT (parsePluginSpecFromJson (roundTripJson, spec2, val2), "JSON round-trip failed for " + entry.name.toStdString());
        VVST_ASSERT (spec2.localManual == spec.localManual, "localManual lost in JSON round-trip");
        VVST_ASSERT (spec2.parameters.size() == spec.parameters.size(), "Parameter count mismatch after round-trip");

        // Compile & process audio
        CompiledDspEngine engine;
        VVST_ASSERT (engine.compile (spec2, sr, blockSize), "Compile failed for " + entry.name.toStdString());

        std::array<float, kMaxAutomatableSlots> normParams {};
        for (const auto& p : spec2.parameters)
            normParams[static_cast<size_t> (p.slot)] = p.realToNormalized (p.defaultValue);

        std::vector<float> bufL (blockSize, 0.0f);
        std::vector<float> bufR (blockSize, 0.0f);
        juce::MidiBuffer midi;

        if (spec2.mode == "synth")
        {
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.9f), 0);
        }
        else
        {
            for (int i = 0; i < blockSize; ++i)
            {
                const float s = 0.4f * std::sin (2.0f * 3.14159265f * 220.0f * static_cast<float> (i) / static_cast<float> (sr));
                bufL[static_cast<size_t> (i)] = s;
                bufR[static_cast<size_t> (i)] = s;
            }
        }

        engine.process (bufL.data(), bufR.data(), blockSize, normParams, midi, 128.0);

        float maxAbs = 0.0f;
        bool allFinite = true;
        for (int i = 0; i < blockSize; ++i)
        {
            if (! std::isfinite (bufL[static_cast<size_t> (i)]) || ! std::isfinite (bufR[static_cast<size_t> (i)]))
                allFinite = false;
            maxAbs = std::max (maxAbs, std::max (std::abs (bufL[static_cast<size_t> (i)]), std::abs (bufR[static_cast<size_t> (i)])));
        }
        VVST_ASSERT (allFinite, "Non-finite DSP output for " + entry.name.toStdString());
        VVST_ASSERT (maxAbs > 1e-4f, "Expected audible output from " + entry.name.toStdString());
    }
}

static void testGlobalConfigAndDualManuals()
{
    std::cout << "Running testGlobalConfigAndDualManuals...\n";
    auto tmpFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("vvst_unit_test_config.json");
    tmpFile.deleteFile();

    GlobalConfig cfg;
    cfg.geminiApiKey = "test-key-123";
    cfg.geminiModel = "gemini-2.5-pro";
    cfg.defaultGlobalManual = "GLOBAL_RULE: Always include a Mix knob and keep gains calibrated.";
    cfg.defaultThemeId = "cyberpunk_neon";
    VVST_ASSERT (GlobalConfigStore::save (cfg, tmpFile), "Failed to save GlobalConfig JSON");

    auto loaded = GlobalConfigStore::load (tmpFile);
    tmpFile.deleteFile();

    VVST_ASSERT (loaded.geminiApiKey == cfg.geminiApiKey, "API key mismatch");
    VVST_ASSERT (loaded.geminiModel == cfg.geminiModel, "Model mismatch");
    VVST_ASSERT (loaded.defaultGlobalManual == cfg.defaultGlobalManual, "Global manual mismatch");
    VVST_ASSERT (loaded.defaultThemeId == cfg.defaultThemeId, "Default theme mismatch");

    PluginSpec spec = getDefaultStarterSpec (false);
    spec.localManual = "LOCAL_RULE: This specific plugin must stay strictly mono-compatible and vintage.";
    const auto sysPrompt = GeminiClient::buildSystemInstruction (loaded, spec, false);
    VVST_ASSERT (sysPrompt.contains ("GLOBAL_RULE"), "System instruction missing Global Default Manual");
    VVST_ASSERT (sysPrompt.contains ("LOCAL_RULE"), "System instruction missing Local Plugin Manual");
}

static void testFivePeriodOscilloscopeAccuracy()
{
    std::cout << "Running testFivePeriodOscilloscopeAccuracy...\n";
    constexpr double sr = 48000.0;
    const float testFreqs[] = { 110.0f, 440.0f, 1000.0f };

    for (float freq : testFreqs)
    {
        AudioAnalysisEngine analysis;
        analysis.prepare (sr);

        // Push 20000 samples of a quiet (0.15 amplitude) harmonic waveform to verify BOTH 5-period lock AND auto vertical zoom!
        constexpr int total = 20000;
        std::vector<float> sig (total);
        for (int i = 0; i < total; ++i)
        {
            const double ph = 2.0 * 3.14159265358979323846 * freq * static_cast<double> (i) / sr;
            sig[static_cast<size_t> (i)] = static_cast<float> (0.12 * std::sin (ph) + 0.03 * std::sin (2.0 * ph));
        }
        analysis.pushBlock (sig.data(), sig.data(), total, 0.0f);

        // Run a few frames so vertical zoom settles smoothly
        FivePeriodScopeFrame frame;
        for (int f = 0; f < 30; ++f)
            frame = analysis.extractFivePeriodFrame (512);

        const float expectedPeriod = static_cast<float> (sr / freq);
        const float expectedWindow = 5.0f * expectedPeriod;
        const float freqErrPct = std::abs (frame.detectedHz - freq) / freq * 100.0f;
        const float winErrPct = std::abs (frame.windowSamples - expectedWindow) / expectedWindow * 100.0f;

        float displayPeak = 0.0f;
        for (float s : frame.samples)
            displayPeak = std::max (displayPeak, std::abs (s));

        VVST_ASSERT (frame.pitchLocked, "Oscilloscope did not pitch-lock at " + std::to_string (freq) + " Hz");
        VVST_ASSERT (freqErrPct < 1.0f, "Detected freq error > 1% at " + std::to_string (freq) + " Hz (got " + std::to_string (frame.detectedHz) + ")");
        VVST_ASSERT (winErrPct < 1.0f, "5-period window error > 1% at " + std::to_string (freq) + " Hz");
        VVST_ASSERT (displayPeak > 0.72f && displayPeak <= 1.0f, "Auto vertical zoom did not frame quiet waveform properly (peak=" + std::to_string (displayPeak) + ")");

        // Count rising zero crossings in the 5-period window (should be ~5 periods => 4 or 5 crossings)
        int risingCrossings = 0;
        for (size_t i = 1; i < frame.samples.size(); ++i)
            if (frame.samples[i - 1] <= 0.0f && frame.samples[i] > 0.0f)
                ++risingCrossings;
        VVST_ASSERT (risingCrossings >= 4 && risingCrossings <= 6,
                     "Expected ~5 periods in scope window (got " + std::to_string (risingCrossings) + " crossings at " + std::to_string (freq) + " Hz)");
    }
}

static void testSafetyLimiter()
{
    std::cout << "Running testSafetyLimiter...\n";
    SafetyLimiter lim;
    lim.prepare (48000.0);

    std::vector<float> l (256, 25.0f), r (256, -25.0f);
    l[5] = std::numeric_limits<float>::quiet_NaN();
    r[10] = std::numeric_limits<float>::infinity();

    lim.processStereo (l.data(), r.data(), 256);
    for (int i = 0; i < 256; ++i)
    {
        VVST_ASSERT (std::isfinite (l[static_cast<size_t> (i)]) && std::isfinite (r[static_cast<size_t> (i)]), "SafetyLimiter allowed NaN/Inf");
        VVST_ASSERT (std::abs (l[static_cast<size_t> (i)]) <= 1.0f && std::abs (r[static_cast<size_t> (i)]) <= 1.0f, "SafetyLimiter exceeded 1.0 ceiling");
    }
    VVST_ASSERT (lim.consumeSafetyTriggered(), "SafetyLimiter should report safetyTriggered on hot signal");
}

static void testGeminiReplyParser()
{
    std::cout << "Running testGeminiReplyParser...\n";
    const juce::String fencedReply =
        "Here is your custom plugin:\n```json\n"
        "{\n"
        "  \"assistantMessage\": \"Created a lush stereo chorus with warm filter.\",\n"
        "  \"plugin\": {\n"
        "    \"name\": \"Velvet Chorus\",\n"
        "    \"subtitle\": \"Warm Analog Ensemble\",\n"
        "    \"mode\": \"effect\",\n"
        "    \"themeId\": \"glass_aurora\",\n"
        "    \"parameters\": [\n"
        "      { \"slot\": 0, \"id\": \"rate\", \"name\": \"Rate\", \"unit\": \"Hz\", \"type\": \"float\", \"min\": 0.1, \"max\": 5.0, \"default\": 0.8, \"skew\": 0.5 },\n"
        "      { \"slot\": 1, \"id\": \"depth\", \"name\": \"Depth\", \"unit\": \"%\", \"type\": \"float\", \"min\": 0.0, \"max\": 100.0, \"default\": 55.0, \"skew\": 1.0 }\n"
        "    ],\n"
        "    \"dsp\": {\n"
        "      \"fxNodes\": [\n"
        "        { \"id\": \"ch1\", \"type\": \"chorus\", \"params\": { \"rate\": { \"param\": \"rate\" }, \"depth\": { \"param\": \"depth\", \"scale\": 0.01 }, \"mix\": 0.65 } }\n"
        "      ]\n"
        "    }\n"
        "  }\n"
        "}\n```";

    PluginSpec base = getDefaultStarterSpec (false);
    base.localManual = "Preserve me!";

    PluginSpec out;
    juce::String msg;
    ValidationResult val;
    VVST_ASSERT (GeminiClient::parseAiReplyJson (fencedReply, base, out, msg, val), "Failed to parse fenced Gemini JSON reply: " + val.toSummary().toStdString());
    VVST_ASSERT (out.name == "Velvet Chorus", "Unexpected parsed plugin name");
    VVST_ASSERT (out.localManual == "Preserve me!", "parseAiReplyJson failed to preserve instance localManual");
    VVST_ASSERT (! out.ui.sections.empty(), "Auto-UI generator should populate sections if omitted");
    VVST_ASSERT (msg.contains ("chorus"), "Assistant message missing");
}

int main()
{
    testStarterPresetsAndDsp();
    testGlobalConfigAndDualManuals();
    testFivePeriodOscilloscopeAccuracy();
    testSafetyLimiter();
    testGeminiReplyParser();

    if (gFailures == 0)
    {
        std::cout << "\nALL VVST UNIT TESTS PASSED!\n";
        return 0;
    }
    std::cerr << "\nVVST UNIT TESTS FAILED (" << gFailures << " failure(s)).\n";
    return 1;
}
