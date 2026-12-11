#pragma once

#include "../Common/PluginSpec.h"
#include "../Common/ThemePresets.h"
#include "../Plugin/PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace vvst
{

// Live JSON / DSP Graph Inspector & Direct Editor Modal
class InspectorModalComponent final : public juce::Component
{
public:
    InspectorModalComponent (VVSTAudioProcessor& procRef, std::function<void()> onCloseCb)
        : processor (procRef),
          onClose (std::move (onCloseCb)),
          theme (getThemePresetById ("studio_dark"))
    {
        titleLabel.setText ("PLUGIN JSON & DSP SIGNAL-FLOW INSPECTOR", juce::dontSendNotification);
        titleLabel.setFont (juce::Font (14.5f, juce::Font::bold));
        addAndMakeVisible (titleLabel);

        jsonEditor.setMultiLine (true, false);
        jsonEditor.setReturnKeyStartsNewLine (true);
        jsonEditor.setScrollbarsShown (true);
        jsonEditor.setFont (juce::Font (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::plain));
        addAndMakeVisible (jsonEditor);

        statusLabel.setFont (juce::Font (11.5f));
        addAndMakeVisible (statusLabel);

        copyBtn.setButtonText ("Copy JSON");
        copyBtn.onClick = [this]
        {
            juce::SystemClipboard::copyTextToClipboard (jsonEditor.getText());
            statusLabel.setText ("Copied JSON to clipboard.", juce::dontSendNotification);
        };
        addAndMakeVisible (copyBtn);

        applyBtn.setButtonText ("Validate & Apply");
        applyBtn.onClick = [this]
        {
            PluginSpec parsed;
            ValidationResult val;
            if (parsePluginSpecFromJson (jsonEditor.getText(), parsed, val))
            {
                parsed.chatHistory = processor.getCurrentSpec().chatHistory;
                processor.applyPluginSpec (parsed, true, true, nullptr);
                statusLabel.setText ("Applied successfully! (" + juce::String (static_cast<int> (parsed.parameters.size())) + " automatable slots)",
                                     juce::dontSendNotification);
            }
            else
            {
                statusLabel.setText (val.toSummary(), juce::dontSendNotification);
            }
        };
        addAndMakeVisible (applyBtn);

        closeBtn.setButtonText ("Close");
        closeBtn.onClick = [this] { if (onClose) onClose(); };
        addAndMakeVisible (closeBtn);

        reloadFromProcessor();
    }

    void setTheme (const GuiThemePreset& newTheme)
    {
        theme = newTheme;
        titleLabel.setColour (juce::Label::textColourId, theme.accent);
        statusLabel.setColour (juce::Label::textColourId, theme.accentSecondary);
        jsonEditor.setColour (juce::TextEditor::backgroundColourId, theme.scopeBg);
        jsonEditor.setColour (juce::TextEditor::textColourId, theme.textPrimary);
        jsonEditor.setColour (juce::TextEditor::outlineColourId, theme.panelBorder);
        applyBtn.setColour (juce::TextButton::buttonColourId, theme.accent);
        applyBtn.setColour (juce::TextButton::textColourOffId, theme.bgPrimary.contrasting (0.95f));
        repaint();
    }

    void reloadFromProcessor()
    {
        jsonEditor.setText (pluginSpecToJson (processor.getCurrentSpec(), false, true), false);
        statusLabel.setText ("Edit the plugin DSP graph, UI layout, or parameter slots directly and click Validate & Apply.",
                             juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.68f));
        const auto card = getCardBounds().toFloat();
        g.setColour (theme.bgSecondary);
        g.fillRoundedRectangle (card, theme.cornerRadius + 2.0f);
        g.setColour (theme.accent.withAlpha (0.75f));
        g.drawRoundedRectangle (card, theme.cornerRadius + 2.0f, 1.5f);
    }

    void resized() override
    {
        auto area = getCardBounds().reduced (16, 12);
        titleLabel.setBounds (area.removeFromTop (24));
        area.removeFromTop (6);

        auto bottom = area.removeFromBottom (32);
        closeBtn.setBounds (bottom.removeFromRight (80));
        bottom.removeFromRight (8);
        applyBtn.setBounds (bottom.removeFromRight (130));
        bottom.removeFromRight (8);
        copyBtn.setBounds (bottom.removeFromRight (96));
        statusLabel.setBounds (bottom);

        area.removeFromBottom (8);
        jsonEditor.setBounds (area);
    }

private:
    juce::Rectangle<int> getCardBounds() const
    {
        const int w = std::min (getWidth() - 40, 820);
        const int h = std::min (getHeight() - 36, 580);
        return getLocalBounds().withSizeKeepingCentre (w, h);
    }

    VVSTAudioProcessor& processor;
    std::function<void()> onClose;
    GuiThemePreset theme;

    juce::Label titleLabel, statusLabel;
    juce::TextEditor jsonEditor;
    juce::TextButton copyBtn, applyBtn, closeBtn;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InspectorModalComponent)
};

} // namespace vvst
