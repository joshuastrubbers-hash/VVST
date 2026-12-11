#pragma once

#include "../Common/GlobalConfig.h"
#include "../Common/ThemePresets.h"
#include "../Plugin/PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace vvst
{

// Settings Modal Overlay:
//  - Gemini API Key + Model selection
//  - Default GUI Theme preset
//  - TWO AI Behavior Manual text fields:
//      1) Default Global Manual (persisted globally to %APPDATA%/VVST/config.json)
//      2) Local Plugin Manual (persisted ONLY for this plugin instance / .vvst.json)
class SettingsModalComponent final : public juce::Component
{
public:
    SettingsModalComponent (VVSTAudioProcessor& procRef, std::function<void()> onCloseCb)
        : processor (procRef),
          onClose (std::move (onCloseCb)),
          theme (getThemePresetById ("studio_dark"))
    {
        titleLabel.setText ("VVST SETTINGS & AI BEHAVIOR MANUALS", juce::dontSendNotification);
        titleLabel.setFont (juce::Font (15.0f, juce::Font::bold));
        addAndMakeVisible (titleLabel);

        pathInfoLabel.setText ("Global JSON: " + GlobalConfigStore::getConfigFile().getFullPathName(),
                               juce::dontSendNotification);
        pathInfoLabel.setFont (juce::Font (10.5f));
        addAndMakeVisible (pathInfoLabel);

        // API Key
        apiKeyLabel.setText ("Gemini API Key (or set GEMINI_API_KEY env var):", juce::dontSendNotification);
        apiKeyLabel.setFont (juce::Font (12.0f, juce::Font::bold));
        addAndMakeVisible (apiKeyLabel);

        apiKeyEdit.setPasswordCharacter (0x2022);
        apiKeyEdit.setTextToShowWhenEmpty ("AIza...", juce::Colours::grey);
        addAndMakeVisible (apiKeyEdit);

        revealKeyBtn.setButtonText ("Show");
        revealKeyBtn.setClickingTogglesState (true);
        revealKeyBtn.onClick = [this]
        {
            apiKeyEdit.setPasswordCharacter (revealKeyBtn.getToggleState() ? 0 : 0x2022);
            revealKeyBtn.setButtonText (revealKeyBtn.getToggleState() ? "Hide" : "Show");
        };
        addAndMakeVisible (revealKeyBtn);

        // Model selector (editable so user can also type any future Gemini model ID)
        modelLabel.setText ("Gemini Model:", juce::dontSendNotification);
        modelLabel.setFont (juce::Font (12.0f, juce::Font::bold));
        addAndMakeVisible (modelLabel);

        modelCombo.setEditableText (true);
        modelCombo.addItem ("gemini-2.5-flash", 1);
        modelCombo.addItem ("gemini-2.5-pro", 2);
        modelCombo.addItem ("gemini-2.0-flash", 3);
        modelCombo.addItem ("gemini-3-flash-preview", 4);
        addAndMakeVisible (modelCombo);

        // Default GUI Theme Preset
        defaultThemeLabel.setText ("Default GUI Style Preset:", juce::dontSendNotification);
        defaultThemeLabel.setFont (juce::Font (12.0f, juce::Font::bold));
        addAndMakeVisible (defaultThemeLabel);

        const auto& allThemes = getAllThemePresets();
        for (size_t i = 0; i < allThemes.size(); ++i)
            defaultThemeCombo.addItem (allThemes[i].name, static_cast<int> (i) + 1);
        addAndMakeVisible (defaultThemeCombo);

        // Field 1: Default Global Manual (saved globally in JSON)
        globalManualLabel.setText ("1. DEFAULT AI MANUAL (Saved Globally across all plugins -> config.json):",
                                   juce::dontSendNotification);
        globalManualLabel.setFont (juce::Font (12.0f, juce::Font::bold));
        addAndMakeVisible (globalManualLabel);

        globalManualEdit.setMultiLine (true, true);
        globalManualEdit.setReturnKeyStartsNewLine (true);
        globalManualEdit.setScrollbarsShown (true);
        globalManualEdit.setFont (juce::Font (12.5f));
        globalManualEdit.setTextToShowWhenEmpty ("Global instructions for how Gemini should design DSP & UI across all VVST instances...", juce::Colours::grey);
        addAndMakeVisible (globalManualEdit);

        // Field 2: Local Plugin Manual (saved ONLY for this active plugin instance)
        localManualLabel.setText ("2. LOCAL PLUGIN MANUAL (Saved ONLY in this plugin instance & FL project / .vvst.json):",
                                  juce::dontSendNotification);
        localManualLabel.setFont (juce::Font (12.0f, juce::Font::bold));
        addAndMakeVisible (localManualLabel);

        localManualEdit.setMultiLine (true, true);
        localManualEdit.setReturnKeyStartsNewLine (true);
        localManualEdit.setScrollbarsShown (true);
        localManualEdit.setFont (juce::Font (12.5f));
        localManualEdit.setTextToShowWhenEmpty ("Instance-specific instructions (e.g. 'Keep this plugin strictly analog warm, never remove the Drive knob, use vintage knob labels')...", juce::Colours::grey);
        addAndMakeVisible (localManualEdit);

        resetDefaultBtn.setButtonText ("Reset Global Default");
        resetDefaultBtn.onClick = [this]
        {
            GlobalConfig fresh;
            globalManualEdit.setText (fresh.defaultGlobalManual);
        };
        addAndMakeVisible (resetDefaultBtn);

        cancelBtn.setButtonText ("Cancel");
        cancelBtn.onClick = [this] { if (onClose) onClose(); };
        addAndMakeVisible (cancelBtn);

        saveBtn.setButtonText ("Save Settings");
        saveBtn.onClick = [this]
        {
            saveChanges();
            if (onClose) onClose();
        };
        addAndMakeVisible (saveBtn);

        loadFromProcessor();
    }

    void setTheme (const GuiThemePreset& newTheme)
    {
        theme = newTheme;
        titleLabel.setColour (juce::Label::textColourId, theme.accent);
        pathInfoLabel.setColour (juce::Label::textColourId, theme.textMuted);
        for (auto* l : { &apiKeyLabel, &modelLabel, &defaultThemeLabel, &globalManualLabel, &localManualLabel })
            l->setColour (juce::Label::textColourId, theme.textPrimary);
        for (auto* e : { &apiKeyEdit, &globalManualEdit, &localManualEdit })
        {
            e->setColour (juce::TextEditor::backgroundColourId, theme.scopeBg);
            e->setColour (juce::TextEditor::textColourId, theme.textPrimary);
            e->setColour (juce::TextEditor::outlineColourId, theme.panelBorder);
            e->setColour (juce::TextEditor::focusedOutlineColourId, theme.accent);
        }
        saveBtn.setColour (juce::TextButton::buttonColourId, theme.accent);
        saveBtn.setColour (juce::TextButton::textColourOffId, theme.bgPrimary.contrasting (0.95f));
        repaint();
    }

    void loadFromProcessor()
    {
        const auto cfg = processor.getGlobalConfig();
        apiKeyEdit.setText (cfg.geminiApiKey, false);
        modelCombo.setText (cfg.geminiModel, juce::dontSendNotification);

        const auto& allThemes = getAllThemePresets();
        int themeIdx = 0;
        for (size_t i = 0; i < allThemes.size(); ++i)
            if (allThemes[i].id == cfg.defaultThemeId)
                themeIdx = static_cast<int> (i);
        defaultThemeCombo.setSelectedItemIndex (themeIdx, juce::dontSendNotification);

        globalManualEdit.setText (cfg.defaultGlobalManual, false);
        localManualEdit.setText (processor.getCurrentSpec().localManual, false);
    }

    void paint (juce::Graphics& g) override
    {
        // Dimmed backdrop
        g.fillAll (juce::Colours::black.withAlpha (0.68f));

        const auto card = getCardBounds().toFloat();
        g.setColour (theme.bgSecondary);
        g.fillRoundedRectangle (card, theme.cornerRadius + 2.0f);
        g.setColour (theme.accent.withAlpha (0.75f));
        g.drawRoundedRectangle (card, theme.cornerRadius + 2.0f, 1.5f);
    }

    void resized() override
    {
        auto area = getCardBounds().reduced (18, 14);
        titleLabel.setBounds (area.removeFromTop (24));
        pathInfoLabel.setBounds (area.removeFromTop (16));
        area.removeFromTop (10);

        // API key row
        apiKeyLabel.setBounds (area.removeFromTop (18));
        auto keyRow = area.removeFromTop (28);
        revealKeyBtn.setBounds (keyRow.removeFromRight (64));
        keyRow.removeFromRight (6);
        apiKeyEdit.setBounds (keyRow);
        area.removeFromTop (10);

        // Model + Default Theme side by side
        auto row2Labels = area.removeFromTop (18);
        auto row2Inputs = area.removeFromTop (28);
        const int halfW = (area.getWidth() - 12) / 2;
        modelLabel.setBounds (row2Labels.removeFromLeft (halfW));
        row2Labels.removeFromLeft (12);
        defaultThemeLabel.setBounds (row2Labels);
        modelCombo.setBounds (row2Inputs.removeFromLeft (halfW));
        row2Inputs.removeFromLeft (12);
        defaultThemeCombo.setBounds (row2Inputs);
        area.removeFromTop (12);

        // Bottom buttons
        auto btnRow = area.removeFromBottom (32);
        saveBtn.setBounds (btnRow.removeFromRight (120));
        btnRow.removeFromRight (8);
        cancelBtn.setBounds (btnRow.removeFromRight (84));
        resetDefaultBtn.setBounds (btnRow.removeFromLeft (150));
        area.removeFromBottom (10);

        // Split remaining space evenly between Field 1 (Global Manual) and Field 2 (Local Manual)
        const int eachH = std::max (70, (area.getHeight() - 48) / 2);
        globalManualLabel.setBounds (area.removeFromTop (20));
        globalManualEdit.setBounds (area.removeFromTop (eachH));
        area.removeFromTop (10);
        localManualLabel.setBounds (area.removeFromTop (20));
        localManualEdit.setBounds (area);
    }

private:
    juce::Rectangle<int> getCardBounds() const
    {
        const int w = std::min (getWidth() - 40, 740);
        const int h = std::min (getHeight() - 36, 590);
        return getLocalBounds().withSizeKeepingCentre (w, h);
    }

    void saveChanges()
    {
        auto cfg = processor.getGlobalConfig();
        cfg.geminiApiKey = apiKeyEdit.getText().trim();
        const auto m = modelCombo.getText().trim();
        if (m.isNotEmpty())
            cfg.geminiModel = m;

        const auto& allThemes = getAllThemePresets();
        const int idx = juce::jlimit (0, static_cast<int> (allThemes.size()) - 1, defaultThemeCombo.getSelectedItemIndex());
        cfg.defaultThemeId = allThemes[static_cast<size_t> (idx)].id;
        cfg.defaultGlobalManual = globalManualEdit.getText();

        processor.setGlobalConfig (cfg, true);
        processor.setLocalManual (localManualEdit.getText());
    }

    VVSTAudioProcessor& processor;
    std::function<void()> onClose;
    GuiThemePreset theme;

    juce::Label titleLabel, pathInfoLabel;
    juce::Label apiKeyLabel, modelLabel, defaultThemeLabel;
    juce::Label globalManualLabel, localManualLabel;
    juce::TextEditor apiKeyEdit;
    juce::TextButton revealKeyBtn;
    juce::ComboBox modelCombo, defaultThemeCombo;
    juce::TextEditor globalManualEdit, localManualEdit;
    juce::TextButton resetDefaultBtn, cancelBtn, saveBtn;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsModalComponent)
};

} // namespace vvst
