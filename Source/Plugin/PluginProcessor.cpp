#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../Common/StarterPresets.h"
#include <cmath>

namespace vvst
{

static constexpr bool kBuildIsSynth = (VVST_IS_SYNTH != 0);

VVSTAudioProcessor::VVSTAudioProcessor()
    : AudioProcessor (BusesProperties()
#if ! VVST_IS_SYNTH
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
#endif
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    paramPool.registerWithProcessor (*this);

    globalConfig = GlobalConfigStore::load();
    chatVisible = globalConfig.showChatByDefault;

    // Load default starter preset (FX or Synth depending on build target)
    auto starter = getDefaultStarterSpec (kBuildIsSynth);
    ChatMessage welcome;
    welcome.role = "assistant";
    welcome.text = kBuildIsSynth
        ? "Welcome to VVST Synth! Describe any synth, bass, pad, or lead and I'll build its real-time DSP and automatable FL Studio UI."
        : "Welcome to VVST! Describe any audio effect you want to create or modify (e.g. 'warm tape saturator', 'dub delay with filter', 'glitch stutter') and I'll generate it live.";
    welcome.timestamp = juce::Time::getCurrentTime().formatted ("%H:%M");
    welcome.patchName = starter.name;
    starter.chatHistory.push_back (welcome);

    applyPluginSpec (starter, true, false, nullptr);
    slotASnapshot = captureCurrentSnapshot();
    slotBSnapshot = slotASnapshot;
}

VVSTAudioProcessor::~VVSTAudioProcessor()
{
    geminiClient.cancelPending();
    reclaimRetiredEngines();
}

bool VVSTAudioProcessor::isSynthTarget() const noexcept
{
    return kBuildIsSynth;
}

const juce::String VVSTAudioProcessor::getName() const
{
    return kBuildIsSynth ? "VVST Synth" : "VVST";
}

bool VVSTAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
        && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

#if ! VVST_IS_SYNTH
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
#endif
    return true;
}

void VVSTAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = (sampleRate > 8000.0) ? sampleRate : 44100.0;
    currentBlockSize = std::max (64, samplesPerBlock);
    crossfadeTotalSamples = std::max (64, static_cast<int> (currentSampleRate * 0.015)); // 15ms click-free swap

    safetyLimiter.prepare (currentSampleRate);
    analysis.prepare (currentSampleRate);
    dryBuffer.setSize (2, currentBlockSize, false, true, true);
    fadeBuffer.setSize (2, currentBlockSize, false, true, true);

    // Recompile engine for new sample rate
    auto compiled = std::make_shared<CompiledDspEngine>();
    compiled->compile (currentSpec, currentSampleRate, currentBlockSize);
    swapInCompiledEngine (std::move (compiled));
}

void VVSTAudioProcessor::releaseResources()
{
    reclaimRetiredEngines();
}

void VVSTAudioProcessor::swapInCompiledEngine (std::shared_ptr<CompiledDspEngine> nextEngine)
{
    const juce::SpinLock::ScopedLockType lock (swapLock);
    pendingEngine = std::move (nextEngine);
}

void VVSTAudioProcessor::reclaimRetiredEngines()
{
    std::vector<std::shared_ptr<CompiledDspEngine>> toFree;
    {
        const juce::SpinLock::ScopedLockType lock (retiredLock);
        toFree.swap (retiredEngines);
    }
    toFree.clear();
}

void VVSTAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    const auto startTicks = juce::Time::getHighResolutionTicks();

    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    if (numSamples <= 0 || numCh <= 0)
        return;

    // Clear extra output channels
    for (int ch = 2; ch < numCh; ++ch)
        buffer.clear (ch, 0, numSamples);

#if VVST_IS_SYNTH
    // Synth target starts from silence before rendering MIDI voices
    buffer.clear();
