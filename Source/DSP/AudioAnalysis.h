#pragma once

#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>
#include <algorithm>

namespace vvst
{

struct FivePeriodScopeFrame
{
    static constexpr int kDefaultPoints = 512;
    static constexpr float kTargetPeriods = 5.0f;

    std::vector<float> samples; // Normalized display samples already scaled by verticalScale
    std::vector<float> rawSamples;
    float detectedHz = 0.0f;
    float periodSamples = 0.0f;
    float windowSamples = 0.0f;
    float windowMs = 0.0f;
    float peakAmplitude = 0.0f;
    float verticalScale = 1.0f;
    float clarity = 0.0f;
    bool pitchLocked = false;
    bool hasSignal = false;
    juce::String noteName = "--";
};

class AudioAnalysisEngine
{
public:
    static constexpr int kRingSize = 32768; // Power of 2: ~0.74s at 44.1kHz (holds 5 periods down to ~14 Hz)
    static constexpr int kRingMask = kRingSize - 1;
    static constexpr int kFftOrder = 11;    // 2048-point FFT
    static constexpr int kFftSize = 1 << kFftOrder;

    AudioAnalysisEngine()
        : fft (kFftOrder),
          window (kFftSize, juce::dsp::WindowingFunction<float>::hann)
    {
        ringMono.fill (0.0f);
        fftData.fill (0.0f);
        smoothedSpectrum.fill (-96.0f);
    }

    void prepare (double sr) noexcept
    {
        sampleRate.store ((sr > 8000.0) ? sr : 44100.0, std::memory_order_relaxed);
    }

    // Called on the audio thread (lock-free, zero allocation)
    void pushBlock (const float* left, const float* right, int numSamples, float midiFreqHintHz = 0.0f) noexcept
    {
        uint32_t w = writePos.load (std::memory_order_relaxed);
        for (int i = 0; i < numSamples; ++i)
        {
            const float l = left ? left[i] : 0.0f;
            const float r = right ? right[i] : l;
            ringMono[w & kRingMask] = 0.5f * (l + r);
            ++w;
        }
        writePos.store (w, std::memory_order_release);
        if (midiFreqHintHz > 15.0f && midiFreqHintHz < 8000.0f)
            lastMidiHintHz.store (midiFreqHintHz, std::memory_order_relaxed);
    }

