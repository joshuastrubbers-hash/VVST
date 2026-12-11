#include "ChatSidebarComponent.h"

namespace vvst
{

ChatSidebarComponent::ChatSidebarComponent (VVSTAudioProcessor& processorRef,
                                            std::function<void()> onOpenSettingsCb)
    : processor (processorRef),
      onOpenSettings (std::move (onOpenSettingsCb)),
      theme (getThemePresetById ("studio_dark"))
{
    headerLabel.setText ("GEMINI VIBE CODER", juce::dontSendNotification);
    headerLabel.setFont (juce::Font (13.0f, juce::Font::bold));
    addAndMakeVisible (headerLabel);

    manualBadgeLabel.setFont (juce::Font (10.5f));
    addAndMakeVisible (manualBadgeLabel);

    settingsShortcutBtn.onClick = [this] { if (onOpenSettings) onOpenSettings(); };
    addAndMakeVisible (settingsShortcutBtn);

    clearBtn.onClick = [this] { processor.clearChatHistory(); };
    addAndMakeVisible (clearBtn);

    transcriptBox.setMultiLine (true, true);
    transcriptBox.setReadOnly (true);
    transcriptBox.setScrollbarsShown (true);
    transcriptBox.setCaretVisible (false);
    transcriptBox.setFont (juce::Font (12.5f));
    addAndMakeVisible (transcriptBox);

    statusLabel.setFont (juce::Font (11.0f, juce::Font::italic));
    statusLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (statusLabel);

    const bool synth = processor.isSynthTarget();
    chip1.setButtonText (synth ? "Acid 303" : "Lo-Fi Tape");
    chip2.setButtonText (synth ? "Lush Pad" : "Dub Delay");
    chip3.setButtonText (synth ? "FM Bass" : "Glitch Chop");
    chip4.setButtonText (synth ? "Pluck Bell" : "Shimmer");

    chip1.onClick = [this, synth]
    {
        submitPrompt (synth
            ? "Create a squelchy monophonic 303 acid bass synth with saw/square switch, resonant filter envelope, slide glide, and distortion."
            : "Make a warm lo-fi cassette tape saturator with drive, tone lowpass, wow/flutter pitch wobble, and vinyl crackle.");
    };
    chip2.onClick = [this, synth]
    {
        submitPrompt (synth
            ? "Create a huge 8-voice lush ambient supersaw pad synth with slow attack, chorus ensemble, and shimmer reverb."
            : "Build a dub techno ping-pong stereo delay with resonant bandpass filter in the feedback, tape warmth, and stereo widener.");
    };
    chip3.onClick = [this, synth]
    {
        submitPrompt (synth
            ? "Design a punchy 2-operator FM bass synthesizer with metallic grit knob, sub punch, and snappy filter decay."
            : "Make a creative glitch stutter and bitcrusher effect with freeze/reverse grain switch, sample rate decimation, and resonant filter XY pad.");
    };
    chip4.onClick = [this, synth]
    {
        submitPrompt (synth
            ? "Make a glassy FM bell pluck synth with stereo chorus and ethereal shimmer reverb."
            : "Build a massive ethereal shimmer reverb with octave shimmer amount, freeze toggle, damping, and chorus pre-stage.");
    };

    for (auto* c : { &chip1, &chip2, &chip3, &chip4 })
        addAndMakeVisible (*c);

    inputBox.setMultiLine (true, true);
    inputBox.setReturnKeyStartsNewLine (false); // Enter sends; Shift+Enter newline
    inputBox.setTextToShowWhenEmpty ("Describe the plugin or tweak you want (Enter to generate)...", juce::Colours::grey);
    inputBox.setFont (juce::Font (12.5f));
    inputBox.addListener (this);
    addAndMakeVisible (inputBox);

    sendBtn.onClick = [this] { submitPrompt (inputBox.getText()); };
    addAndMakeVisible (sendBtn);

    stopBtn.onClick = [this]
    {
        processor.getGeminiClient().cancelPending();
        updateBusyState (false, "Generation cancelled.");
    };
    stopBtn.setVisible (false);
    addAndMakeVisible (stopBtn);

    refreshFromProcessor();
}

ChatSidebarComponent::~ChatSidebarComponent()
{
    inputBox.removeListener (this);
}

void ChatSidebarComponent::setTheme (const GuiThemePreset& newTheme)
{
    theme = newTheme;
    headerLabel.setColour (juce::Label::textColourId, theme.accent);
    manualBadgeLabel.setColour (juce::Label::textColourId, theme.textMuted);
    statusLabel.setColour (juce::Label::textColourId, theme.accentSecondary);
    transcriptBox.setColour (juce::TextEditor::backgroundColourId, theme.scopeBg);
    transcriptBox.setColour (juce::TextEditor::textColourId, theme.textPrimary);
    transcriptBox.setColour (juce::TextEditor::outlineColourId, theme.panelBorder);
    inputBox.setColour (juce::TextEditor::backgroundColourId, theme.scopeBg);
    inputBox.setColour (juce::TextEditor::textColourId, theme.textPrimary);
    inputBox.setColour (juce::TextEditor::outlineColourId, theme.panelBorder);
    inputBox.setColour (juce::TextEditor::focusedOutlineColourId, theme.accent);
    sendBtn.setColour (juce::TextButton::buttonColourId, theme.accent);
    sendBtn.setColour (juce::TextButton::textColourOffId, theme.bgPrimary.contrasting (0.95f));
    stopBtn.setColour (juce::TextButton::buttonColourId, theme.meterClip);
    stopBtn.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    rebuildTranscriptText();
    repaint();
}

void ChatSidebarComponent::refreshFromProcessor()
{
    const auto cfg = processor.getGlobalConfig();
    const auto& spec = processor.getCurrentSpec();
    const bool hasKey = cfg.getEffectiveApiKey().isNotEmpty();
    const bool hasLocal = spec.localManual.trim().isNotEmpty();

    juce::String badge;
    badge << cfg.geminiModel
          << (hasKey ? "  |  API Ready" : "  |  Set API Key")
          << (hasLocal ? "  |  Local Manual ON" : "");
    manualBadgeLabel.setText (badge, juce::dontSendNotification);
    rebuildTranscriptText();
}

void ChatSidebarComponent::rebuildTranscriptText()
{
    transcriptBox.clear();
    const auto& hist = processor.getCurrentSpec().chatHistory;

    for (const auto& m : hist)
    {
        juce::String prefix;
        juce::Colour col = theme.textPrimary;
        if (m.role == "user")
        {
            prefix = "YOU";
            col = theme.accent;
        }
        else if (m.role == "assistant")
        {
            prefix = "GEMINI";
            col = theme.accentSecondary;
        }
        else
        {
            prefix = "SYSTEM";
            col = theme.meterWarn;
        }

        if (m.timestamp.isNotEmpty())
            prefix << " [" << m.timestamp << "]";
        if (m.patchName.isNotEmpty())
            prefix << "  ->  " << m.patchName;
        prefix << "\n";

        transcriptBox.setColour (juce::TextEditor::textColourId, col);
        transcriptBox.setFont (juce::Font (11.5f, juce::Font::bold));
        transcriptBox.insertTextAtCaret (prefix);

        transcriptBox.setColour (juce::TextEditor::textColourId, theme.textPrimary);
        transcriptBox.setFont (juce::Font (12.5f));
        transcriptBox.insertTextAtCaret (m.text.trim() + "\n\n");
    }

    transcriptBox.setCaretPosition (transcriptBox.getTotalNumChars());
}

void ChatSidebarComponent::textEditorReturnKeyPressed (juce::TextEditor& editor)
{
    if (&editor == &inputBox && ! juce::ModifierKeys::currentModifiers.isShiftDown())
        submitPrompt (inputBox.getText());
}

void ChatSidebarComponent::updateBusyState (bool isBusy, const juce::String& statusMsg)
{
    sendBtn.setVisible (! isBusy);
    stopBtn.setVisible (isBusy);
    inputBox.setEnabled (! isBusy);
    for (auto* c : { &chip1, &chip2, &chip3, &chip4 })
        c->setEnabled (! isBusy);
    statusLabel.setText (statusMsg, juce::dontSendNotification);
    resized();
}

void ChatSidebarComponent::submitPrompt (const juce::String& promptText)
{
    const auto prompt = promptText.trim();
    if (prompt.isEmpty() || processor.getGeminiClient().isBusy())
        return;

    inputBox.clear();

    ChatMessage userMsg;
    userMsg.role = "user";
    userMsg.text = prompt;
    userMsg.timestamp = juce::Time::getCurrentTime().formatted ("%H:%M");
    processor.appendChatMessage (userMsg);

    GeminiRequest req;
    req.userPrompt = prompt;
    req.currentSpec = processor.getCurrentSpec();
    req.globalConfig = processor.getGlobalConfig();
    req.isSynthTarget = processor.isSynthTarget();

    updateBusyState (true, "Contacting Gemini API...");

    juce::Component::SafePointer<ChatSidebarComponent> safeThis (this);
    processor.getGeminiClient().sendPromptAsync (
        req,
        [safeThis] (const juce::String& st)
        {
            if (safeThis)
                safeThis->statusLabel.setText (st, juce::dontSendNotification);
        },
        [safeThis] (const GeminiResponse& resp)
        {
            if (! safeThis) return;

            if (resp.success && resp.hasUpdatedSpec)
            {
                auto nextSpec = resp.updatedSpec;
                ChatMessage aiMsg;
                aiMsg.role = "assistant";
                aiMsg.text = resp.assistantMessage;
                aiMsg.timestamp = juce::Time::getCurrentTime().formatted ("%H:%M");
                aiMsg.patchName = nextSpec.name;
                nextSpec.chatHistory.push_back (aiMsg);

                // Apply with slot preservation so existing FL Studio automation stays intact!
                safeThis->processor.applyPluginSpec (nextSpec, true, true, nullptr);
                safeThis->updateBusyState (false, "Applied \"" + nextSpec.name + "\" (" + juce::String (static_cast<int> (nextSpec.parameters.size())) + " automatable params).");
            }
            else
            {
                ChatMessage errMsg;
                errMsg.role = "system";
                errMsg.text = resp.errorMessage;
                errMsg.timestamp = juce::Time::getCurrentTime().formatted ("%H:%M");
                safeThis->processor.appendChatMessage (errMsg);
                safeThis->updateBusyState (false, "Generation failed.");
            }
        });
}

void ChatSidebarComponent::paint (juce::Graphics& g)
{
    g.fillAll (theme.bgSecondary);
    g.setColour (theme.panelBorder);
    g.drawVerticalLine (0, 0.0f, static_cast<float> (getHeight()));
}

void ChatSidebarComponent::resized()
{
    auto area = getLocalBounds().reduced (10, 8);

    auto topRow = area.removeFromTop (26);
    clearBtn.setBounds (topRow.removeFromRight (50));
    topRow.removeFromRight (4);
    settingsShortcutBtn.setBounds (topRow.removeFromRight (102));
    headerLabel.setBounds (topRow);

    manualBadgeLabel.setBounds (area.removeFromTop (18));
    area.removeFromTop (4);

    // Bottom input area
    auto bottomInput = area.removeFromBottom (76);
    auto sendCol = bottomInput.removeFromRight (84);
    bottomInput.removeFromRight (6);
    inputBox.setBounds (bottomInput);
    sendBtn.setBounds (sendCol);
    stopBtn.setBounds (sendCol);

    area.removeFromBottom (6);

    // Quick vibe chips row
    auto chipRow = area.removeFromBottom (24);
    const int cw = (chipRow.getWidth() - 12) / 4;
    chip1.setBounds (chipRow.removeFromLeft (cw));
    chipRow.removeFromLeft (4);
    chip2.setBounds (chipRow.removeFromLeft (cw));
    chipRow.removeFromLeft (4);
    chip3.setBounds (chipRow.removeFromLeft (cw));
    chipRow.removeFromLeft (4);
    chip4.setBounds (chipRow);

    area.removeFromBottom (4);
    statusLabel.setBounds (area.removeFromBottom (18));
    area.removeFromBottom (4);

    transcriptBox.setBounds (area);
}

} // namespace vvst
