#include "PluginEditor.h"
#include "../Common/StarterPresets.h"
#include "../Common/ThemePresets.h"

namespace vvst
{

VVSTAudioProcessorEditor::VVSTAudioProcessorEditor (VVSTAudioProcessor& processorRef)
    : AudioProcessorEditor (&processorRef),
      processor (processorRef),
      currentTheme (getThemePresetById ("studio_dark")),
      oscilloscope (processorRef.getAudioAnalysis()),
      spectrum (processorRef.getAudioAnalysis(), processorRef.getSafetyLimiter()),
      dynamicCanvas (processorRef.getParameterPool()),
      chatSidebar (processorRef, [this] { openSettingsModal(); })
{
    setLookAndFeel (&lnf);

    // Top bar widgets
    brandLabel.setText (processor.isSynthTarget() ? "VVST SYNTH" : "VVST", juce::dontSendNotification);
    brandLabel.setFont (juce::Font (15.0f, juce::Font::bold));
    addAndMakeVisible (brandLabel);

    patchNameLabel.setFont (juce::Font (14.0f, juce::Font::bold));
    addAndMakeVisible (patchNameLabel);

    patchSubLabel.setFont (juce::Font (11.0f));
    addAndMakeVisible (patchSubLabel);

    // Starter Presets selector
    starterPresetCombo.setTextWhenNothingSelected ("Starter Presets...");
    const auto& starters = getStarterPresets();
    for (size_t i = 0; i < starters.size(); ++i)
        starterPresetCombo.addItem ("[" + starters[i].category + "] " + starters[i].name, static_cast<int> (i) + 1);
    starterPresetCombo.onChange = [this]
    {
        const int idx = starterPresetCombo.getSelectedItemIndex();
        const auto& all = getStarterPresets();
        if (idx >= 0 && idx < static_cast<int> (all.size()))
        {
            auto next = getStarterSpecById (all[static_cast<size_t> (idx)].id, processor.isSynthTarget());
            next.localManual = processor.getCurrentSpec().localManual;
            next.chatHistory = processor.getCurrentSpec().chatHistory;
            processor.applyPluginSpec (next, true, false, nullptr);
        }
    };
    addAndMakeVisible (starterPresetCombo);

    // GUI Theme Preset selector (6 visual presets)
    const auto& themes = getAllThemePresets();
    for (size_t i = 0; i < themes.size(); ++i)
        themePresetCombo.addItem (themes[i].name, static_cast<int> (i) + 1);
    themePresetCombo.onChange = [this]
    {
        const int idx = themePresetCombo.getSelectedItemIndex();
        const auto& all = getAllThemePresets();
        if (idx >= 0 && idx < static_cast<int> (all.size()))
            processor.setThemeId (all[static_cast<size_t> (idx)].id);
    };
    addAndMakeVisible (themePresetCombo);

    saveJsonBtn.setTooltip ("Export plugin & local manual as .vvst.json");
    saveJsonBtn.onClick = [this] { savePresetDialog(); };
    addAndMakeVisible (saveJsonBtn);

    loadJsonBtn.setTooltip ("Import a .vvst.json plugin preset");
    loadJsonBtn.onClick = [this] { loadPresetDialog(); };
    addAndMakeVisible (loadJsonBtn);

    undoBtn.onClick = [this] { processor.undo(); };
    redoBtn.onClick = [this] { processor.redo(); };
    addAndMakeVisible (undoBtn);
    addAndMakeVisible (redoBtn);

    abBtn.setTooltip ("Toggle A/B comparison slot");
    abBtn.onClick = [this] { processor.toggleAB(); };
    addAndMakeVisible (abBtn);

    copyAbBtn.setTooltip ("Copy current state to alternate A/B slot");
    copyAbBtn.onClick = [this] { processor.copyAToB(); };
    addAndMakeVisible (copyAbBtn);

    inspectorBtn.setTooltip ("Inspect & edit raw Plugin JSON / DSP graph");
    inspectorBtn.onClick = [this] { openInspectorModal(); };
    addAndMakeVisible (inspectorBtn);

    settingsBtn.setTooltip ("Gemini API Key, Model, Global Default Manual & Local Plugin Manual");
    settingsBtn.onClick = [this] { openSettingsModal(); };
    addAndMakeVisible (settingsBtn);

    toggleChatBtn.setTooltip ("Show or hide the right-side AI Vibe-Coding Chat");
    toggleChatBtn.onClick = [this] { toggleChatPanel(); };
    addAndMakeVisible (toggleChatBtn);

    // Global automatable audio controls
    auto& pool = processor.getParameterPool();
    addAndMakeVisible (bypassBtn);
    bypassAttach = std::make_unique<juce::ButtonParameterAttachment> (*pool.bypass, bypassBtn);

    auto setupMiniSlider = [this] (juce::Slider& sl, juce::Label& lb, const juce::String& name,
                                   juce::RangedAudioParameter& param,
                                   std::unique_ptr<juce::SliderParameterAttachment>& attach)
    {
        sl.setSliderStyle (juce::Slider::LinearHorizontal);
        sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 18);
        sl.setDoubleClickReturnValue (true, param.convertFrom0to1 (param.getDefaultValue()));
        addAndMakeVisible (sl);
        lb.setText (name, juce::dontSendNotification);
        lb.setFont (juce::Font (11.0f, juce::Font::bold));
        lb.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (lb);
        attach = std::make_unique<juce::SliderParameterAttachment> (param, sl);
    };