#endif

    // Check for pending hot-swapped engine without blocking audio thread
    if (swapLock.tryEnter())
    {
        if (pendingEngine != nullptr)
        {
            if (fadingOutEngine != nullptr && retiredLock.tryEnter())
            {
                retiredEngines.push_back (std::move (fadingOutEngine));
                retiredLock.exit();
            }
            fadingOutEngine = std::move (activeEngine);
            activeEngine = std::move (pendingEngine);
            crossfadeRemaining = (fadingOutEngine != nullptr) ? crossfadeTotalSamples : 0;
        }
        swapLock.exit();
    }

    float* left = buffer.getWritePointer (0);
    float* right = (numCh > 1) ? buffer.getWritePointer (1) : nullptr;

    // Input gain & input metering
    const float inGain = std::pow (10.0f, paramPool.inputGainDb->get() * 0.05f);
    if (std::abs (inGain - 1.0f) > 1e-4f)
    {
        buffer.applyGain (0, 0, numSamples, inGain);
        if (right)
            buffer.applyGain (1, 0, numSamples, inGain);
    }
    safetyLimiter.updateInputMeters (left, right, numSamples);

    if (paramPool.bypass->get() || activeEngine == nullptr)
    {
        analysis.pushBlock (left, right, numSamples, 0.0f);
        return;
    }

    // Read host BPM for tempo-synced delays/LFOs
    double bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto hostBpm = pos->getBpm())
                if (*hostBpm > 20.0 && *hostBpm < 400.0)
                    bpm = *hostBpm;

    // Save dry signal for Global Dry/Wet Mix
    const float wetMix = juce::jlimit (0.0f, 1.0f, paramPool.dryWet->get() * 0.01f);
    const bool needDryMix = (! kBuildIsSynth) && (wetMix < 0.999f) && (dryBuffer.getNumSamples() >= numSamples);
    if (needDryMix)
    {
        dryBuffer.copyFrom (0, 0, left, numSamples);
        dryBuffer.copyFrom (1, 0, right ? right : left, numSamples);
    }

    const auto slotNorm = paramPool.snapshotNormalized();

    // If crossfading from old AI DSP to new AI DSP, render old into fadeBuffer too
    const bool isCrossfading = (crossfadeRemaining > 0 && fadingOutEngine != nullptr && fadeBuffer.getNumSamples() >= numSamples);
    if (isCrossfading)
    {
        fadeBuffer.copyFrom (0, 0, left, numSamples);
        fadeBuffer.copyFrom (1, 0, right ? right : left, numSamples);
        fadingOutEngine->process (fadeBuffer.getWritePointer (0), fadeBuffer.getWritePointer (1),
                                  numSamples, slotNorm, midiMessages, bpm);
    }

    // Process active compiled DSP engine
    activeEngine->process (left, right, numSamples, slotNorm, midiMessages, bpm);

    if (isCrossfading)
    {
        const float* oldL = fadeBuffer.getReadPointer (0);
        const float* oldR = fadeBuffer.getReadPointer (1);
        for (int i = 0; i < numSamples; ++i)
        {
            if (crossfadeRemaining > 0)
            {
                const float t = 1.0f - (static_cast<float> (crossfadeRemaining) / static_cast<float> (crossfadeTotalSamples));
                const float gainNew = std::sin (t * 1.5707963f);
                const float gainOld = std::cos (t * 1.5707963f);
                left[i] = left[i] * gainNew + oldL[i] * gainOld;
                if (right)
                    right[i] = right[i] * gainNew + oldR[i] * gainOld;
                --crossfadeRemaining;
            }
        }
        if (crossfadeRemaining <= 0 && retiredLock.tryEnter())
        {
            retiredEngines.push_back (std::move (fadingOutEngine));
            retiredLock.exit();
        }
    }

    // Apply Global Dry/Wet Mix
    if (needDryMix)
    {
        const float* dL = dryBuffer.getReadPointer (0);
        const float* dR = dryBuffer.getReadPointer (1);
        const float dryGain = 1.0f - wetMix;
        for (int i = 0; i < numSamples; ++i)
        {
            left[i] = dL[i] * dryGain + left[i] * wetMix;
            if (right)
                right[i] = dR[i] * dryGain + right[i] * wetMix;
        }
    }

    // Output gain
    const float outGain = std::pow (10.0f, paramPool.outputGainDb->get() * 0.05f);
    if (std::abs (outGain - 1.0f) > 1e-4f)
    {
        buffer.applyGain (0, 0, numSamples, outGain);
        if (right)
            buffer.applyGain (1, 0, numSamples, outGain);
    }

    // Ear-protection safety limiter + DC blocker + NaN guard + Output metering
    safetyLimiter.processStereo (left, right, numSamples);

    // Feed lock-free ring buffer for 5-period pitch-locked oscilloscope + FFT spectrum
    analysis.pushBlock (left, right, numSamples, activeEngine->getLastMidiFreqHintHz());

    // Smoothed CPU usage percentage
    const double elapsedSec = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - startTicks);
    const double budgetSec = static_cast<double> (numSamples) / currentSampleRate;
    const float instantCpu = static_cast<float> ((elapsedSec / std::max (1e-6, budgetSec)) * 100.0);
    const float prevCpu = cpuPercent.load (std::memory_order_relaxed);
    cpuPercent.store (0.88f * prevCpu + 0.12f * juce::jlimit (0.0f, 100.0f, instantCpu), std::memory_order_relaxed);
}

SpecSnapshot VVSTAudioProcessor::captureCurrentSnapshot() const
{
    SpecSnapshot snap;
    snap.spec = currentSpec;
    snap.slotValues = paramPool.snapshotNormalized();
    return snap;
}

