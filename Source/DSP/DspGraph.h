#pragma once

#include "../Common/PluginSpec.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <memory>
#include <vector>

namespace vvst
{

struct CompiledParamSlot
{
    bool active = false;
    ParamDef def;
};

class CompiledDspEngine
{
public:
    static constexpr int kMaxVoices = 16;

    CompiledDspEngine();
    ~CompiledDspEngine();

    // Compiles a validated PluginSpec on a non-audio thread (pre-allocates all buffers & voices)
    bool compile (const PluginSpec& spec, double sampleRate, int maxBlockSize);

    // Real-time audio thread processing (ZERO heap allocations!)
    void process (float* left, float* right, int numSamples,
                  const std::array<float, kMaxAutomatableSlots>& normalizedParams,
                  const juce::MidiBuffer& midiMessages,
                  double bpm);

    // Returns current active MIDI fundamental frequency hint for 5-period oscilloscope (0 if none)
    float getLastMidiFreqHintHz() const noexcept { return lastMidiFreqHz; }
    bool isSynthOrHybrid() const noexcept { return synthActive; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    float lastMidiFreqHz = 0.0f;
    bool synthActive = false;
};

} // namespace vvst
