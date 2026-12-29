#pragma once

#include "PluginProcessor.h"
#include "Ui.h"
#include "RumbleUi.h"

// Laid out on a fixed 1000 x 600 canvas (same as Squelch), scaled to the window size.
class KickView : public juce::Component
{
public:
    KickView (KickProcessor&, kc::ui::Skin&);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    void tick();
    void themeChanged();
    std::function<void()> onThemeToggle;

    static constexpr int canvasW = 1000, canvasH = 600;

private:
    using Btn = kc::ui::Btn;
    using Knob = kc::ui::Knob;

    struct ChainControls
    {
        ChainControls (kc::ui::Skin& s, KickProcessor& p, int index, std::function<juce::RangedAudioParameter& (const std::string&)> param);
        kc::ui::ToggleSwitch onSwitch;
        kc::ui::ParamToggleButton solo;
        Btn lock, roll;
        kc::ui::ModuleStrip strip;
        Knob space, drive, tone, level;
    };

    juce::RangedAudioParameter& param (const std::string& id);
    void setPage (int page);
    void showToast (const juce::String& text);
    void paintStatic (juce::Graphics&);
    void paintStickers (juce::Graphics&);
    void paintStatus (juce::Graphics&);

    KickProcessor& proc;
    kc::ui::Skin& skin;

    Btn tabRumble, tabBlend;
    kc::ui::PresetBar presetBar;
    kc::ui::OutMeter meter;

    // rumble page
    kc::ui::StyleSelector style;
    Btn generateBtn, undoBtn;
    kc::ui::RumbleScope miniScope;
    std::vector<std::unique_ptr<ChainControls>> chains;

    // blend page
    kc::ui::RumbleScope bigScope;
    Knob punch, rumble, align, clip;
    kc::ui::ParamToggleButton flip;
    Knob duck, swell, length;
    Btn rollOff, roll8, roll16, syncHit, syncBeat, outBoth, outRumble;
    kc::ui::SegmentBox rollBox, syncBox, outBox;
    kc::ui::ChoiceGroup rollGroup, syncGroup, outGroup;
    Knob lowCut, highCut;

    std::vector<juce::Component*> rumblePage, blendPage;
    int page = 0;
    int lastPresetShown = -1;
    juce::uint32 lastHits = 0, hitLedUntil = 0, toastUntil = 0;
    float meterLevel = 0.0f;
    juce::String toast;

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
    void timerCallback() override { proc.pollScope(); view.tick(); }
    void applyTheme();

    KickProcessor& proc;
    kc::ui::Skin skin;
    KickView view;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickEditor)
};
