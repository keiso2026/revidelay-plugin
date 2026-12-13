#include "PluginProcessor.h"
#include "PluginEditor.h"
// Layout budget - verified arithmetically (FM Synth lesson).
// Window 820x500, padding 16 -> inner 788 x 468:
//  title 30 + gap6 + selector 28 + gap10 = 74
//  tap columns 252 (header22+4 + toggles26+4 + display22+4
//    + knob labels18 + knobs104 + gap4 + level label16 + slider24
//    = 248, 4 spare) + gap10
//  bottom common row 114 (label18 + knob96)
//  total 74+252+10+114 = 450 <= 468, 18 spare for the version strip.
// Selector row: Preset label56+6 + trigger300 + BPM label96 from the
//  left; ON76+8 + B26+4 + copy28+4 + A26+8 = 180 from the right;
//  362+96+180 = 638 <= 788.
// Tap columns: 3 x 254 + 2 gaps x 12 = 786 <= 788. Inside a column
//  (padding 8 -> 238): ms knob115 + gap8 + Note knob115 = 238;
//  Level label44 + slider194 = 238.
// Bottom row: 7 knobs x 112 = 784 <= 788
//  (Feedback / HPF / LPF / Duck / Mod / Mix / Output).
ReviDelayAudioProcessorEditor::ReviDelayAudioProcessorEditor (ReviDelayAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    auto& apvts = audioProcessor.getValueTreeState();
    // Factory preset names come from the preset parameter itself, so
    // the menu can never drift from the processor's list.
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (ReviDelayAudioProcessor::presetParameterID)))
        factoryPresetNames = choice->choices;
    titleLabel.setText (JucePlugin_Name, juce::dontSendNotification);
    titleLabel.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, juce::Colours::whitesmoke);
    titleLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (titleLabel);
    presetLabel.setText ("Preset", juce::dontSendNotification);
    presetLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    presetLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (presetLabel);
    addAndMakeVisible (presetBox);
    rebuildPresetMenu();
    // The preset trigger is a plain button (see PresetMenuButton
    // in the header): onClick -> openPresetMenu(), no latched
    // popup state anywhere, so the menu opens on every click.
    presetBox.onClick = [this] { openPresetMenu(); };
    for (auto* b : { &abButtonA, &abButtonB })
    {
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
        b->setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4da3ff));
        b->setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
        b->setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        addAndMakeVisible (*b);
    }
    abButtonA.onClick = [this] { audioProcessor.setActiveABSlot (0); updateABButtons(); };
    abButtonB.onClick = [this] { audioProcessor.setActiveABSlot (1); updateABButtons(); };
    // ">" ASCII at 28 px wide - do NOT change back to U+2192: it
    // rendered as "..." in Studio One (ReviComp 2A bug, fixed v1.0.1).
    abCopyButton.setButtonText (">");
    abCopyButton.setTitle ("Copy A to B"); abCopyButton.setTooltip ("Copy A to B");
    abCopyButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
    abCopyButton.setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
    abCopyButton.onClick = [this] { audioProcessor.copyABSlotAToB(); updateABButtons(); };
    addAndMakeVisible (abCopyButton);
    updateABButtons();
    powerToggle.setColour (juce::ToggleButton::textColourId, juce::Colours::whitesmoke);
    powerToggle.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff4da3ff));
    powerToggle.setToggleState (apvts.getRawParameterValue (ReviDelayAudioProcessor::bypassParameterID)->load() < 0.5f, juce::dontSendNotification);
    powerToggle.onClick = [this]
    {
        const bool on = powerToggle.getToggleState();
        if (auto* param = audioProcessor.getValueTreeState().getParameter (ReviDelayAudioProcessor::bypassParameterID))
        { param->beginChangeGesture(); param->setValueNotifyingHost (param->convertTo0to1 (on ? 0.0f : 1.0f)); param->endChangeGesture(); }
    };
    addAndMakeVisible (powerToggle);
    // === PLUGIN-SPECIFIC: ReviDelay controls ===
    bpmLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    bpmLabel.setFont (juce::FontOptions (13.0f));
    bpmLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (bpmLabel);
    setupRotarySlider (feedbackSlider.slider, feedbackSlider.label, "Feedback", 84, 18, false);
    setupRotarySlider (hpfSlider.slider, hpfSlider.label, "HPF", 84, 18, false);
    setupRotarySlider (lpfSlider.slider, lpfSlider.label, "LPF", 84, 18, false);
    setupRotarySlider (duckSlider.slider, duckSlider.label, "Duck", 84, 18, false);
    setupRotarySlider (modSlider.slider, modSlider.label, "Mod", 84, 18, false);
    setupRotarySlider (mixSlider.slider, mixSlider.label, "Mix", 84, 18, false);
    setupRotarySlider (outputSlider.slider, outputSlider.label, "Output", 84, 18, false);
    feedbackAttachment = std::make_unique<SliderAttachment> (apvts, ReviDelayAudioProcessor::feedbackParameterID, feedbackSlider.slider);
    hpfAttachment = std::make_unique<SliderAttachment> (apvts, ReviDelayAudioProcessor::hpfParameterID, hpfSlider.slider);
    lpfAttachment = std::make_unique<SliderAttachment> (apvts, ReviDelayAudioProcessor::lpfParameterID, lpfSlider.slider);
    duckAttachment = std::make_unique<SliderAttachment> (apvts, ReviDelayAudioProcessor::duckParameterID, duckSlider.slider);
    modAttachment = std::make_unique<SliderAttachment> (apvts, ReviDelayAudioProcessor::modParameterID, modSlider.slider);
    mixAttachment = std::make_unique<SliderAttachment> (apvts, ReviDelayAudioProcessor::mixParameterID, mixSlider.slider);
    outputAttachment = std::make_unique<SliderAttachment> (apvts, ReviDelayAudioProcessor::outputParameterID, outputSlider.slider);
    static const char* tapHeaders[3] = { "LEFT", "CENTER", "RIGHT" };
    for (int i = 0; i < 3; ++i)
    {
        auto& tap = tapControls[i];
        tap.headerLabel.setText (tapHeaders[i], juce::dontSendNotification);
        tap.headerLabel.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        tap.headerLabel.setColour (juce::Label::textColourId,
                                   i == 1 ? juce::Colour (0xffffb74d) : juce::Colours::whitesmoke);
        tap.headerLabel.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (tap.headerLabel);
        tap.timeDisplayLabel.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        tap.timeDisplayLabel.setColour (juce::Label::textColourId, juce::Colour (0xffffb74d));
        tap.timeDisplayLabel.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (tap.timeDisplayLabel);
        for (auto* toggle : { &tap.onToggle, &tap.syncToggle })
        {
            toggle->setColour (juce::ToggleButton::textColourId, juce::Colours::whitesmoke);
            toggle->setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff4da3ff));
            addAndMakeVisible (*toggle);
        }
        setupRotarySlider (tap.timeSlider, tap.msLabel, "ms", 76, 18, false);
        setupRotarySlider (tap.divisionSlider, tap.noteLabel, "Note", 76, 18, false);
        tap.divisionSlider.setMouseDragSensitivity (120);
        tap.levelLabel.setText ("Level", juce::dontSendNotification);
        tap.levelLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        tap.levelLabel.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (tap.levelLabel);
        tap.levelSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        tap.levelSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 18);
        tap.levelSlider.setColour (juce::Slider::trackColourId, juce::Colour (0xffffb74d));
        tap.levelSlider.setColour (juce::Slider::thumbColourId, juce::Colours::whitesmoke);
        tap.levelSlider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::lightgrey);
        addAndMakeVisible (tap.levelSlider);
        tap.onAttachment = std::make_unique<ButtonAttachment> (apvts, ReviDelayAudioProcessor::tapOnParameterIDs[i], tap.onToggle);
        tap.syncAttachment = std::make_unique<ButtonAttachment> (apvts, ReviDelayAudioProcessor::tapSyncParameterIDs[i], tap.syncToggle);
        tap.timeAttachment = std::make_unique<SliderAttachment> (apvts, ReviDelayAudioProcessor::tapTimeParameterIDs[i], tap.timeSlider);
        tap.divisionAttachment = std::make_unique<SliderAttachment> (apvts, ReviDelayAudioProcessor::tapDivisionParameterIDs[i], tap.divisionSlider);
        tap.levelAttachment = std::make_unique<SliderAttachment> (apvts, ReviDelayAudioProcessor::tapLevelParameterIDs[i], tap.levelSlider);
    }
    refreshTapDisplays();
    versionLabel.setText ("v" + juce::String (ProjectInfo::versionString), juce::dontSendNotification);
    versionLabel.setFont (juce::FontOptions (11.0f));
    versionLabel.setJustificationType (juce::Justification::bottomRight);
    versionLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (versionLabel);
    setSize (820, 500);
    startTimerHz (15);
}
ReviDelayAudioProcessorEditor::~ReviDelayAudioProcessorEditor() { stopTimer(); }
void ReviDelayAudioProcessorEditor::setupRotarySlider (juce::Slider& slider, juce::Label& label, const juce::String& name, int tw, int th, bool)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, tw, th);
    slider.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xffffb74d));
    slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff3a3a3a));
    slider.setColour (juce::Slider::thumbColourId, juce::Colours::whitesmoke);
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::lightgrey);
    addAndMakeVisible (slider);
    label.setText (name, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (label);
}
void ReviDelayAudioProcessorEditor::timerCallback()
{
    const bool on = audioProcessor.getValueTreeState().getRawParameterValue (ReviDelayAudioProcessor::bypassParameterID)->load() < 0.5f;
    if (powerToggle.getToggleState() != on) powerToggle.setToggleState (on, juce::dontSendNotification);
    updateABButtons();
    if (currentUserPresetName.isEmpty()) refreshPresetSelectionDisplay();
    refreshTapDisplays();
}
namespace { constexpr int userPresetIdBase = 1000; constexpr int saveActionId = 9001; constexpr int deleteActionId = 9002; }
void ReviDelayAudioProcessorEditor::openPresetMenu()
{
    // The editor's own preset menu, with the currently shown
    // item ticked. A PopupMenu reports every chosen id -
    // including the currently shown preset - and reports 0 when
    // dismissed, so re-selecting applies and cancelling changes
    // nothing. Reached from a plain button click with no
    // ComboBox menuActive latch in between (see the header), so
    // it runs on every click, indefinitely.
    juce::PopupMenu menu;
    const int currentId = currentPresetMenuId();
    for (int i = 0; i < factoryPresetNames.size(); ++i)
        menu.addItem (i + 1, factoryPresetNames[i], true, currentId == i + 1);
    if (! userPresetNames.isEmpty())
    {
        menu.addSeparator();
        menu.addSectionHeader ("User Presets");
        for (int i = 0; i < userPresetNames.size(); ++i)
            menu.addItem (userPresetIdBase + i, "User: " + userPresetNames[i], true, currentId == userPresetIdBase + i);
    }
    menu.addSeparator();
    menu.addItem (saveActionId, "Save Current as User Preset...");
    menu.addItem (deleteActionId, "Delete User Preset...");
    ++presetMenuOpenCount;
    juce::Component::SafePointer<ReviDelayAudioProcessorEditor> safeThis (this);
    auto callback = [safeThis] (int result)
    {
        if (auto* self = safeThis.getComponent())
            self->handlePresetMenuResult (result);
    };
    if (presetMenuPresenter != nullptr)
        presetMenuPresenter (menu, callback);   // test hook only
    else
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBox), callback);
}
void ReviDelayAudioProcessorEditor::handlePresetMenuResult (int result)
{
    if (result == 0) return;   // dismissed: change nothing
    displayedPresetId = result;
    applyPresetMenuChoice (result);
    refreshPresetSelectionDisplay();
}
int ReviDelayAudioProcessorEditor::currentPresetMenuId()
{
    if (currentUserPresetName.isNotEmpty()) { const int idx = userPresetNames.indexOf (currentUserPresetName); if (idx >= 0) return userPresetIdBase + idx; currentUserPresetName.clear(); }
    const int fi = (int) audioProcessor.getValueTreeState().getRawParameterValue (ReviDelayAudioProcessor::presetParameterID)->load();
    return juce::jlimit (0, factoryPresetNames.size() - 1, fi) + 1;
}
void ReviDelayAudioProcessorEditor::rebuildPresetMenu()
{
    // The menu items live only in openPresetMenu()'s PopupMenu
    // (the trigger button holds no item list), so rebuilding
    // just refreshes the names and the display.
    userPresetNames = audioProcessor.getUserPresetNames();
    refreshPresetSelectionDisplay();
}
void ReviDelayAudioProcessorEditor::refreshPresetSelectionDisplay()
{
    displayedPresetId = currentPresetMenuId();
    juce::String text;
    if (displayedPresetId >= userPresetIdBase && displayedPresetId < userPresetIdBase + userPresetNames.size())
        text = "User: " + userPresetNames[displayedPresetId - userPresetIdBase];
    else if (displayedPresetId >= 1 && displayedPresetId <= factoryPresetNames.size())
        text = factoryPresetNames[displayedPresetId - 1];
    presetBox.setDisplayedText (text);
}
void ReviDelayAudioProcessorEditor::applyPresetMenuChoice (int id)
{
    if (id >= 1 && id <= factoryPresetNames.size()) { currentUserPresetName.clear(); if (auto* param = audioProcessor.getValueTreeState().getParameter (ReviDelayAudioProcessor::presetParameterID)) { param->beginChangeGesture(); param->setValueNotifyingHost (param->convertTo0to1 ((float) (id - 1))); param->endChangeGesture(); audioProcessor.requestPresetReapply (id - 1); } return; }
    // The requestPresetReapply() call above matters: if this
    // preset was already current, setting the parameter changed
    // nothing, so the processor's change poll would never
    // re-apply it. When the value DID change, the request is
    // harmless - the poll applies the preset exactly once
    // either way.
    if (id >= userPresetIdBase && id < userPresetIdBase + userPresetNames.size()) { const auto name = userPresetNames[id - userPresetIdBase]; if (audioProcessor.loadUserPreset (name)) currentUserPresetName = name; refreshPresetSelectionDisplay(); return; }
    if (id == saveActionId) { saveUserPresetFlow(); return; }
    if (id == deleteActionId) { deleteUserPresetFlow(); return; }
}
void ReviDelayAudioProcessorEditor::saveUserPresetFlow()
{
    auto* window = new juce::AlertWindow ("Save User Preset", "Enter a name for the current settings:", juce::AlertWindow::NoIcon);
    window->addTextEditor ("name", currentUserPresetName);
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window] (int result)
    {
        if (result != 1) { refreshPresetSelectionDisplay(); return; }
        const auto name = keisoplug::sanitiseUserPresetName (window->getTextEditorContents ("name"));
        if (name.isEmpty()) { refreshPresetSelectionDisplay(); return; }
        auto doSave = [this, name] { if (audioProcessor.saveUserPreset (name)) currentUserPresetName = name; rebuildPresetMenu(); };
        if (audioProcessor.userPresetExists (name) && name != currentUserPresetName)
            juce::AlertWindow::showOkCancelBox (juce::AlertWindow::QuestionIcon, "Overwrite User Preset?", "A user preset named \"" + name + "\" already exists. Overwrite it?", "Overwrite", "Cancel", nullptr, juce::ModalCallbackFunction::create ([this, doSave] (int c) { if (c == 1) doSave(); else refreshPresetSelectionDisplay(); }));
        else doSave();
    }), true);
}
void ReviDelayAudioProcessorEditor::deleteUserPresetFlow()
{
    if (userPresetNames.isEmpty()) { juce::AlertWindow::showMessageBoxAsync (juce::AlertWindow::InfoIcon, "Delete User Preset", "There are no user presets to delete."); refreshPresetSelectionDisplay(); return; }
    auto* window = new juce::AlertWindow ("Delete User Preset", "Choose the user preset to delete:", juce::AlertWindow::NoIcon);
    window->addComboBox ("presetList", userPresetNames);
    if (currentUserPresetName.isNotEmpty()) if (auto* box = window->getComboBoxComponent ("presetList")) box->setSelectedItemIndex (userPresetNames.indexOf (currentUserPresetName), juce::dontSendNotification);
    window->addButton ("Delete", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window] (int result)
    {
        if (result != 1) { refreshPresetSelectionDisplay(); return; }
        juce::String name;
        if (auto* box = window->getComboBoxComponent ("presetList")) { const int idx = box->getSelectedItemIndex(); if (idx >= 0 && idx < userPresetNames.size()) name = userPresetNames[idx]; }
        if (name.isEmpty()) { refreshPresetSelectionDisplay(); return; }
        juce::AlertWindow::showOkCancelBox (juce::AlertWindow::WarningIcon, "Delete User Preset?", "Delete the user preset \"" + name + "\"? This cannot be undone.", "Delete", "Cancel", nullptr, juce::ModalCallbackFunction::create ([this, name] (int c) { if (c == 1) { audioProcessor.deleteUserPreset (name); if (currentUserPresetName == name) currentUserPresetName.clear(); } rebuildPresetMenu(); }));
    }), true);
}
void ReviDelayAudioProcessorEditor::updateABButtons()
{
    const bool aActive = audioProcessor.getActiveABSlot() == 0;
    if (abButtonA.getToggleState() != aActive) abButtonA.setToggleState (aActive, juce::dontSendNotification);
    if (abButtonB.getToggleState() == aActive) abButtonB.setToggleState (! aActive, juce::dontSendNotification);
}
void ReviDelayAudioProcessorEditor::refreshTapDisplays()
{
    auto& apvts = audioProcessor.getValueTreeState();
    const double bpm = audioProcessor.getCurrentBpm();
    const juce::String bpmText = "BPM " + juce::String (bpm, std::abs (bpm - std::lround (bpm)) < 0.05 ? 0 : 1);
    if (bpmLabel.getText() != bpmText)
        bpmLabel.setText (bpmText, juce::dontSendNotification);
    for (int i = 0; i < 3; ++i)
    {
        auto& tap = tapControls[i];
        const bool on = apvts.getRawParameterValue (ReviDelayAudioProcessor::tapOnParameterIDs[i])->load() > 0.5f;
        const bool sync = apvts.getRawParameterValue (ReviDelayAudioProcessor::tapSyncParameterIDs[i])->load() > 0.5f;
        if (tap.timeSlider.isEnabled() == sync)   tap.timeSlider.setEnabled (! sync);
        if (tap.divisionSlider.isEnabled() != sync) tap.divisionSlider.setEnabled (sync);
        tap.timeSlider.setAlpha (sync ? 0.35f : 1.0f);
        tap.msLabel.setAlpha (sync ? 0.35f : 1.0f);
        tap.divisionSlider.setAlpha (sync ? 1.0f : 0.35f);
        tap.noteLabel.setAlpha (sync ? 1.0f : 0.35f);
        juce::String text;
        if (sync)
        {
            const int div = juce::jlimit (0, 9, (int) apvts.getRawParameterValue (ReviDelayAudioProcessor::tapDivisionParameterIDs[i])->load());
            const double ms = keisoplug::divisionBeats[(size_t) div] * 60000.0 / bpm;
            text = juce::String (keisoplug::divisionNames[(size_t) div]) + "  "
                 + juce::String ((int) std::lround (juce::jmin (4500.0, ms))) + " ms";
        }
        else
        {
            text = juce::String ((int) std::lround (apvts.getRawParameterValue (ReviDelayAudioProcessor::tapTimeParameterIDs[i])->load())) + " ms";
        }
        if (tap.timeDisplayLabel.getText() != text)
            tap.timeDisplayLabel.setText (text, juce::dontSendNotification);
        tap.timeDisplayLabel.setAlpha (on ? 1.0f : 0.35f);
        tap.headerLabel.setAlpha (on ? 1.0f : 0.45f);
    }
}
void ReviDelayAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff202024));
    for (int i = 0; i < 3; ++i)
    {
        auto bounds = tapControls[i].columnBounds.toFloat();
        if (bounds.isEmpty())
            continue;
        g.setColour (juce::Colour (0xff26262c));
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (i == 1 ? juce::Colour (0xff8a6a3a) : juce::Colour (0xff3a3a40));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);
    }
}
void ReviDelayAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16); // 788 x 468 at 820x500
    titleLabel.setBounds (area.removeFromTop (30)); area.removeFromTop (6);
    auto selectorRow = area.removeFromTop (28);
    powerToggle.setBounds (selectorRow.removeFromRight (76)); selectorRow.removeFromRight (8);
    abButtonB.setBounds (selectorRow.removeFromRight (26)); selectorRow.removeFromRight (4);
    abCopyButton.setBounds (selectorRow.removeFromRight (28)); selectorRow.removeFromRight (4);
    abButtonA.setBounds (selectorRow.removeFromRight (26)); selectorRow.removeFromRight (8);
    presetLabel.setBounds (selectorRow.removeFromLeft (56)); selectorRow.removeFromLeft (6);
    presetBox.setBounds (selectorRow.removeFromLeft (300));
    bpmLabel.setBounds (selectorRow.removeFromLeft (96));
    area.removeFromTop (10);
    auto tapArea = area.removeFromTop (252);
    for (int i = 0; i < 3; ++i)
    {
        auto& tap = tapControls[i];
        auto col = tapArea.removeFromLeft (254);
        if (i < 2)
            tapArea.removeFromLeft (12);
        tap.columnBounds = col;
        auto inner = col.reduced (8, 4); // 238 wide
        tap.headerLabel.setBounds (inner.removeFromTop (22)); inner.removeFromTop (4);
        auto toggleRow = inner.removeFromTop (26);
        tap.onToggle.setBounds (toggleRow.removeFromLeft (90));
        tap.syncToggle.setBounds (toggleRow.removeFromLeft (100));
        inner.removeFromTop (4);
        tap.timeDisplayLabel.setBounds (inner.removeFromTop (22)); inner.removeFromTop (4);
        auto knobLabels = inner.removeFromTop (18);
        tap.msLabel.setBounds (knobLabels.removeFromLeft (115)); knobLabels.removeFromLeft (8);
        tap.noteLabel.setBounds (knobLabels.removeFromLeft (115));
        auto knobs = inner.removeFromTop (104);
        tap.timeSlider.setBounds (knobs.removeFromLeft (115)); knobs.removeFromLeft (8);
        tap.divisionSlider.setBounds (knobs.removeFromLeft (115));
        inner.removeFromTop (4);
        tap.levelLabel.setBounds (inner.removeFromTop (16));
        tap.levelSlider.setBounds (inner.removeFromTop (24));
    }
    area.removeFromTop (10);
    auto bottomRow = area.removeFromTop (114);
    for (auto* item : { &feedbackSlider, &hpfSlider, &lpfSlider, &duckSlider, &modSlider, &mixSlider, &outputSlider })
    {
        auto col = bottomRow.removeFromLeft (112);
        item->label.setBounds (col.removeFromTop (18));
        item->slider.setBounds (col.removeFromTop (96));
    }
    versionLabel.setBounds (getWidth() - 8 - 70, getHeight() - 16, 70, 14);
}
