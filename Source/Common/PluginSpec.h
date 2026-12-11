#pragma once

#include <juce_core/juce_core.h>
#include <string>
#include <vector>
#include <map>

namespace vvst
{

static constexpr int kMaxAutomatableSlots = 64;

struct ParamDef
{
    int slot = 0; // 0 .. kMaxAutomatableSlots - 1 (maps 1:1 to VST3 host parameter)
    juce::String id;
    juce::String name;
    juce::String unit;
    juce::String type = "float"; // "float", "bool", "choice"
    float minValue = 0.0f;
    float maxValue = 1.0f;
    float defaultValue = 0.5f;
    float skew = 1.0f; // >0; <1 biases toward low values (good for Hz)
    juce::StringArray choices;

    float normalizedToReal (float norm) const noexcept
    {
        norm = juce::jlimit (0.0f, 1.0f, norm);
        const float s = (skew > 0.01f && skew < 10.0f) ? skew : 1.0f;
        const float shaped = (std::abs (s - 1.0f) < 1e-4f) ? norm : std::pow (norm, 1.0f / s);
        return minValue + (maxValue - minValue) * shaped;
    }

    float realToNormalized (float realVal) const noexcept
    {
        const float span = maxValue - minValue;
        if (std::abs (span) < 1e-9f)
            return 0.0f;
        float linear = juce::jlimit (0.0f, 1.0f, (realVal - minValue) / span);
        const float s = (skew > 0.01f && skew < 10.0f) ? skew : 1.0f;
        return (std::abs (s - 1.0f) < 1e-4f) ? linear : std::pow (linear, s);
    }

    juce::String formatValue (float norm) const
    {
        if (type == "bool")
            return norm >= 0.5f ? "ON" : "OFF";

        if (type == "choice" && ! choices.isEmpty())
        {
            const int idx = juce::jlimit (0, choices.size() - 1,
                juce::roundToInt (juce::jlimit (0.0f, 1.0f, norm) * static_cast<float> (choices.size() - 1)));
            return choices[idx];
        }

        const float val = normalizedToReal (norm);
        juce::String text;
        if (std::abs (val) >= 1000.0f)
            text = juce::String (val, 0);
        else if (std::abs (val) >= 100.0f)
            text = juce::String (val, 1);
        else
            text = juce::String (val, 2);

        if (unit.isNotEmpty())
            text << " " << unit;
        return text;
    }
};

struct NodeParamBinding
{
    bool isBoundToParam = false;
    juce::String paramId; // references ParamDef::id
    float constantValue = 0.0f;
    juce::String stringValue; // e.g., mode = "lp", "saw", "tape"
    float scale = 1.0f;
    float offset = 0.0f;
};

struct DspNodeSpec
{
    juce::String id;
    juce::String type; // osc, noise, adsr, lfo, env_follower, biquad, svf, comb, formant,
                       // saturator, bitcrush, waveshaper, delay, chorus, phaser, reverb,
                       // granular, compressor, gate, stereo, gain, ringmod
    juce::StringArray inputs; // empty => serial from previous node; or ["in"], ["nodeA", "nodeB"]
    std::map<juce::String, NodeParamBinding> params;
    float mix = 1.0f; // 0..1 dry/wet per node (can also be bound via params["mix"])
    bool bypassed = false;
};

struct ModRouteSpec
{
    juce::String source;      // e.g. "lfo1", "env1", "envf1", "velocity", "modwheel", "note"
    juce::String targetNode;  // DspNodeSpec::id
    juce::String targetParam; // param name on targetNode
    float amount = 0.0f;      // in target param's real units or normalized scale
    juce::String amountParamId; // optional automatable param controlling mod depth
    bool bipolar = true;
};

struct DspSpec
{
    int polyphony = 8;
    float glideMs = 0.0f;
    bool monoLegato = false;
    std::vector<DspNodeSpec> voiceNodes; // per-MIDI-voice signal chain (synth/hybrid)
    std::vector<DspNodeSpec> fxNodes;    // main stereo bus signal graph
    std::vector<ModRouteSpec> modulations;
};

struct UiWidgetSpec
{
    juce::String type = "knob"; // knob, hslider, vslider, toggle, selector, xypad, label
    juce::String paramId;       // binds to ParamDef::id
    juce::String paramIdY;      // second param for xypad
    juce::String label;
    juce::String size = "md";   // sm, md, lg
    int colSpan = 1;
};

struct UiSectionSpec
{
    juce::String title;
    int columns = 3;
    juce::String accentHex; // optional custom section accent color
    std::vector<UiWidgetSpec> widgets;
};

struct UiLayoutSpec
{
    bool showOscilloscope = true;
    bool showSpectrum = true;
    std::vector<UiSectionSpec> sections;
};

struct ChatMessage
{
    juce::String role; // "user", "assistant", "system"
    juce::String text;
    juce::String timestamp;
    juce::String patchName;
};

struct PluginSpec
{
    int schemaVersion = 1;
    juce::String name = "VVST Init";
    juce::String subtitle = "AI Vibe-Coded Audio Processor";
    juce::String description;
    juce::String mode = "effect"; // "effect", "synth", "hybrid"
    juce::String themeId = "studio_dark";
    juce::String localManual; // Per-instance AI behavior instructions

    std::vector<ParamDef> parameters;
    DspSpec dsp;
    UiLayoutSpec ui;
    std::vector<ChatMessage> chatHistory;

    const ParamDef* findParamById (const juce::String& id) const noexcept;
    const ParamDef* findParamBySlot (int slot) const noexcept;
    int findSlotForParamId (const juce::String& id) const noexcept;
};

struct ValidationResult
{
    bool ok = true;
    juce::StringArray errors;
    juce::StringArray warnings;

    juce::String toSummary() const;
};

// Serialization & Validation
juce::var pluginSpecToVar (const PluginSpec& spec, bool includeChatHistory = true);
juce::String pluginSpecToJson (const PluginSpec& spec, bool includeChatHistory = true, bool pretty = true);
bool parsePluginSpecFromVar (const juce::var& root, PluginSpec& outSpec, ValidationResult& outValidation);
bool parsePluginSpecFromJson (const juce::String& jsonText, PluginSpec& outSpec, ValidationResult& outValidation);
ValidationResult validatePluginSpec (PluginSpec& spec); // also normalizes missing slots / bounds

// Utility: extract first valid JSON object from markdown-fenced or raw LLM response
juce::String extractJsonObjectFromText (const juce::String& rawText);

} // namespace vvst
