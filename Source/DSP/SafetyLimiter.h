#pragma once

#include <atomic>
#include <cmath>
#include <algorithm>

namespace vvst
{

class SafetyLimiter
{
public:
    void prepare (double sr) noexcept
    {
        sampleRate = (sr > 1000.0) ? sr : 44100.0;
        // ~10 Hz DC blocker coefficient
        dcR = static_cast<float> (std::exp (-2.0 * 3.14159265358979323846 * 10.0 / sampleRate));
        reset();
    }

    void reset() noexcept
    {
        for (int c = 0; c < 2; ++c)
        {
            dcPrevIn[c] = 0.0f;
            dcPrevOut[c] = 0.0f;
        }
        limiterEnv = 1.0f;
        inputPeakL.store (0.0f, std::memory_order_relaxed);
        inputPeakR.store (0.0f, std::memory_order_relaxed);
        outputPeakL.store (0.0f, std::memory_order_relaxed);
        outputPeakR.store (0.0f, std::memory_order_relaxed);
        safetyTriggered.store (false, std::memory_order_relaxed);
    }

    static inline float sanitize (float x) noexcept
    {
        if (! std::isfinite (x))
            return 0.0f;
        if (std::abs (x) < 1.0e-20f)
            return 0.0f;
        return x;
    }

    void updateInputMeters (const float* left, const float* right, int numSamples) noexcept
    {
        float pkL = 0.0f, pkR = 0.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            pkL = std::max (pkL, std::abs (sanitize (left[i])));
            pkR = std::max (pkR, std::abs (sanitize (right ? right[i] : left[i])));
        }
        const float prevL = inputPeakL.load (std::memory_order_relaxed);
        const float prevR = inputPeakR.load (std::memory_order_relaxed);
        inputPeakL.store (std::max (pkL, prevL * 0.85f), std::memory_order_relaxed);
        inputPeakR.store (std::max (pkR, prevR * 0.85f), std::memory_order_relaxed);
    }

    void processStereo (float* left, float* right, int numSamples) noexcept
    {
        const float relCoeff = static_cast<float> (std::exp (-1.0 / (0.060 * sampleRate)));
        float pkL = 0.0f, pkR = 0.0f;
        bool clipped = false;

        for (int i = 0; i < numSamples; ++i)
        {
            float sL = sanitize (left[i]);
            float sR = sanitize (right ? right[i] : left[i]);

            // DC blocker
            const float yL = sL - dcPrevIn[0] + dcR * dcPrevOut[0];
            dcPrevIn[0] = sL;
            dcPrevOut[0] = sanitize (yL);

            const float yR = sR - dcPrevIn[1] + dcR * dcPrevOut[1];
            dcPrevIn[1] = sR;
            dcPrevOut[1] = sanitize (yR);

            // Hard safety guard against runaway feedback before soft limiter
            float aL = std::clamp (yL, -16.0f, 16.0f);
            float aR = std::clamp (yR, -16.0f, 16.0f);

            const float peak = std::max (std::abs (aL), std::abs (aR));
            constexpr float ceiling = 0.96f;
            float targetGain = 1.0f;
            if (peak > ceiling)
            {
                targetGain = ceiling / peak;
                clipped = true;
            }

            if (targetGain < limiterEnv)
                limiterEnv = targetGain; // instant attack for ear protection
            else
                limiterEnv = relCoeff * limiterEnv + (1.0f - relCoeff) * targetGain;

            aL *= limiterEnv;
            aR *= limiterEnv;

            // Final soft tanh ceiling at 0.99
            if (std::abs (aL) > 0.92f)
                aL = 0.99f * std::tanh (aL / 0.99f);
            if (std::abs (aR) > 0.92f)
                aR = 0.99f * std::tanh (aR / 0.99f);

            left[i] = aL;
            if (right)
                right[i] = aR;

            pkL = std::max (pkL, std::abs (aL));
            pkR = std::max (pkR, std::abs (aR));
        }

        const float prevL = outputPeakL.load (std::memory_order_relaxed);
        const float prevR = outputPeakR.load (std::memory_order_relaxed);
        outputPeakL.store (std::max (pkL, prevL * 0.85f), std::memory_order_relaxed);
        outputPeakR.store (std::max (pkR, prevR * 0.85f), std::memory_order_relaxed);
        if (clipped)
            safetyTriggered.store (true, std::memory_order_relaxed);
    }

    float getInputPeakL() const noexcept { return inputPeakL.load (std::memory_order_relaxed); }
    float getInputPeakR() const noexcept { return inputPeakR.load (std::memory_order_relaxed); }
    float getOutputPeakL() const noexcept { return outputPeakL.load (std::memory_order_relaxed); }
    float getOutputPeakR() const noexcept { return outputPeakR.load (std::memory_order_relaxed); }
    bool consumeSafetyTriggered() noexcept { return safetyTriggered.exchange (false, std::memory_order_relaxed); }

private:
    double sampleRate = 44100.0;
    float dcR = 0.9985f;
    float dcPrevIn[2] = { 0.0f, 0.0f };
    float dcPrevOut[2] = { 0.0f, 0.0f };
    float limiterEnv = 1.0f;

    std::atomic<float> inputPeakL { 0.0f };
    std::atomic<float> inputPeakR { 0.0f };
    std::atomic<float> outputPeakL { 0.0f };
    std::atomic<float> outputPeakR { 0.0f };
    std::atomic<bool> safetyTriggered { false };
};

} // namespace vvst
