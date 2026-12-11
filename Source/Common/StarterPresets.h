#pragma once

#include "PluginSpec.h"
#include <vector>

namespace vvst
{

struct StarterPresetEntry
{
    juce::String id;
    juce::String name;
    juce::String category; // "Effect" or "Synth"
    juce::String jsonSpec;
};

const std::vector<StarterPresetEntry>& getStarterPresets();
PluginSpec getDefaultStarterSpec (bool isSynth);
PluginSpec getStarterSpecById (const juce::String& id, bool isSynthFallback);

} // namespace vvst
