#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// Editor skeleton (shared template code, based on ReviComp 2A
// v1.0.1). Already wired: title (plugin name ONLY - no vendor name,
// standing rule), preset menu with factory + "User: <name>" presets
// and Save / Delete actions, A / ">" copy / B buttons (">" is ASCII
// on purpose: U+2192 showed as "..." in Studio One; width 28 px),
// ON/OFF toggle, version label bottom-right taken from the project
// version. Plugin-specific controls go in the marked sections.

// Preset menu trigger - a plain juce::Button, NOT a ComboBox.
// Why: re-selecting the currently shown preset must re-apply
// it, but a stock ComboBox never fires onChange for an
// unchanged id (setSelectedId suppresses the notification).
// ReviDrum V v1.2.1 first worked around that by overriding
// ComboBox::showPopup() to show the editor's own PopupMenu -
// which introduced a worse bug: every route to a ComboBox
// menu funnels through ComboBox::showPopupIfNotActive(),
// which latches the private menuActive flag and only calls
// showPopup() while it is false; only the STOCK showPopup
// clears the latch (finished callback -> hidePopup()), so the
// override left menuActive true forever and the menu opened
// exactly once. Corrected in ReviDrum V v1.2.2: the trigger is
// a button carrying NO popup state - every click fires
// onClick, the editor shows its own PopupMenu (which reports
// EVERY chosen id, including the current preset, and 0 on
// dismiss), and the processor half (requestPresetReapply())
// makes the re-apply land. Keep the two halves together, and
// do not "simplify" this back into a ComboBox.
class PresetMenuButton final : public juce::Button
{
public:
    PresetMenuButton() : juce::Button ({}) {}
    void setDisplayedText (const juce::String& text) { displayedText = text; repaint(); }
    juce::String getDisplayedText() const { return displayedText; }
    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        auto bounds = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff2f3b46));
        g.fillRoundedRectangle (bounds, 3.0f);
        g.setColour (juce::Colour (0xff9aa4ac));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 3.0f, 1.0f);
        const float arrowW = 26.0f;
        g.setColour (highlighted || down ? juce::Colour (0xff4da3ff) : juce::Colour (0xff8e8e96));
        juce::Path arrow;
        const float cx = bounds.getRight() - arrowW * 0.5f, cy = bounds.getCentreY();
        arrow.addTriangle (cx - 5.0f, cy - 3.0f, cx + 5.0f, cy - 3.0f, cx, cy + 4.0f);
        g.fillPath (arrow);
        g.setColour (juce::Colours::whitesmoke);
        g.setFont (juce::FontOptions (13.5f));
        g.drawText (displayedText, getLocalBounds().withWidth ((int) (bounds.getWidth() - arrowW - 4)).reduced (8, 0),
                    juce::Justification::centredLeft, true);
    }
private:
    juce::String displayedText;
};

class ReviDelayAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ReviDelayAudioProcessorEditor (ReviDelayAudioProcessor& processor);
    ~ReviDelayAudioProcessorEditor() override;
    void paint (juce::Graphics& g) override;
    void resized() override;
    // Applies one preset-menu choice (factory / user / Save /
    // Delete item id, same ids as the menu carries). Called by
    // the editor's popup-result handler; public so the test
    // harness can drive the exact menu path headlessly.
    void applyPresetMenuChoice (int itemId);
    // The preset menu path: the trigger button's onClick calls
    // openPresetMenu() and nothing else (no latched state, so
    // it works on every click); the async result lands in
    // handlePresetMenuResult() (0 = dismissed, change nothing).
    // Public, with a presenter test hook, so the headless
    // tests can verify the menu opens repeatedly - copy the
    // ReviDrum V v1.2.2 test pattern for new plugins.
    void openPresetMenu();
    void handlePresetMenuResult (int result);
    int getPresetMenuOpenCount() const noexcept { return presetMenuOpenCount; }
    using PresetMenuPresenter = std::function<void (juce::PopupMenu, std::function<void (int)>)>;
    void setPresetMenuPresenter (PresetMenuPresenter presenter) { presetMenuPresenter = std::move (presenter); }
private:
    void timerCallback() override;
    void setupRotarySlider (juce::Slider& slider, juce::Label& label, const juce::String& name, int textBoxWidth, int textBoxHeight, bool big);
    int currentPresetMenuId();
    void rebuildPresetMenu(); void refreshPresetSelectionDisplay();
    void saveUserPresetFlow(); void deleteUserPresetFlow(); void updateABButtons();
    void refreshTapDisplays();
    ReviDelayAudioProcessor& audioProcessor;
    juce::Label titleLabel, presetLabel, versionLabel, bpmLabel;
    PresetMenuButton presetBox;
    int displayedPresetId = 0;
    int presetMenuOpenCount = 0;
    PresetMenuPresenter presetMenuPresenter;
    juce::ToggleButton powerToggle { "ON" };
    juce::TextButton abButtonA { "A" }, abCopyButton, abButtonB { "B" };
    juce::StringArray userPresetNames;
    juce::StringArray factoryPresetNames; // read from the preset parameter
    juce::String currentUserPresetName;
    struct SliderWithLabel { juce::Slider slider; juce::Label label; };
    SliderWithLabel mixSlider, outputSlider;
    // === PLUGIN-SPECIFIC: ReviDelay controls ===
    // One column per tap (Left / Center / Right). Both the ms knob
    // and the division knob stay visible; the inactive one is
    // dimmed/disabled by the Sync toggle (no attachment rebinding).
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    struct TapControls
    {
        juce::Label headerLabel, timeDisplayLabel, msLabel, noteLabel, levelLabel;
        juce::ToggleButton onToggle { "ON" }, syncToggle { "Sync" };
        juce::Slider timeSlider, divisionSlider, levelSlider;
        std::unique_ptr<ButtonAttachment> onAttachment, syncAttachment;
        std::unique_ptr<SliderAttachment> timeAttachment, divisionAttachment, levelAttachment;
        juce::Rectangle<int> columnBounds;
    };
    TapControls tapControls[3];
    SliderWithLabel feedbackSlider, hpfSlider, lpfSlider, duckSlider, modSlider;
    std::unique_ptr<SliderAttachment> mixAttachment, outputAttachment;
    std::unique_ptr<SliderAttachment> feedbackAttachment, hpfAttachment, lpfAttachment,
                                      duckAttachment, modAttachment;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviDelayAudioProcessorEditor)
};