    setupMiniSlider (inGainSlider, inGainLabel, "IN", *pool.inputGainDb, inGainAttach);
    setupMiniSlider (dryWetSlider, dryWetLabel, "MIX", *pool.dryWet, dryWetAttach);
    setupMiniSlider (outGainSlider, outGainLabel, "OUT", *pool.outputGainDb, outGainAttach);

    cpuLabel.setFont (juce::Font (juce::Font::getDefaultMonospacedFontName(), 11.0f, juce::Font::bold));
    cpuLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (cpuLabel);

    // Visualizers + Main Dynamic UI + Right Hideable Chat
    addAndMakeVisible (oscilloscope);
    addAndMakeVisible (spectrum);
    addAndMakeVisible (dynamicCanvas);
    addAndMakeVisible (chatSidebar);

    chatShown = processor.isChatVisible();
    chatSidebar.setVisible (chatShown);
    toggleChatBtn.setButtonText (chatShown ? "Hide Chat" : "Show Chat");

    processor.addChangeListener (this);
    syncFromProcessor();

    setResizable (true, true);
    setResizeLimits (760, 560, 1920, 1200);
    setSize (chatShown ? 1200 : 860, 740);

    startTimerHz (5);
}

VVSTAudioProcessorEditor::~VVSTAudioProcessorEditor()
{
    stopTimer();
    processor.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

int VVSTAudioProcessorEditor::getControlParameterIndex (juce::Component& control)
{
    const auto& pool = processor.getParameterPool();
    if (&control == &bypassBtn) return pool.bypass->getParameterIndex();
    if (&control == &inGainSlider) return pool.inputGainDb->getParameterIndex();
    if (&control == &dryWetSlider) return pool.dryWet->getParameterIndex();
    if (&control == &outGainSlider) return pool.outputGainDb->getParameterIndex();
    return dynamicCanvas.findParameterIndexForComponent (control);
}

void VVSTAudioProcessorEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    syncFromProcessor();
}

void VVSTAudioProcessorEditor::timerCallback()
{
    processor.reclaimRetiredEngines();
    cpuLabel.setText ("CPU " + juce::String (processor.getCpuUsagePercent(), 1) + "%", juce::dontSendNotification);
}

void VVSTAudioProcessorEditor::applyTheme (const juce::String& themeId)
{
    currentTheme = getThemePresetById (themeId);
    lnf.setTheme (currentTheme);

    brandLabel.setColour (juce::Label::textColourId, currentTheme.accent);
    patchNameLabel.setColour (juce::Label::textColourId, currentTheme.textPrimary);
    patchSubLabel.setColour (juce::Label::textColourId, currentTheme.textMuted);
    inGainLabel.setColour (juce::Label::textColourId, currentTheme.textMuted);
    dryWetLabel.setColour (juce::Label::textColourId, currentTheme.textMuted);
    outGainLabel.setColour (juce::Label::textColourId, currentTheme.textMuted);
    cpuLabel.setColour (juce::Label::textColourId, currentTheme.textMuted);

    oscilloscope.setTheme (currentTheme);
    spectrum.setTheme (currentTheme);
    dynamicCanvas.setTheme (currentTheme);
    chatSidebar.setTheme (currentTheme);
    if (settingsModal) settingsModal->setTheme (currentTheme);
    if (inspectorModal) inspectorModal->setTheme (currentTheme);

    // Sync combo selection
    const auto& allThemes = getAllThemePresets();
    for (size_t i = 0; i < allThemes.size(); ++i)
    {
        if (allThemes[i].id == currentTheme.id)
        {
            themePresetCombo.setSelectedItemIndex (static_cast<int> (i), juce::dontSendNotification);
            break;
        }
    }

    repaint();
}