bool VVSTAudioProcessor::applyPluginSpec (const PluginSpec& newSpec,
                                          bool pushHistory,
                                          bool preserveMatchingParams,
                                          const std::array<float, kMaxAutomatableSlots>* explicitSlotVals)
{
    PluginSpec validated = newSpec;
    auto val = validatePluginSpec (validated);
    if (! val.ok)
        return false;

    currentSpec = std::move (validated);
    paramPool.applySpec (currentSpec, preserveMatchingParams);

    if (explicitSlotVals != nullptr)
    {
        for (int i = 0; i < kMaxAutomatableSlots; ++i)
            paramPool.slots[static_cast<size_t> (i)]->setValueNotifyingHost ((*explicitSlotVals)[static_cast<size_t> (i)]);
    }

    // Notify FL Studio / VST3 host that parameter names/units changed!
    updateHostDisplay (ChangeDetails().withParameterInfoChanged (true).withProgramChanged (true));

    // Compile and lock-free swap the new real-time DSP engine
    auto nextEngine = std::make_shared<CompiledDspEngine>();
    nextEngine->compile (currentSpec, currentSampleRate, currentBlockSize);
    swapInCompiledEngine (std::move (nextEngine));
    reclaimRetiredEngines();

    if (pushHistory)
    {
        if (historyIndex >= 0 && historyIndex + 1 < static_cast<int> (history.size()))
            history.erase (history.begin() + historyIndex + 1, history.end());
        history.push_back (captureCurrentSnapshot());
        constexpr size_t kMaxHistory = 40;
        if (history.size() > kMaxHistory)
            history.erase (history.begin());
        historyIndex = static_cast<int> (history.size()) - 1;
    }

    sendChangeMessage();
    return true;
}

void VVSTAudioProcessor::setGlobalConfig (const GlobalConfig& cfg, bool saveToDisk)
{
    globalConfig = cfg;
    if (saveToDisk)
        GlobalConfigStore::save (globalConfig);
    sendChangeMessage();
}

void VVSTAudioProcessor::setLocalManual (const juce::String& manual)
{
    currentSpec.localManual = manual;
    sendChangeMessage();
}

void VVSTAudioProcessor::setThemeId (const juce::String& themeId)
{
    if (currentSpec.themeId != themeId)
    {
        currentSpec.themeId = themeId;
        sendChangeMessage();
    }
}

void VVSTAudioProcessor::appendChatMessage (const ChatMessage& msg)
{
    currentSpec.chatHistory.push_back (msg);
    constexpr size_t kMaxMessages = 80;
    if (currentSpec.chatHistory.size() > kMaxMessages)
        currentSpec.chatHistory.erase (currentSpec.chatHistory.begin());
    sendChangeMessage();
}

void VVSTAudioProcessor::clearChatHistory()
{
    currentSpec.chatHistory.clear();
    sendChangeMessage();
}

void VVSTAudioProcessor::undo()
{
    if (! canUndo()) return;
    --historyIndex;
    const auto& snap = history[static_cast<size_t> (historyIndex)];
    applyPluginSpec (snap.spec, false, false, &snap.slotValues);
}

void VVSTAudioProcessor::redo()
{
    if (! canRedo()) return;
    ++historyIndex;
    const auto& snap = history[static_cast<size_t> (historyIndex)];
    applyPluginSpec (snap.spec, false, false, &snap.slotValues);
}

void VVSTAudioProcessor::toggleAB()
{
    if (! slotBActive)
    {
        slotASnapshot = captureCurrentSnapshot();
        if (! hasSlotB)
        {
            slotBSnapshot = slotASnapshot;
            hasSlotB = true;
        }
        slotBActive = true;
        applyPluginSpec (slotBSnapshot.spec, false, false, &slotBSnapshot.slotValues);
    }
    else
    {
        slotBSnapshot = captureCurrentSnapshot();
        hasSlotB = true;
        slotBActive = false;
        applyPluginSpec (slotASnapshot.spec, false, false, &slotASnapshot.slotValues);
    }
}

void VVSTAudioProcessor::copyAToB()
{
    if (! slotBActive)
    {
        slotBSnapshot = captureCurrentSnapshot();
        hasSlotB = true;
    }
    else
    {
        slotASnapshot = captureCurrentSnapshot();
    }
}

bool VVSTAudioProcessor::exportPresetToFile (const juce::File& file) const
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("vvstPresetVersion", 1);
    root->setProperty ("spec", pluginSpecToVar (currentSpec, true));

    juce::Array<juce::var> slotArr;
    const auto snap = paramPool.snapshotNormalized();
    for (float v : snap)
        slotArr.add (v);
    root->setProperty ("slotValues", slotArr);
    root->setProperty ("inputGainDb", paramPool.inputGainDb->get());
    root->setProperty ("outputGainDb", paramPool.outputGainDb->get());
    root->setProperty ("dryWet", paramPool.dryWet->get());

    const auto json = juce::JSON::toString (juce::var (root), false);
    return file.replaceWithText (json);
}

