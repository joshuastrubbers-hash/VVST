#pragma once

#include <juce_graphics/juce_graphics.h>
#include <vector>

namespace vvst
{

enum class KnobStyle
{
    ModernArc,      // Clean FabFilter-style glowing arc & dot
    VintageHardware,// Brushed metal skirt, pointer notch, warm ticks
    CyberNeon,      // High-contrast double neon ring & glow
    MinimalBraun,   // Dieter Rams flat matte disc with crisp indicator line
    RetroCrt,       // Monospace segmented phosphor arc
    GlassAurora     // Frosted translucent gradient halo
};

struct GuiThemePreset
{
    juce::String id;
    juce::String name;
    juce::String description;
    KnobStyle knobStyle = KnobStyle::ModernArc;

    juce::Colour bgPrimary;       // Main window background
    juce::Colour bgSecondary;     // Top bar / chat sidebar background
    juce::Colour panelBg;         // Section card fill
    juce::Colour panelBorder;     // Section card border
    juce::Colour accent;          // Primary accent (arcs, active toggles, highlights)
    juce::Colour accentSecondary; // Secondary accent (modulation, spectrum, secondary badges)
    juce::Colour textPrimary;
    juce::Colour textMuted;
    juce::Colour knobBody;
    juce::Colour knobTrack;
    juce::Colour scopeBg;
    juce::Colour scopeGrid;
    juce::Colour scopeTrace;
    juce::Colour meterOk;
    juce::Colour meterWarn;
    juce::Colour meterClip;

    float cornerRadius = 8.0f;
    float glowStrength = 0.35f;
    bool useMonospace = false;
    bool drawScanlines = false;
    bool drawBrushedMetal = false;
};

const std::vector<GuiThemePreset>& getAllThemePresets();
const GuiThemePreset& getThemePresetById (const juce::String& id);
juce::StringArray getThemePresetIds();
juce::StringArray getThemePresetNames();

} // namespace vvst
