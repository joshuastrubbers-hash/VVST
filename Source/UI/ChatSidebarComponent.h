#pragma once

#include "../Common/PluginSpec.h"
#include "../Common/ThemePresets.h"
#include "../Plugin/PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace vvst
{

class ChatSidebarComponent final : public juce::Component,
                                   private juce::TextEditor::Listener
{
public:
    ChatSidebarComponent (VVSTAudioProcessor& processorRef,
                          std::function<void()> onOpenSettingsCb);
    ~ChatSidebarComponent() override;

    void setTheme (const GuiThemePreset& newTheme);
    void refreshFromProcessor();

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void textEditorReturnKeyPressed (juce::TextEditor& editor) override;
    void submitPrompt (const juce::String& promptText);
    void rebuildTranscriptText();
    void updateBusyState (bool isBusy, const juce::String& statusMsg = {});

    VVSTAudioProcessor& processor;
    std::function<void()> onOpenSettings;
    GuiThemePreset theme;

    juce::Label headerLabel;
    juce::Label manualBadgeLabel;
    juce::TextButton settingsShortcutBtn { "Manuals & API" };
    juce::TextButton clearBtn { "Clear" };

    juce::TextEditor transcriptBox;
    juce::Label statusLabel;

    // Quick-prompt chips
    juce::TextButton chip1, chip2, chip3, chip4;

    juce::TextEditor inputBox;
    juce::TextButton sendBtn { "Generate" };
    juce::TextButton stopBtn { "Stop" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChatSidebarComponent)
};

} // namespace vvst