bool VVSTAudioProcessor::importPresetFromFile (const juce::File& file, juce::String& outError)
{
    if (! file.existsAsFile())
    {
        outError = "File does not exist.";
        return false;
    }

    juce::var root;
    auto err = juce::JSON::parse (file.loadFileAsString(), root);
    if (err.failed())
    {
        outError = "Invalid JSON: " + err.getErrorMessage();
        return false;
    }

    auto* obj = root.getDynamicObject();
    if (! obj)
    {
        outError = "Preset JSON root is not an object.";
        return false;
    }

    juce::var specVar = obj->hasProperty ("spec") ? obj->getProperty ("spec") : root;
    PluginSpec loaded;
    ValidationResult val;
    if (! parsePluginSpecFromVar (specVar, loaded, val))
    {
        outError = val.toSummary();
        return false;
    }

    std::array<float, kMaxAutomatableSlots> slotVals {};
    bool hasSlots = false;
    if (auto* arr = obj->getProperty ("slotValues").getArray())
    {
        hasSlots = true;
        for (int i = 0; i < std::min (kMaxAutomatableSlots, arr->size()); ++i)
            slotVals[static_cast<size_t> (i)] = static_cast<float> ((*arr)[i]);
    }

    if (obj->hasProperty ("inputGainDb"))
        *paramPool.inputGainDb = static_cast<float> (obj->getProperty ("inputGainDb"));
    if (obj->hasProperty ("outputGainDb"))
        *paramPool.outputGainDb = static_cast<float> (obj->getProperty ("outputGainDb"));
    if (obj->hasProperty ("dryWet"))
        *paramPool.dryWet = static_cast<float> (obj->getProperty ("dryWet"));

    applyPluginSpec (loaded, true, false, hasSlots ? &slotVals : nullptr);
    return true;
}

void VVSTAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("vvstStateVersion", 1);
    root->setProperty ("spec", pluginSpecToVar (currentSpec, true));
    root->setProperty ("chatVisible", chatVisible);
    root->setProperty ("bypass", paramPool.bypass->get());
    root->setProperty ("inputGainDb", paramPool.inputGainDb->get());
    root->setProperty ("outputGainDb", paramPool.outputGainDb->get());
    root->setProperty ("dryWet", paramPool.dryWet->get());

    juce::Array<juce::var> slotArr;
    const auto snap = paramPool.snapshotNormalized();
    for (float v : snap)
        slotArr.add (v);
    root->setProperty ("slotValues", slotArr);

    const auto json = juce::JSON::toString (juce::var (root), true);
    const auto utf8 = json.toStdString();
    destData.replaceAll (utf8.data(), utf8.size());
}

void VVSTAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    const auto text = juce::String::fromUTF8 (static_cast<const char*> (data), sizeInBytes);
    juce::var root;
    if (juce::JSON::parse (text, root).failed())
        return;

    auto* obj = root.getDynamicObject();
    if (! obj)
        return;

    if (obj->hasProperty ("chatVisible"))
        chatVisible = static_cast<bool> (obj->getProperty ("chatVisible"));
    if (obj->hasProperty ("bypass"))
        *paramPool.bypass = static_cast<bool> (obj->getProperty ("bypass"));
    if (obj->hasProperty ("inputGainDb"))
        *paramPool.inputGainDb = static_cast<float> (obj->getProperty ("inputGainDb"));
    if (obj->hasProperty ("outputGainDb"))
        *paramPool.outputGainDb = static_cast<float> (obj->getProperty ("outputGainDb"));
    if (obj->hasProperty ("dryWet"))
        *paramPool.dryWet = static_cast<float> (obj->getProperty ("dryWet"));

    PluginSpec loaded;
    ValidationResult val;
    if (obj->hasProperty ("spec") && parsePluginSpecFromVar (obj->getProperty ("spec"), loaded, val))
    {
        std::array<float, kMaxAutomatableSlots> slotVals {};
        bool hasSlots = false;
        if (auto* arr = obj->getProperty ("slotValues").getArray())
        {
            hasSlots = true;
            for (int i = 0; i < std::min (kMaxAutomatableSlots, arr->size()); ++i)
                slotVals[static_cast<size_t> (i)] = static_cast<float> ((*arr)[i]);
        }
        applyPluginSpec (loaded, true, false, hasSlots ? &slotVals : nullptr);
    }
}

juce::AudioProcessorEditor* VVSTAudioProcessor::createEditor()
{
    return new VVSTAudioProcessorEditor (*this);
}

} // namespace vvst

// JUCE plugin entry point
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new vvst::VVSTAudioProcessor();
}