    // Pure pitch-period estimator using McLeod Pitch Method (NSDF) with parabolic interpolation
    static bool estimatePeriodNSDF (const float* buf, int length, double sr,
                                    float& outPeriodSamples, float& outClarity) noexcept
    {
        const int minLag = std::max (8, static_cast<int> (std::floor (sr / 4000.0)));
        const int maxLag = std::min (length / 2 - 2, static_cast<int> (std::ceil (sr / 25.0)));
        if (maxLag <= minLag + 4)
            return false;

        // Remove DC mean & measure energy
        double mean = 0.0;
        for (int i = 0; i < length; ++i)
            mean += buf[i];
        mean /= static_cast<double> (length);

        const int W = length - maxLag;
        if (W < 64)
            return false;

        // Check signal presence
        double rmsAcc = 0.0;
        for (int i = 0; i < length; ++i)
        {
            const double v = buf[i] - mean;
            rmsAcc += v * v;
        }
        const double rms = std::sqrt (rmsAcc / static_cast<double> (length));
        if (rms < 1.0e-4)
            return false;

        // Compute NSDF(tau) = 2 * sum(x[i]*x[i+tau]) / (sum(x[i]^2) + sum(x[i+tau]^2))
        // Step by 1 for exact period accuracy; W <= 2048 so fast on UI thread (~0.3ms)
        std::vector<float> nsdf (static_cast<size_t> (maxLag + 1), 0.0f);

        // Prefix sums of squared centered signal for O(1) denominator
        std::vector<double> x (static_cast<size_t> (length));
        std::vector<double> sqPrefix (static_cast<size_t> (length + 1), 0.0);
        for (int i = 0; i < length; ++i)
        {
            const double v = buf[i] - mean;
            x[static_cast<size_t> (i)] = v;
            sqPrefix[static_cast<size_t> (i + 1)] = sqPrefix[static_cast<size_t> (i)] + v * v;
        }

        const double e0 = sqPrefix[static_cast<size_t> (W)] - sqPrefix[0];

        for (int tau = minLag; tau <= maxLag; ++tau)
        {
            double acf = 0.0;
            const double* pA = x.data();
            const double* pB = x.data() + tau;
            for (int i = 0; i < W; ++i)
                acf += pA[i] * pB[i];

            const double eTau = sqPrefix[static_cast<size_t> (W + tau)] - sqPrefix[static_cast<size_t> (tau)];
            const double denom = e0 + eTau;
            nsdf[static_cast<size_t> (tau)] = (denom > 1.0e-12) ? static_cast<float> (2.0 * acf / denom) : 0.0f;
        }

        // Find key maxima (positive lobes after a negative-to-positive zero crossing)
        struct Peak { int lag; float val; };
        std::vector<Peak> keyMaxima;
        bool inPositiveLobe = false;
        int bestLagInLobe = -1;
        float bestValInLobe = -1.0f;

        for (int tau = minLag + 1; tau < maxLag; ++tau)
        {
            const float prev = nsdf[static_cast<size_t> (tau - 1)];
            const float cur = nsdf[static_cast<size_t> (tau)];

            if (prev <= 0.0f && cur > 0.0f)
            {
                inPositiveLobe = true;
                bestLagInLobe = tau;
                bestValInLobe = cur;
            }
            else if (inPositiveLobe)
            {
                if (cur > bestValInLobe)
                {
                    bestValInLobe = cur;
                    bestLagInLobe = tau;
                }
                if (cur <= 0.0f)
                {
                    if (bestLagInLobe > 0 && bestValInLobe > 0.1f)
                        keyMaxima.push_back ({ bestLagInLobe, bestValInLobe });
                    inPositiveLobe = false;
                }
            }
        }
        if (inPositiveLobe && bestLagInLobe > 0 && bestValInLobe > 0.1f)
            keyMaxima.push_back ({ bestLagInLobe, bestValInLobe });

        if (keyMaxima.empty())
            return false;

        float globalMax = 0.0f;
        for (const auto& pk : keyMaxima)
            globalMax = std::max (globalMax, pk.val);

        if (globalMax < 0.35f)
            return false;

        // First key maximum >= 0.88 * globalMax gives true fundamental without octave errors
        const float threshold = 0.88f * globalMax;
        int chosenLag = keyMaxima.front().lag;
        float chosenVal = keyMaxima.front().val;
        for (const auto& pk : keyMaxima)
        {
            if (pk.val >= threshold)
            {
                chosenLag = pk.lag;
                chosenVal = pk.val;
                break;
            }
        }

        // Parabolic interpolation around chosenLag for sub-sample precision
        float refinedLag = static_cast<float> (chosenLag);
        if (chosenLag > minLag && chosenLag < maxLag)
        {
            const float y1 = nsdf[static_cast<size_t> (chosenLag - 1)];
            const float y2 = nsdf[static_cast<size_t> (chosenLag)];
            const float y3 = nsdf[static_cast<size_t> (chosenLag + 1)];
            const float denom = (y1 - 2.0f * y2 + y3);
            if (std::abs (denom) > 1.0e-7f)
            {
                const float delta = 0.5f * (y1 - y3) / denom;
                refinedLag += std::clamp (delta, -0.5f, 0.5f);
            }
        }

        outPeriodSamples = refinedLag;
        outClarity = chosenVal;
        return true;
    }

    static juce::String freqToNoteName (float hz)
    {
        if (hz < 15.0f || hz > 20000.0f)
            return "--";
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const double midi = 69.0 + 12.0 * std::log2 (static_cast<double> (hz) / 440.0);
        const int rounded = static_cast<int> (std::round (midi));
        const int noteIdx = ((rounded % 12) + 12) % 12;
        const int octave = (rounded / 12) - 1;
        return juce::String (names[noteIdx]) + juce::String (octave);
    }

