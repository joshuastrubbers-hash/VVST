#pragma once

#include "../Common/PluginSpec.h"
#include "../Common/GlobalConfig.h"
#include "../DSP/DspGraph.h"
#include "../DSP/SafetyLimiter.h"
#include "../DSP/AudioAnalysis.h"
#include "../AI/GeminiClient.h"
#include "ParameterPool.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <memory>
#include <vector>

namespace vvst
{

struct SpecSnapshot
{
    PluginSpec spec;
    std::array<float, kMaxAutomatableSlots> slotValues {};
};

class VVSTAudioProcessor final : public juce::AudioProcessor,
                                 public juce::ChangeBroadcaster
{
public:
    VVSTAudioProcessor();
    ~VVSTAudioProcessor() override;

    // JUCE AudioProcessor overrides
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.5; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return currentSpec.name; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // VVST API
    bool isSynthTarget() const noexcept;
    ParameterPool& getParameterPool() noexcept { return paramPool; }
    const ParameterPool& getParameterPool() const noexcept { return paramPool; }
    AudioAnalysisEngine& getAudioAnalysis() noexcept { return analysis; }
    SafetyLimiter& getSafetyLimiter() noexcept { return safetyLimiter; }
    GeminiClient& getGeminiClient() noexcept { return geminiClient; }

    const PluginSpec& getCurrentSpec() const noexcept { return currentSpec; }
    GlobalConfig getGlobalConfig() const { return globalConfig; }
    void setGlobalConfig (const GlobalConfig& cfg, bool saveToDisk = true);
    void setLocalManual (const juce::String& manual);
    void setThemeId (const juce::String& themeId);
    void appendChatMessage (const ChatMessage& msg);
    void clearChatHistory();

    // Compiles and hot-swaps a new PluginSpec with click-free crossfade
    bool applyPluginSpec (const PluginSpec& newSpec,
                          bool pushHistory = true,
                          bool preserveMatchingParams = false,
                          const std::array<float, kMaxAutomatableSlots>* explicitSlotVals = nullptr);

    // Preset JSON export / import (.vvst.json)
    bool exportPresetToFile (const juce::File& file) const;
    bool importPresetFromFile (const juce::File& file, juce::String& outError);

    // Undo / Redo history
    bool canUndo() const noexcept { return historyIndex > 0; }
    bool canRedo() const noexcept { return historyIndex >= 0 && historyIndex + 1 < static_cast<int> (history.size()); }
    void undo();
    void redo();
    int getHistorySize() const noexcept { return static_cast<int> (history.size()); }
    int getHistoryIndex() const noexcept { return historyIndex; }

    // A/B Comparison
    bool isSlotBActive() const noexcept { return slotBActive; }
    void toggleAB();
    void copyAToB();

    // UI preferences persisted per instance
    bool isChatVisible() const noexcept { return chatVisible; }
    void setChatVisible (bool v) noexcept { chatVisible = v; }

    float getCpuUsagePercent() const noexcept { return cpuPercent.load (std::memory_order_relaxed); }

    // Reclaim retired audio engines safely on message thread
    void reclaimRetiredEngines();

private:
    void swapInCompiledEngine (std::shared_ptr<CompiledDspEngine> nextEngine);
    SpecSnapshot captureCurrentSnapshot() const;

    ParameterPool paramPool;
    SafetyLimiter safetyLimiter;
    AudioAnalysisEngine analysis;
    GeminiClient geminiClient;

    GlobalConfig globalConfig;
    PluginSpec currentSpec;

    // Audio thread engine & crossfade state (lock-free / try-lock swap)
    double currentSampleRate = 44100.0;
    int currentBlockSize = 512;

    std::shared_ptr<CompiledDspEngine> activeEngine;
    std::shared_ptr<CompiledDspEngine> fadingOutEngine;
    std::shared_ptr<CompiledDspEngine> pendingEngine;
    juce::SpinLock swapLock;

    std::vector<std::shared_ptr<CompiledDspEngine>> retiredEngines;
    juce::SpinLock retiredLock;

    int crossfadeTotalSamples = 660;
    int crossfadeRemaining = 0;

    juce::AudioBuffer<float> dryBuffer;
    juce::AudioBuffer<float> fadeBuffer;

    // Version history & A/B compare
    std::vector<SpecSnapshot> history;
    int historyIndex = -1;
    bool slotBActive = false;
    SpecSnapshot slotASnapshot;
    SpecSnapshot slotBSnapshot;
    bool hasSlotB = false;

    bool chatVisible = true;
    std::atomic<float> cpuPercent { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VVSTAudioProcessor)
};

} // namespace vvst
