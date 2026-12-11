#include "ThemePresets.h"

namespace vvst
{

const std::vector<GuiThemePreset>& getAllThemePresets()
{
    static const std::vector<GuiThemePreset> presets = {
        // 1. Studio Dark (Modern Pro DAW / FabFilter / Serum-inspired)
        {
            "studio_dark",
            "Studio Slate",
            "Clean modern dark studio interface with crisp electric blue accents",
            KnobStyle::ModernArc,
            juce::Colour (0xff12151c),
            juce::Colour (0xff181c26),
            juce::Colour (0xff1e2330),
            juce::Colour (0xff2e364a),
            juce::Colour (0xff4da6ff),
            juce::Colour (0xff9b72ff),
            juce::Colour (0xffeef2f8),
            juce::Colour (0xff8a96ad),
            juce::Colour (0xff252b3b),
            juce::Colour (0xff0e1117),
            juce::Colour (0xff0b0e14),
            juce::Colour (0xff1d2433),
            juce::Colour (0xff4de8ff),
            juce::Colour (0xff38d989),
            juce::Colour (0xfff6b93b),
            juce::Colour (0xffff4d6a),
            9.0f, 0.35f, false, false, false
        },
        // 2. Vintage Analog Hardware
        {
            "vintage_analog",
            "Vintage Analog",
            "Warm brushed gunmetal hardware chassis with amber VU glow & Bakelite knobs",
            KnobStyle::VintageHardware,
            juce::Colour (0xff1c1917),
            juce::Colour (0xff241f1c),
            juce::Colour (0xff2c2622),
            juce::Colour (0xff4a3f35),
            juce::Colour (0xffe89838),
            juce::Colour (0xffd45d3a),
            juce::Colour (0xfff5eadc),
            juce::Colour (0xffa89885),
            juce::Colour (0xff1a1614),
            juce::Colour (0xff120f0d),
            juce::Colour (0xff171310),
            juce::Colour (0xff362c22),
            juce::Colour (0xffffb84d),
            juce::Colour (0xff8ec07c),
            juce::Colour (0xfffabd2f),
            juce::Colour (0xfffb4934),
            5.0f, 0.25f, false, false, true
        },
        // 3. Cyberpunk Neon
        {
            "cyberpunk_neon",
            "Cyberpunk Neon",
            "High-contrast obsidian chassis with glowing cyan & magenta synthwave accents",
            KnobStyle::CyberNeon,
            juce::Colour (0xff090712),
            juce::Colour (0xff110d20),
            juce::Colour (0xff16112b),
            juce::Colour (0xff3a1d66),
            juce::Colour (0xff00f5d4),
            juce::Colour (0xffff2a9d),
            juce::Colour (0xfff4f0ff),
            juce::Colour (0xff9c8bc7),
            juce::Colour (0xff1a1333),
            juce::Colour (0xff07050f),
            juce::Colour (0xff06040d),
            juce::Colour (0xff261547),
            juce::Colour (0xff00f5d4),
            juce::Colour (0xff00f5d4),
            juce::Colour (0xffffbe0b),
            juce::Colour (0xffff006e),
            4.0f, 0.70f, true, false, false
        },
        // 4. Minimal Braun / Dieter Rams
        {
            "minimal_braun",
            "Minimal Braun",
            "Matte warm off-white industrial design inspired by Dieter Rams & Teenage Engineering",
            KnobStyle::MinimalBraun,
            juce::Colour (0xffe8e6e1),
            juce::Colour (0xffdcd9d2),
            juce::Colour (0xfff3f2ee),
            juce::Colour (0xffc6c2b8),
            juce::Colour (0xffe85222),
            juce::Colour (0xff2b6cb0),
            juce::Colour (0xff1f1f1d),
            juce::Colour (0xff6b6963),
            juce::Colour (0xff2c2c2a),
            juce::Colour (0xffcfccc4),
            juce::Colour (0xff1f211e),
            juce::Colour (0xff363934),
            juce::Colour (0xffff6b35),
            juce::Colour (0xff2f9e44),
            juce::Colour (0xffe67700),
            juce::Colour (0xffe03131),
            6.0f, 0.10f, false, false, false
        },
        // 5. Retro CRT / Phosphor Terminal
        {
            "retro_crt",
            "Retro CRT",
            "Lab oscilloscope phosphor green terminal with subtle scanlines",
            KnobStyle::RetroCrt,
            juce::Colour (0xff060c07),
            juce::Colour (0xff0a140c),
            juce::Colour (0xff0d1b10),
            juce::Colour (0xff1f4726),
            juce::Colour (0xff39ff6a),
            juce::Colour (0xffa6ff4d),
            juce::Colour (0xffc8ffd4),
            juce::Colour (0xff5ca36b),
            juce::Colour (0xff0b1a0e),
            juce::Colour (0xff040a05),
            juce::Colour (0xff030904),
            juce::Colour (0xff15381c),
            juce::Colour (0xff39ff6a),
            juce::Colour (0xff39ff6a),
            juce::Colour (0xffd4ff39),
            juce::Colour (0xffff4d4d),
            2.0f, 0.60f, true, true, false
        },
        // 6. Aurora Glass
        {
            "glass_aurora",
            "Aurora Glass",
            "Deep midnight indigo with luminous teal-to-violet frosted panels",
            KnobStyle::GlassAurora,
            juce::Colour (0xff0d1321),
            juce::Colour (0xff131b2e),
            juce::Colour (0xff182238),
            juce::Colour (0xff2c3f66),
            juce::Colour (0xff56e0c8),
            juce::Colour (0xffc084fc),
            juce::Colour (0xfff0f6ff),
            juce::Colour (0xff8ca2c7),
            juce::Colour (0xff1d2a45),
            juce::Colour (0xff0b101c),
            juce::Colour (0xff090e1a),
            juce::Colour (0xff1e2d4a),
            juce::Colour (0xff7af0dd),
            juce::Colour (0xff4ade80),
            juce::Colour (0xfffbbf24),
            juce::Colour (0xfffb7185),
            12.0f, 0.45f, false, false, false
        }
    };
    return presets;
}

const GuiThemePreset& getThemePresetById (const juce::String& id)
{
    const auto& all = getAllThemePresets();
    for (const auto& t : all)
        if (t.id == id)
            return t;
    return all.front();
}

juce::StringArray getThemePresetIds()
{
    juce::StringArray ids;
    for (const auto& t : getAllThemePresets())
        ids.add (t.id);
    return ids;
}

juce::StringArray getThemePresetNames()
{
    juce::StringArray names;
    for (const auto& t : getAllThemePresets())
        names.add (t.name);
    return names;
}

} // namespace vvst
