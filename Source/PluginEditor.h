#pragma once

#include "PluginProcessor.h"
#include "Ui.h"
#include "KickUi.h"

// Everything is laid out on a fixed 1000 x 600 canvas (same as Squelch), then scaled to the window size.
class KickView : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    KickView (KickProcessor&, kc::ui::Skin&);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    // dropping a sample anywhere on the SAMPLE panel loads it
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    void tick();          // ~30x per second
    void themeChanged();  // rebuild the cached background
    std::function<void()> onThemeToggle;

    static constexpr int canvasW = 1000, canvasH = 600;

private:
    using Btn = kc::ui::Btn;
    using Knob = kc::ui::Knob;

    juce::RangedAudioParameter& param (const char* id);
    float value (const char* id) const;
    void setPage (int page);
    void loadSampleFile (const juce::File& f);
    void showToast (const juce::String& text);
    void paintStatic (juce::Graphics&);
    void paintStickers (juce::Graphics&);
    void paintStatus (juce::Graphics&);

    KickProcessor& proc;
    kc::ui::Skin& skin;

    // header
    Btn tabKick, tabFx, tabRumble;
    kc::ui::PresetBar presetBar;
    kc::ui::OutMeter meter;

    // kick page
    Knob tune, punch, pitchAmt, pitchTime, hold, decay;
    kc::ui::KickScope scope;
    Btn noise, snap;
    kc::ui::SegmentBox clickTypeBox;
    Knob clickLvl, clickTone, clickLen;
    Btn loadBtn, clearBtn;
    kc::ui::SampleSlot slot;
    Knob synthLvl, smpLvl, smpPitch, smpStart;

    // fx page
    kc::ui::ToggleSwitch driveSwitch;
    Btn soft, hard, tube, fold, crush;
    kc::ui::SegmentBox driveTypeBox;
    Knob drive, driveTone, driveMix;
    Knob lowCut, eqLow, eqMid, eqHigh;
    Knob comp, clip;

    // rumble page
    kc::ui::ToggleSwitch rumbleSwitch;
    Knob rmbSize, rmbDrive, rmbFilter, rmbLevel;
    kc::ui::KickScope rumbleScope;
    Btn lenNote, lenAuto, lenFree;
    kc::ui::SegmentBox lengthBox;
    Knob rmbDuck, rmbSwell, rmbOffset;
    Btn outBoth, outKick, outRumble;
    kc::ui::SegmentBox outBox;

    kc::ui::ChoiceGroup clickTypeGroup, driveTypeGroup, lengthGroup, outGroup;

    std::vector<juce::Component*> kickPage, fxPage, rumblePage;
    int page = 0;
    int lastPresetShown = -1, lastHits = 0;
    juce::String lastSampleShown;
    float meterLevel = 0.0f;
    juce::uint32 hitLedUntil = 0;
    juce::String toast;
    juce::uint32 toastUntil = 0;

    juce::Image background;
    float backgroundScale = 0.0f;
};

class KickEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit KickEditor (KickProcessor&);
    ~KickEditor() override;

    void resized() override;

private:
    void timerCallback() override { view.tick(); }
    void applyTheme();

    KickProcessor& proc;
    kc::ui::Skin skin;
    KickView view;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickEditor)
};