void VVSTAudioProcessorEditor::syncFromProcessor()
{
    const auto& spec = processor.getCurrentSpec();
    patchNameLabel.setText (spec.name, juce::dontSendNotification);
    patchSubLabel.setText (spec.subtitle, juce::dontSendNotification);

    applyTheme (spec.themeId);
    dynamicCanvas.rebuildFromSpec (spec, currentTheme);
    chatSidebar.refreshFromProcessor();

    undoBtn.setEnabled (processor.canUndo());
    redoBtn.setEnabled (processor.canRedo());
    abBtn.setButtonText (processor.isSlotBActive() ? "B" : "A");
    copyAbBtn.setButtonText (processor.isSlotBActive() ? "B>A" : "A>B");

    oscilloscope.setVisible (spec.ui.showOscilloscope);
    spectrum.setVisible (spec.ui.showSpectrum);
    resized();
}

void VVSTAudioProcessorEditor::toggleChatPanel()
{
    chatShown = ! chatShown;
    processor.setChatVisible (chatShown);
    chatSidebar.setVisible (chatShown);
    toggleChatBtn.setButtonText (chatShown ? "Hide Chat" : "Show Chat");

    // Adjust width gracefully when toggling right chat sidebar
    const int targetW = chatShown ? std::max (1120, getWidth() + kChatWidth)
                                  : std::max (780, getWidth() - kChatWidth);
    setSize (juce::jlimit (760, 1920, targetW), getHeight());
    resized();
}

void VVSTAudioProcessorEditor::openSettingsModal()
{
    if (inspectorModal) inspectorModal.reset();
    settingsModal = std::make_unique<SettingsModalComponent> (processor, [this]
    {
        settingsModal.reset();
        chatSidebar.refreshFromProcessor();
    });
    settingsModal->setTheme (currentTheme);
    addAndMakeVisible (*settingsModal);
    settingsModal->setBounds (getLocalBounds());
}

void VVSTAudioProcessorEditor::openInspectorModal()
{
    if (settingsModal) settingsModal.reset();
    inspectorModal = std::make_unique<InspectorModalComponent> (processor, [this]
    {
        inspectorModal.reset();
    });
    inspectorModal->setTheme (currentTheme);
    addAndMakeVisible (*inspectorModal);
    inspectorModal->setBounds (getLocalBounds());
}

void VVSTAudioProcessorEditor::savePresetDialog()
{
    const auto defaultDir = GlobalConfigStore::getPresetsDirectory();
    const auto safeName = juce::File::createLegalFileName (processor.getCurrentSpec().name) + ".vvst.json";
    fileChooser = std::make_unique<juce::FileChooser> ("Save VVST Plugin Preset (.vvst.json)",
                                                       defaultDir.getChildFile (safeName),
                                                       "*.json");
    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f != juce::File())
        {
            if (! f.getFileName().endsWithIgnoreCase (".json"))
                f = f.withFileExtension (".vvst.json");
            processor.exportPresetToFile (f);
        }
    });
}

void VVSTAudioProcessorEditor::loadPresetDialog()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Load VVST Plugin Preset (.vvst.json)",
                                                       GlobalConfigStore::getPresetsDirectory(),
                                                       "*.json");
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f.existsAsFile())
        {
            juce::String err;
            if (! processor.importPresetFromFile (f, err))
            {
                ChatMessage msg;
                msg.role = "system";
                msg.text = "Could not load preset: " + err;
                msg.timestamp = juce::Time::getCurrentTime().formatted ("%H:%M");
                processor.appendChatMessage (msg);
            }
        }
    });
}

void VVSTAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (currentTheme.bgPrimary);

    // Top bar background
    g.setColour (currentTheme.bgSecondary);
    g.fillRect (0, 0, getWidth(), 48);
    g.setColour (currentTheme.panelBorder);
    g.drawHorizontalLine (48, 0.0f, static_cast<float> (getWidth()));

    // Global audio strip background
    const int mainW = chatShown ? (getWidth() - kChatWidth) : getWidth();
    g.setColour (currentTheme.bgSecondary.interpolatedWith (currentTheme.bgPrimary, 0.45f));
    g.fillRect (0, 49, mainW, 34);
    g.setColour (currentTheme.panelBorder.withAlpha (0.7f));
    g.drawHorizontalLine (83, 0.0f, static_cast<float> (mainW));
}