    // Extracts EXACTLY 5 periods of the current sound with pitch lock + automatic vertical zoom
    FivePeriodScopeFrame extractFivePeriodFrame (int numPoints = FivePeriodScopeFrame::kDefaultPoints)
    {
        FivePeriodScopeFrame frame;
        numPoints = std::max (64, numPoints);
        frame.samples.assign (static_cast<size_t> (numPoints), 0.0f);
        frame.rawSamples.assign (static_cast<size_t> (numPoints), 0.0f);

        const double sr = sampleRate.load (std::memory_order_relaxed);
        const uint32_t w = writePos.load (std::memory_order_acquire);

        // Copy latest 16384 samples linearly (enough for 5 periods down to 15 Hz at 48kHz)
        constexpr int kCopyLen = 16384;
        std::vector<float> recent (kCopyLen);
        const uint32_t startRing = w - static_cast<uint32_t> (kCopyLen);
        for (int i = 0; i < kCopyLen; ++i)
            recent[static_cast<size_t> (i)] = ringMono[(startRing + static_cast<uint32_t> (i)) & kRingMask];

        // Check signal presence in most recent 2048 samples
        float recentPeak = 0.0f;
        for (int i = kCopyLen - 2048; i < kCopyLen; ++i)
            recentPeak = std::max (recentPeak, std::abs (recent[static_cast<size_t> (i)]));

        frame.hasSignal = (recentPeak > 1.0e-4f);

        // Run NSDF pitch detection on the latest 4096 samples
        constexpr int kPitchWindow = 4096;
        float detectedPeriod = 0.0f;
        float clarity = 0.0f;
        const bool foundPitch = frame.hasSignal
            && estimatePeriodNSDF (recent.data() + (kCopyLen - kPitchWindow), kPitchWindow, sr, detectedPeriod, clarity);

        if (foundPitch && clarity >= 0.45f)
        {
            // Smooth small pitch jitter, snap immediately on note changes (> 4%)
            if (smoothedPeriodSamples > 0.0f
                && std::abs (detectedPeriod - smoothedPeriodSamples) / smoothedPeriodSamples < 0.04f)
            {
                smoothedPeriodSamples = 0.75f * smoothedPeriodSamples + 0.25f * detectedPeriod;
            }
            else
            {
                smoothedPeriodSamples = detectedPeriod;
            }
            frame.pitchLocked = true;
            frame.clarity = clarity;
        }
        else
        {
            const float hintHz = lastMidiHintHz.load (std::memory_order_relaxed);
            if (frame.hasSignal && hintHz > 20.0f && hintHz < 4000.0f)
            {
                smoothedPeriodSamples = static_cast<float> (sr / hintHz);
                frame.pitchLocked = true;
                frame.clarity = clarity;
            }
            else if (smoothedPeriodSamples <= 0.0f)
            {
                // Default fallback: 100 Hz (so 5 periods = 50 ms)
                smoothedPeriodSamples = static_cast<float> (sr / 100.0);
            }
        }

        const float period = std::clamp (smoothedPeriodSamples, static_cast<float> (sr / 4000.0), static_cast<float> (sr / 22.0));
        const float fivePeriodsSamples = FivePeriodScopeFrame::kTargetPeriods * period;

        frame.periodSamples = period;
        frame.windowSamples = fivePeriodsSamples;
        frame.detectedHz = static_cast<float> (sr / period);
        frame.windowMs = static_cast<float> (1000.0 * fivePeriodsSamples / sr);
        frame.noteName = frame.hasSignal ? freqToNoteName (frame.detectedHz) : "--";

        // Compute local DC midpoint over recent window for clean trigger crossing
        double dcSum = 0.0;
        const int dcLen = std::min (kCopyLen, std::max (256, static_cast<int> (std::ceil (fivePeriodsSamples))));
        for (int i = kCopyLen - dcLen; i < kCopyLen; ++i)
            dcSum += recent[static_cast<size_t> (i)];
        const float dcMid = static_cast<float> (dcSum / static_cast<double> (dcLen));

        // Find stable rising zero-crossing trigger so the 5 periods start cleanly at phase 0
        // and leave at least fivePeriodsSamples ahead of the trigger point
        const int maxTriggerIdx = kCopyLen - static_cast<int> (std::ceil (fivePeriodsSamples)) - 4;
        const int searchSpan = std::min (maxTriggerIdx - 2, std::max (64, static_cast<int> (std::ceil (period * 1.5f))));
        float triggerPos = static_cast<float> (std::max (2, maxTriggerIdx));

        if (frame.hasSignal && maxTriggerIdx > 4)
        {
            const int searchStart = std::max (2, maxTriggerIdx - searchSpan);
            for (int i = maxTriggerIdx; i >= searchStart; --i)
            {
                const float sPrev = recent[static_cast<size_t> (i - 1)] - dcMid;
                const float sCurr = recent[static_cast<size_t> (i)] - dcMid;
                if (sPrev <= 0.0f && sCurr > 0.0f)
                {
                    const float frac = (sCurr - sPrev > 1.0e-9f) ? (-sPrev / (sCurr - sPrev)) : 0.0f;
                    triggerPos = static_cast<float> (i - 1) + std::clamp (frac, 0.0f, 1.0f);
                    break;
                }
            }
        }

        // Resample EXACTLY 5.0 * period samples into numPoints using cubic Hermite interpolation
        float windowPeak = 0.0f;
        const double step = static_cast<double> (fivePeriodsSamples) / static_cast<double> (numPoints - 1);

        for (int i = 0; i < numPoints; ++i)
        {
            const double pos = static_cast<double> (triggerPos) + static_cast<double> (i) * step;
            const int idx = std::clamp (static_cast<int> (std::floor (pos)), 1, kCopyLen - 3);
            const float t = static_cast<float> (pos - static_cast<double> (idx));

            const float y0 = recent[static_cast<size_t> (idx - 1)];
            const float y1 = recent[static_cast<size_t> (idx)];
            const float y2 = recent[static_cast<size_t> (idx + 1)];
            const float y3 = recent[static_cast<size_t> (idx + 2)];

            // Catmull-Rom cubic interpolation for silky high-frequency waves
            const float a0 = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
            const float a1 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float a2 = -0.5f * y0 + 0.5f * y2;
            const float a3 = y1;
            const float val = ((a0 * t + a1) * t + a2) * t + a3;

            frame.rawSamples[static_cast<size_t> (i)] = val;
            windowPeak = std::max (windowPeak, std::abs (val));
        }

        // Automatic vertical zoom: fill ~85% of vertical height smoothly (clamped so silence doesn't zoom into noise)
        frame.peakAmplitude = windowPeak;
        const float targetZoom = frame.hasSignal
            ? (0.86f / std::clamp (windowPeak, 0.04f, 4.0f))
            : 1.0f;

        if (targetZoom < smoothedVerticalZoom)
            smoothedVerticalZoom = 0.35f * smoothedVerticalZoom + 0.65f * targetZoom; // fast zoom-out
        else
            smoothedVerticalZoom = 0.90f * smoothedVerticalZoom + 0.10f * targetZoom; // gentle zoom-in

        frame.verticalScale = std::clamp (smoothedVerticalZoom, 0.25f, 20.0f);
        for (int i = 0; i < numPoints; ++i)
            frame.samples[static_cast<size_t> (i)] = std::clamp (frame.rawSamples[static_cast<size_t> (i)] * frame.verticalScale, -1.0f, 1.0f);

        return frame;
    }

