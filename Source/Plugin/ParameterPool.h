#pragma once

#include "../Common/PluginSpec.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

namespace vvst
{

// Host-exposed VST3 parameter whose display name, unit, range, and value formatting
// dynamically adapt to whatever AI-generated control is bound to this slot.
// Every single slot is 100% automatable in FL Studio ("Last tweaked", "Browse parameters",
// automation clips, and MIDI controller linking).
class DynamicSlotParameter final : public juce::RangedAudioParameter
{
public:
    explicit DynamicSlotParameter (int slotIdx)
        : juce::RangedAudioParameter (
              juce::ParameterID { "vvst_slot_" + juce::String (slotIdx).paddedLeft ('0', 2), 1 },
              "Slot " + juce::String (slotIdx + 1)),
          slotIndex (slotIdx),
          range (0.0f, 1.0f, 0.0001f)
    {
        meta.slot = slotIdx;
        meta.id = "slot_" + juce::String (slotIdx);
        meta.name = "Slot " + juce::String (slotIdx + 1);
    }

    int getSlotIndex() const noexcept { return slotIndex; }

    void configure (const ParamDef& def, bool resetToDefault)
    {
        {
            const juce::SpinLock::ScopedLockType lock (metaLock);
            meta = def;
            active = true;
        }
        defaultNorm.store (def.realToNormalized (def.defaultValue), std::memory_order_relaxed);
        if (resetToDefault)
            setValueNotifyingHost (defaultNorm.load (std::memory_order_relaxed));
    }

    void clearSlot()
    {
        const juce::SpinLock::ScopedLockType lock (metaLock);
        active = false;
        meta = ParamDef {};
        meta.slot = slotIndex;
        meta.name = "Slot " + juce::String (slotIndex + 1) + " (Unused)";
    }

    bool isActive() const noexcept
    {
        const juce::SpinLock::ScopedLockType lock (metaLock);
        return active;
    }

    ParamDef getMetaCopy() const
    {
        const juce::SpinLock::ScopedLockType lock (metaLock);
        return meta;
    }

    const juce::NormalisableRange<float>& getNormalisableRange() const override { return range; }

    float getValue() const override
    {
        return value.load (std::memory_order_relaxed);
    }

    void setValue (float newValue) override
    {
        value.store (juce::jlimit (0.0f, 1.0f, newValue), std::memory_order_relaxed);
    }

    float getDefaultValue() const override
    {
        return defaultNorm.load (std::memory_order_relaxed);
    }

    juce::String getName (int maximumStringLength) const override
    {
        const juce::SpinLock::ScopedLockType lock (metaLock);
        return meta.name.substring (0, maximumStringLength);
    }

    juce::String getLabel() const override
    {
        const juce::SpinLock::ScopedLockType lock (metaLock);
        return active ? meta.unit : juce::String();
    }

    juce::String getText (float v, int maximumStringLength) const override
    {
        const juce::SpinLock::ScopedLockType lock (metaLock);
        if (! active)
            return juce::String (v * 100.0f, 1) + "%";
        return meta.formatValue (v).substring (0, maximumStringLength);
    }

    float getValueForText (const juce::String& text) const override
    {
        const juce::SpinLock::ScopedLockType lock (metaLock);
        if (! active)
            return juce::jlimit (0.0f, 1.0f, text.getFloatValue() * 0.01f);
        if (meta.type == "bool")
            return (text.trim().equalsIgnoreCase ("on") || text.getFloatValue() >= 0.5f) ? 1.0f : 0.0f;
        if (meta.type == "choice" && ! meta.choices.isEmpty())
        {
            for (int i = 0; i < meta.choices.size(); ++i)
                if (meta.choices[i].equalsIgnoreCase (text.trim()))
                    return static_cast<float> (i) / static_cast<float> (std::max (1, meta.choices.size() - 1));
        }
        return meta.realToNormalized (text.getFloatValue());
    }

    bool isAutomatable() const override { return true; }
    bool isDiscrete() const override
    {
        const juce::SpinLock::ScopedLockType lock (metaLock);
        return active && (meta.type == "bool" || meta.type == "choice");
    }

    int getNumSteps() const override
    {
        const juce::SpinLock::ScopedLockType lock (metaLock);
        if (active && meta.type == "bool") return 2;
        if (active && meta.type == "choice" && meta.choices.size() >= 2) return meta.choices.size();
        return AudioProcessorParameter::getNumSteps();
    }

private:
    int slotIndex = 0;
    juce::NormalisableRange<float> range;
    std::atomic<float> value { 0.5f };
    std::atomic<float> defaultNorm { 0.5f };

    mutable juce::SpinLock metaLock;
    bool active = false;
    ParamDef meta;
};

// Holds all 64 dynamic slots + 4 global automatable VST3 parameters
struct ParameterPool
{
    juce::AudioParameterBool* bypass = nullptr;
    juce::AudioParameterFloat* inputGainDb = nullptr;
    juce::AudioParameterFloat* outputGainDb = nullptr;
    juce::AudioParameterFloat* dryWet = nullptr;
    std::array<DynamicSlotParameter*, kMaxAutomatableSlots> slots {};

    void registerWithProcessor (juce::AudioProcessor& proc)
    {
        bypass = new juce::AudioParameterBool (
            juce::ParameterID { "vvst_bypass", 1 }, "Bypass", false);
        inputGainDb = new juce::AudioParameterFloat (
            juce::ParameterID { "vvst_in_gain", 1 }, "Input Gain",
            juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, "dB");
        outputGainDb = new juce::AudioParameterFloat (
            juce::ParameterID { "vvst_out_gain", 1 }, "Output Gain",
            juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, "dB");
        dryWet = new juce::AudioParameterFloat (
            juce::ParameterID { "vvst_dry_wet", 1 }, "Global Mix",
            juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, "%");

        proc.addParameter (bypass);
        proc.addParameter (inputGainDb);
        proc.addParameter (outputGainDb);
        proc.addParameter (dryWet);

        for (int i = 0; i < kMaxAutomatableSlots; ++i)
        {
            slots[static_cast<size_t> (i)] = new DynamicSlotParameter (i);
            proc.addParameter (slots[static_cast<size_t> (i)]);
        }
    }

    void applySpec (const PluginSpec& spec, bool preserveMatchingIds)
    {
        std::array<bool, kMaxAutomatableSlots> used {};
        for (const auto& p : spec.parameters)
        {
            if (p.slot >= 0 && p.slot < kMaxAutomatableSlots)
            {
                auto* sp = slots[static_cast<size_t> (p.slot)];
                const auto oldMeta = sp->getMetaCopy();
                const bool keepValue = preserveMatchingIds && sp->isActive() && oldMeta.id == p.id;
                sp->configure (p, ! keepValue);
                used[static_cast<size_t> (p.slot)] = true;
            }
        }
        for (int i = 0; i < kMaxAutomatableSlots; ++i)
        {
            if (! used[static_cast<size_t> (i)])
                slots[static_cast<size_t> (i)]->clearSlot();
        }
    }

    std::array<float, kMaxAutomatableSlots> snapshotNormalized() const noexcept
    {
        std::array<float, kMaxAutomatableSlots> snap {};
        for (int i = 0; i < kMaxAutomatableSlots; ++i)
            snap[static_cast<size_t> (i)] = slots[static_cast<size_t> (i)]->getValue();
        return snap;
    }
};

} // namespace vvst