void VVSTAudioProcessorEditor::resized()
{
    auto full = getLocalBounds();

    // 1) Top Bar (48px)
    auto topBar = full.removeFromTop (48).reduced (8, 8);
    brandLabel.setBounds (topBar.removeFromLeft (processor.isSynthTarget() ? 102 : 56));
    topBar.removeFromLeft (6);

    // Right-side controls in Top Bar
    toggleChatBtn.setBounds (topBar.removeFromRight (84));
    topBar.removeFromRight (5);
    settingsBtn.setBounds (topBar.removeFromRight (72));
    topBar.removeFromRight (5);
    inspectorBtn.setBounds (topBar.removeFromRight (36));
    topBar.removeFromRight (6);
    copyAbBtn.setBounds (topBar.removeFromRight (40));
    topBar.removeFromRight (3);
    abBtn.setBounds (topBar.removeFromRight (28));
    topBar.removeFromRight (6);
    redoBtn.setBounds (topBar.removeFromRight (46));
    topBar.removeFromRight (3);
    undoBtn.setBounds (topBar.removeFromRight (46));
    topBar.removeFromRight (6);
    loadJsonBtn.setBounds (topBar.removeFromRight (46));
    topBar.removeFromRight (3);
    saveJsonBtn.setBounds (topBar.removeFromRight (46));
    topBar.removeFromRight (6);
    themePresetCombo.setBounds (topBar.removeFromRight (126));
    topBar.removeFromRight (6);
    starterPresetCombo.setBounds (topBar.removeFromRight (152));
    topBar.removeFromRight (8);

    // Remaining space in Top Bar shows Patch Name & Subtitle
    auto nameCol = topBar;
    patchNameLabel.setBounds (nameCol.removeFromTop (18));
    patchSubLabel.setBounds (nameCol);

    // 2) Right-side Hideable Chat Sidebar
    if (chatShown)
    {
        auto chatArea = full.removeFromRight (kChatWidth);
        chatSidebar.setBounds (chatArea);
    }

    // 3) Main Plugin Interface (Left / Rest of GUI)
    auto mainArea = full;

    // Global Audio Strip (34px)
    auto strip = mainArea.removeFromTop (34).reduced (8, 5);
    bypassBtn.setBounds (strip.removeFromLeft (96));
    cpuLabel.setBounds (strip.removeFromRight (76));
    strip.removeFromRight (8);

    const int slGroupW = std::min (185, std::max (110, strip.getWidth() / 3));
    auto placeGlobal = [&] (juce::Label& lb, juce::Slider& sl)
    {
        auto grp = strip.removeFromLeft (slGroupW);
        lb.setBounds (grp.removeFromLeft (30));
        sl.setBounds (grp.reduced (2, 0));
    };
    placeGlobal (inGainLabel, inGainSlider);
    placeGlobal (dryWetLabel, dryWetSlider);
    placeGlobal (outGainLabel, outGainSlider);

    // Visualizers Row (5-Period Pitch-Locked Oscilloscope + FFT Spectrum)
    const bool showScope = oscilloscope.isVisible();
    const bool showSpec = spectrum.isVisible();
    if (showScope || showSpec)
    {
        auto vizArea = mainArea.removeFromTop (148).reduced (8, 6);
        if (showScope && showSpec)
        {
            const int scopeW = static_cast<int> (vizArea.getWidth() * 0.58f);
            oscilloscope.setBounds (vizArea.removeFromLeft (scopeW).withTrimmedRight (4));
            spectrum.setBounds (vizArea.withTrimmedLeft (4));
        }
        else if (showScope)
        {
            oscilloscope.setBounds (vizArea);
        }
        else
        {
            spectrum.setBounds (vizArea);
        }
    }

    // Dynamic Generated Controls Canvas
    dynamicCanvas.setBounds (mainArea.reduced (4, 2));

    // Modals cover full editor window
    if (settingsModal) settingsModal->setBounds (getLocalBounds());
    if (inspectorModal) inspectorModal->setBounds (getLocalBounds());
}

} // namespace vvst
