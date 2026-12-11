#pragma once

#include "PluginProcessor.h"
#include "../UI/LookAndFeelVVST.h"
#include "../UI/OscilloscopeComponent.h"
#include "../UI/SpectrumComponent.h"
#include "../UI/DynamicUiCanvas.h"
#include "../UI/ChatSidebarComponent.h"
#include "../UI/SettingsModalComponent.h"
#include "../UI/InspectorModalComponent.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>

namespace vvst
{

class VVSTAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                       private juce::ChangeListener,
                                       private juce::Timer
{
public:
    explicit VVSTAudioProcessorEditor (VVSTAudioProcessor& processorRef);
    ~VVSTAudioProcessorEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

    // Enables FL Studio VST3 native right-click -> Create Automation Clip / Link to Controller
    int getControlParameterIndex (juce::Component& control) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster* source) override;
    void timerCallback() override;

    void syncFromProcessor();
    void applyTheme (const juce::String& themeId);
    void toggleChatPanel();
    void openSettingsModal();
    void openInspectorModal();
    void savePresetDialog();
    void loadPresetDialog();

    VVSTAudioProcessor& processor;
    LookAndFeelVVST lnf;
    GuiThemePreset currentTheme;

    // Top bar
    juce::Label brandLabel;
    juce::Label patchNameLabel;
    juce::Label patchSubLabel;
    juce::ComboBox starterPresetCombo;
    juce::ComboBox themePresetCombo;
    juce::TextButton saveJsonBtn { "Save" };
    juce::TextButton loadJsonBtn { "Load" };
    juce::TextButton undoBtn { "Undo" };
    juce::TextButton redoBtn { "Redo" };
    juce::TextButton abBtn { "A" };
    juce::TextButton copyAbBtn { "A>B" };
    juce::TextButton inspectorBtn { "{ }" };
    juce::TextButton settingsBtn { "Settings" };
    juce::TextButton toggleChatBtn { "Hide Chat" };

    // Global automatable strip (Bypass, In, Mix, Out, CPU)
    juce::ToggleButton bypassBtn { "BYPASS" };
    juce::Slider inGainSlider, dryWetSlider, outGainSlider;
    juce::Label inGainLabel, dryWetLabel, outGainLabel, cpuLabel;
    std::unique_ptr<juce::ButtonParameterAttachment> bypassAttach;
    std::unique_ptr<juce::SliderParameterAttachment> inGainAttach;
    std::unique_ptr<juce::SliderParameterAttachment> dryWetAttach;
    std::unique_ptr<juce::SliderParameterAttachment> outGainAttach;

    // Visualizers (5-Period Oscilloscope + FFT Spectrum & Meters)
    OscilloscopeComponent oscilloscope;
    SpectrumComponent spectrum;

    // Main generated plugin UI + Hideable right-side Chat Sidebar
    DynamicUiCanvas dynamicCanvas;
    ChatSidebarComponent chatSidebar;

    // Overlays
    std::unique_ptr<SettingsModalComponent> settingsModal;
    std::unique_ptr<InspectorModalComponent> inspectorModal;
    std::unique_ptr<juce::FileChooser> fileChooser;

    static constexpr int kChatWidth = 340;
    bool chatShown = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VVSTAudioProcessorEditor)
};

} // namespace vvst