    // Computes smoothed logarithmic FFT magnitude spectrum in dB [-90 .. 0] across `numBins` log-spaced bands (20 Hz .. 20 kHz)
    void extractLogSpectrum (std::vector<float>& outDb, int numBins = 96)
    {
        outDb.assign (static_cast<size_t> (numBins), -90.0f);
        const double sr = sampleRate.load (std::memory_order_relaxed);
        const uint32_t w = writePos.load (std::memory_order_acquire);

        fftData.fill (0.0f);
        const uint32_t startRing = w - static_cast<uint32_t> (kFftSize);
        for (int i = 0; i < kFftSize; ++i)
            fftData[static_cast<size_t> (i)] = ringMono[(startRing + static_cast<uint32_t> (i)) & kRingMask];

        window.multiplyWithWindowingTable (fftData.data(), kFftSize);
        fft.performFrequencyOnlyForwardTransform (fftData.data());

        constexpr float minFreq = 24.0f;
        const float maxFreq = std::min (20000.0f, static_cast<float> (sr * 0.48));
        const float logMin = std::log10 (minFreq);
        const float logMax = std::log10 (maxFreq);
        const float binHz = static_cast<float> (sr / static_cast<double> (kFftSize));

        if (static_cast<int> (smoothedSpectrum.size()) < numBins)
            smoothedSpectrum.fill (-90.0f);

        for (int b = 0; b < numBins; ++b)
        {
            const float f0 = std::pow (10.0f, logMin + (logMax - logMin) * (static_cast<float> (b) / static_cast<float> (numBins)));
            const float f1 = std::pow (10.0f, logMin + (logMax - logMin) * (static_cast<float> (b + 1) / static_cast<float> (numBins)));

            const int idx0 = std::clamp (static_cast<int> (std::floor (f0 / binHz)), 1, kFftSize / 2 - 1);
            const int idx1 = std::clamp (static_cast<int> (std::ceil (f1 / binHz)), idx0, kFftSize / 2 - 1);

            float maxMag = 0.0f;
            for (int k = idx0; k <= idx1; ++k)
                maxMag = std::max (maxMag, fftData[static_cast<size_t> (k)]);

            const float normMag = maxMag / (static_cast<float> (kFftSize) * 0.25f);
            const float db = (normMag > 1.0e-5f) ? (20.0f * std::log10 (normMag)) : -96.0f;
            const float clamped = std::clamp (db, -90.0f, 0.0f);

            // Fast attack, smooth decay
            float& sm = smoothedSpectrum[static_cast<size_t> (b)];
            sm = (clamped > sm) ? (0.45f * sm + 0.55f * clamped) : (0.84f * sm + 0.16f * clamped);
            outDb[static_cast<size_t> (b)] = sm;
        }
    }

private:
    std::array<float, kRingSize> ringMono {};
    std::atomic<uint32_t> writePos { 0 };
    std::atomic<double> sampleRate { 44100.0 };
    std::atomic<float> lastMidiHintHz { 0.0f };

    float smoothedPeriodSamples = 0.0f;
    float smoothedVerticalZoom = 1.0f;

    juce::dsp::FFT fft;
    juce::dsp::WindowingFunction<float> window;
    std::array<float, kFftSize * 2> fftData {};
    std::array<float, 256> smoothedSpectrum {};
};

} // namespace vvst
