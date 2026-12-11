#pragma once

#include <juce_core/juce_core.h>

namespace vvst
{

struct GlobalConfig
{
    juce::String geminiApiKey;
    juce::String geminiModel = "gemini-2.5-flash";
    juce::String defaultGlobalManual =
        "Design musical, studio-grade, zero-aliasing audio plugins with clean ergonomics. "
        "Keep controls well-grouped into logical sections with meaningful ranges, logarithmic skew for frequency parameters, "
        "and sensible defaults that sound great immediately. Every visual control must map cleanly to an automatable parameter slot.";
    juce::String defaultThemeId = "studio_dark";
    bool showChatByDefault = true;
    int maxSelfHealRetries = 2;

    // Resolve API key: explicit saved key takes precedence, else GEMINI_API_KEY env var
    juce::String getEffectiveApiKey() const;

    // Combine Global Default Manual + Per-Instance Local Manual
    static juce::String combineManuals (const juce::String& globalManual, const juce::String& localManual);
};

class GlobalConfigStore
{
public:
    static juce::File getConfigDirectory();
    static juce::File getConfigFile();
    static juce::File getPresetsDirectory();

    static GlobalConfig load (const juce::File& customFile = {});
    static bool save (const GlobalConfig& config, const juce::File& customFile = {});

    static juce::var toVar (const GlobalConfig& config);
    static GlobalConfig fromVar (const juce::var& v);
};

} // namespace vvst
