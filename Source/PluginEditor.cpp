#include "PluginEditor.h"
#include "Stickers.h"

using namespace kc::ui;

namespace layout
{
    using R = juce::Rectangle<float>;
    // kick page
    const R bodyPanel   { 18.0f, 98.0f, 232.0f, 440.0f };
    const R clickPanel  { 266.0f, 98.0f, 458.0f, 440.0f };
    const R samplePanel { 740.0f, 98.0f, 242.0f, 440.0f };
    // fx page
    const R drivePanel  { 18.0f, 98.0f, 342.0f, 440.0f };
    const R eqPanel     { 376.0f, 98.0f, 284.0f, 440.0f };
    const R outPanel    { 676.0f, 98.0f, 306.0f, 440.0f };
    // rumble page
    const R genPanel    { 18.0f, 98.0f, 232.0f, 440.0f };
    const R duckPanel   { 266.0f, 98.0f, 458.0f, 440.0f };
    const R routePanel  { 740.0f, 98.0f, 242.0f, 440.0f };

    const juce::Point<float> logoCentre { 43.0f, 37.0f };
    constexpr float logoRadius = 25.0f;

    // live footer area (MIDI light + status)
    const juce::Rectangle<int> statusArea { 0, 558, 560, 40 };
}

static const juce::String sep = juce::String::fromUTF8 (" \xc2\xb7 ");
static const char* const version = "V0.2";

static juce::String flNoteName (int midi)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[(midi % 12 + 12) % 12]) + juce::String (midi / 12);
}

// ------------------------------------------------------------------ construction
KickView::KickView (KickProcessor& p, Skin& s)
    : proc (p), skin (s),
      tabKick (s, "KICK"), tabFx (s, "FX"), tabRumble (s, "RUMBLE"),
      presetBar (s), meter (s, param ("volume")),
      tune (s, param ("tune"), "TUNE"), punch (s, param ("punch"), "PUNCH"),
      pitchAmt (s, param ("pitch_amt"), "PITCH"), pitchTime (s, param ("pitch_time"), "PITCH TIME"),
      hold (s, param ("hold"), "HOLD"), decay (s, param ("decay"), "DECAY"),
      scope (s, p),
      noise (s, "NOISE"), snap (s, "SNAP"),
      clickTypeBox (s, { &noise, &snap }, 1, 8, 10),
      clickLvl (s, param ("click_lvl"), "LEVEL"), clickTone (s, param ("click_tone"), "TONE"), clickLen (s, param ("click_len"), "LENGTH"),
      loadBtn (s, "LOAD", false), clearBtn (s, "CLEAR", false),
      slot (s),
      synthLvl (s, param ("synth_lvl"), "SYNTH"), smpLvl (s, param ("smp_lvl"), "SAMPLE"),
      smpPitch (s, param ("smp_pitch"), "PITCH"), smpStart (s, param ("smp_start"), "START"),
      driveSwitch (s, param ("drive_on")),
      soft (s, "SOFT"), hard (s, "HARD"), tube (s, "TUBE"), fold (s, "FOLD"), crush (s, "CRUSH"),
      driveTypeBox (s, { &soft, &hard, &tube, &fold, &crush }, 3, 8, 10),
      drive (s, param ("drive"), "DRIVE"), driveTone (s, param ("drive_tone"), "TONE"), driveMix (s, param ("drive_mix"), "MIX"),
      lowCut (s, param ("low_cut"), "LOW CUT"), eqLow (s, param ("eq_low"), "LOW"), eqMid (s, param ("eq_mid"), "MID"), eqHigh (s, param ("eq_high"), "HIGH"),
      comp (s, param ("comp"), "COMP"), clip (s, param ("clip"), "CLIP"),
      rumbleSwitch (s, param ("rmb_on")),
      rmbSize (s, param ("rmb_size"), "SIZE"), rmbDrive (s, param ("rmb_drive"), "DRIVE"),
      rmbFilter (s, param ("rmb_filter"), "FILTER"), rmbLevel (s, param ("rmb_level"), "LEVEL"),
      rumbleScope (s, p, true),
      lenNote (s, "NOTE"), lenAuto (s, "AUTO"), lenFree (s, "FREE"),
      lengthBox (s, { &lenNote, &lenAuto, &lenFree }, 1, 8, 8),
      rmbDuck (s, param ("rmb_duck"), "DUCK"), rmbSwell (s, param ("rmb_swell"), "SWELL"), rmbOffset (s, param ("rmb_offset"), "OFFSET"),
      outBoth (s, "KICK + RUMBLE"), outKick (s, "KICK ONLY"), outRumble (s, "RUMBLE ONLY"),
      outBox (s, { &outBoth, &outKick, &outRumble }, 1, 8, 10),
      clickTypeGroup (param ("click_type"), { &noise, &snap }),
      driveTypeGroup (param ("drive_type"), { &soft, &hard, &tube, &fold, &crush }),
      lengthGroup (param ("rmb_length"), { &lenNote, &lenAuto, &lenFree }),
      outGroup (param ("out_mode"), { &outBoth, &outKick, &outRumble })
{
    kickPage = { &tune, &punch, &pitchAmt, &pitchTime, &hold, &decay, &scope, &clickTypeBox, &clickLvl, &clickTone, &clickLen,
                 &loadBtn, &clearBtn, &slot, &synthLvl, &smpLvl, &smpPitch, &smpStart };
    fxPage   = { &driveSwitch, &driveTypeBox, &drive, &driveTone, &driveMix, &lowCut, &eqLow, &eqMid, &eqHigh, &comp, &clip };

    rumblePage = { &rumbleSwitch, &rmbSize, &rmbDrive, &rmbFilter, &rmbLevel, &rumbleScope, &lengthBox,
                   &rmbDuck, &rmbSwell, &rmbOffset, &outBox };

    for (auto* c : kickPage)   addChildComponent (c);
    for (auto* c : fxPage)     addChildComponent (c);
    for (auto* c : rumblePage) addChildComponent (c);
    for (auto* c : std::initializer_list<juce::Component*> { &tabKick, &tabFx, &tabRumble, &presetBar, &meter }) addAndMakeVisible (c);

    tabKick.onClick   = [this] { setPage (0); };
    tabFx.onClick     = [this] { setPage (1); };
    tabRumble.onClick = [this] { setPage (2); };

    presetBar.getIndex = [this] { return proc.getPresetIndex(); };
    presetBar.getCount = [this] { return proc.getNumPresetsTotal(); };
    presetBar.getFactoryCount = [] { return kc::numFactoryPresets; };
    presetBar.getName  = [this] (int i) { return proc.getPresetDisplayName (i); };
    presetBar.load     = [this] (int i) { proc.loadPreset (i); presetBar.repaint(); slot.repaint(); };
    presetBar.save     = [this] (const juce::String& name) { const bool ok = proc.saveUserPreset (name); presetBar.repaint(); return ok; };
    presetBar.openFolder = [this] { auto f = proc.getUserPresetFolder(); f.createDirectory(); f.startAsProcess(); };

    slot.getName   = [this] { return proc.getSampleName(); };
    slot.isMissing = [this] { return proc.sampleMissing(); };
    slot.onFile    = [this] (const juce::File& f) { loadSampleFile (f); };
    loadBtn.onClick  = [this] { slot.browse(); };
    clearBtn.onClick = [this] { proc.clearSample(); slot.repaint(); showToast ("SAMPLE CLEARED"); };

    tune.setTooltip ("Final pitch of the kick, in notes (FL names: C5 = middle C). Match it to your track's key");
    punch.setTooltip ("Transient shaper: a harder hit at the start, same body");
    pitchAmt.setTooltip ("How far above TUNE the pitch starts (in semitones). More = a sharper 'zap'");
    pitchTime.setTooltip ("How fast the pitch falls to TUNE. Short = tight and clicky, long = boomy 'boing'");
    hold.setTooltip ("How long the kick stays at full level before it starts to fade");
    decay.setTooltip ("How long the kick takes to fade out (also shortens a long sample)");
    noise.setTooltip ("Click made from a short noise burst (909-style)");
    snap.setTooltip ("Click made from a very fast pitch zap (tight trance / psy 'tok')");
    clickLvl.setTooltip ("How loud the click on top of the kick is");
    clickTone.setTooltip ("Dark .. bright click");
    clickLen.setTooltip ("How long the click lasts");
    synthLvl.setTooltip ("Level of the built-in kick synth");
    smpLvl.setTooltip ("Level of your sample layer");
    smpPitch.setTooltip ("Pitch of your sample, in semitones");
    smpStart.setTooltip ("Skips the start of the sample (to line it up or remove its own click)");
    slot.setTooltip ("Click to choose a kick sample, or drag a WAV / AIFF / FLAC here. DECAY also shortens the sample");
    driveSwitch.setTooltip ("Drive on/off");
    drive.setTooltip ("How hard the kick is pushed into the distortion");
    driveTone.setTooltip ("Low-pass after the distortion: dark .. open");
    driveMix.setTooltip ("Clean .. distorted");
    soft.setTooltip ("Smooth saturation: rounder and louder");
    hard.setTooltip ("Hard clipping: aggressive, square-ish");
    tube.setTooltip ("Asymmetric tube-style: warm, thick");
    fold.setTooltip ("Wavefolder: metallic, gritty overtones");
    crush.setTooltip ("Bitcrusher: lo-fi, digital grit");
    lowCut.setTooltip ("Removes sub rumble below this frequency (OFF at 20 Hz)");
    eqLow.setTooltip ("Low shelf at 100 Hz: more or less weight");
    eqMid.setTooltip ("Bell at 350 Hz: cut for a cleaner, scooped kick; boost for knock");
    eqHigh.setTooltip ("High shelf at 5 kHz: more or less click and air");
    comp.setTooltip ("Compressor: fattens the body, keeps the click");
    clip.setTooltip ("Soft clipper: louder and edgier");
    rumbleSwitch.setTooltip ("Rumble on/off");
    rmbSize.setTooltip ("Size of the reverb the rumble is made from: longer = a longer, washier tail");
    rmbDrive.setTooltip ("Distortion on the rumble: turns the wash into a growl");
    rmbFilter.setTooltip ("Low-pass on the rumble: lower = deeper and rounder, higher = grittier");
    rmbLevel.setTooltip ("How loud the rumble is under the kick");
    rmbDuck.setTooltip ("How far the rumble dips at every kick (100% = silent on the hit)");
    rmbSwell.setTooltip ("How long the rumble takes to come back after each kick, as a share of the beat. Long = reverse-bass swell");
    rmbOffset.setTooltip ("Delays the rumble after the kick. Use it if the low end sounds hollow or thin (phase clash)");
    lenNote.setTooltip ("The rumble lasts as long as the note you draw in the piano roll (short channel-rack steps cut it almost at once)");
    lenAuto.setTooltip ("The rumble is cut just before the next beat, at the project tempo. Works with the channel rack");
    lenFree.setTooltip ("No cut: the reverb decides how long the rumble lasts");
    outBoth.setTooltip ("Kick and rumble from this instance");
    outKick.setTooltip ("Only the kick (the rumble is muted)");
    outRumble.setTooltip ("Only the rumble (the kick still drives it, you just don't hear it)");

    setSize (canvasW, canvasH);
    setPage (proc.getPage());
    lastHits = proc.hitCounter.load();
}

juce::RangedAudioParameter& KickView::param (const char* id)
{
    auto* p = proc.apvts.getParameter (id);
    jassert (p != nullptr);
    return *p;
}

float KickView::value (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }

// ------------------------------------------------------------------ behaviour
void KickView::setPage (int newPage)
{
    page = juce::jlimit (0, 2, newPage);
    proc.setPage (page);
    tabKick.setToggleState (page == 0, juce::dontSendNotification);
    tabFx.setToggleState (page == 1, juce::dontSendNotification);
    tabRumble.setToggleState (page == 2, juce::dontSendNotification);
    for (auto* c : kickPage)   c->setVisible (page == 0);
    for (auto* c : fxPage)     c->setVisible (page == 1);
    for (auto* c : rumblePage) c->setVisible (page == 2);
    background = {};
    repaint();
}

void KickView::themeChanged()
{
    background = {};
    repaint();
}

void KickView::showToast (const juce::String& text)
{
    toast = text;
    toastUntil = juce::Time::getMillisecondCounter() + 2500;
    repaint (layout::statusArea);
}

void KickView::loadSampleFile (const juce::File& f)
{
    if (proc.loadSample (f)) showToast ("LOADED " + f.getFileNameWithoutExtension().toUpperCase());
    else                     showToast ("CAN'T READ THAT FILE");
    slot.repaint();
}

bool KickView::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (page != 0) return false;
    for (const auto& f : files) if (SampleSlot::isAudioFile (f)) return true;
    return false;
}

void KickView::filesDropped (const juce::StringArray& files, int, int)
{
    for (const auto& f : files)
        if (SampleSlot::isAudioFile (f)) { loadSampleFile (juce::File (f)); break; }
}

void KickView::tick()
{
    meterLevel = std::max (proc.outputPeak.exchange (0.0f), meterLevel * 0.86f);
    meter.setLevel (meterLevel);
    if (page == 0) scope.tick();
    if (page == 2) rumbleScope.tick();

    const int idx = proc.getPresetIndex();
    if (idx != lastPresetShown) { lastPresetShown = idx; presetBar.repaint(); }

    const auto name = proc.getSampleName();
    if (name != lastSampleShown) { lastSampleShown = name; slot.repaint(); }

    const auto now = juce::Time::getMillisecondCounter();
    const int hits = proc.hitCounter.load();
    if (hits != lastHits) { lastHits = hits; hitLedUntil = now + 120; }
    if (toast.isNotEmpty() && now > toastUntil) toast = {};
    repaint (layout::statusArea);
}

void KickView::mouseUp (const juce::MouseEvent& e)
{
    if (e.position.getDistanceFrom (layout::logoCentre) <= layout::logoRadius + 3.0f && onThemeToggle)
        onThemeToggle();
}

// ------------------------------------------------------------------ layout
// place a knob by the centre of its body
static void placeKnob (Knob& k, int cx, int cy, int body, int width = 0)
{
    k.setBodySize (body);
    const int f = k.frame();
    const int w = std::max (width > 0 ? width : f, 96);
    k.setBounds (cx - w / 2, cy - f / 2, w, f + 34);
}

void KickView::resized()
{
    tabKick.setBounds (420, 18, 76, 36);
    tabFx.setBounds (504, 18, 58, 36);
    tabRumble.setBounds (570, 18, 94, 36);
    presetBar.setBounds (672, 18, 312, 36);
    meter.setBounds (748, 556, 234, 44);

    // kick page: body
    placeKnob (tune, 84, 173, 56);
    placeKnob (punch, 186, 178, 46);
    placeKnob (pitchAmt, 84, 312, 46);
    placeKnob (pitchTime, 186, 312, 46);
    placeKnob (hold, 84, 444, 46);
    placeKnob (decay, 186, 444, 46);
    // click + scope
    scope.setBounds (284, 120, 422, 176);
    clickTypeBox.setBounds (292, 340, 110, 82);
    placeKnob (clickLvl, 466, 382, 46);
    placeKnob (clickTone, 562, 382, 46);
    placeKnob (clickLen, 658, 382, 46);
    // sample
    loadBtn.setBounds (758, 118, 100, 36);
    clearBtn.setBounds (866, 118, 100, 36);
    slot.setBounds (754, 162, 216, 48);
    placeKnob (synthLvl, 806, 268, 46);
    placeKnob (smpLvl, 914, 268, 46);
    placeKnob (smpPitch, 806, 400, 46);
    placeKnob (smpStart, 914, 400, 46);

    // fx page: drive
    driveSwitch.setBounds (36, 118, 90, 34);
    driveTypeBox.setBounds (36, 164, 306, 82);
    placeKnob (drive, 90, 330, 56);
    placeKnob (driveTone, 190, 330, 56);
    placeKnob (driveMix, 290, 330, 56);
    // eq
    placeKnob (lowCut, 446, 200, 56);
    placeKnob (eqLow, 590, 200, 56);
    placeKnob (eqMid, 446, 380, 56);
    placeKnob (eqHigh, 590, 380, 56);
    // glue + out
    placeKnob (comp, 760, 230, 76);
    placeKnob (clip, 898, 230, 76);

    // rumble page: generator
    rumbleSwitch.setBounds (36, 118, 90, 34);
    placeKnob (rmbSize, 84, 232, 46);
    placeKnob (rmbDrive, 186, 232, 46);
    placeKnob (rmbFilter, 84, 380, 46);
    placeKnob (rmbLevel, 186, 380, 46);
    // scope + duck + length
    rumbleScope.setBounds (284, 120, 422, 176);
    lengthBox.setBounds (292, 340, 110, 122);
    placeKnob (rmbDuck, 466, 382, 46);
    placeKnob (rmbSwell, 562, 382, 46);
    placeKnob (rmbOffset, 658, 382, 46);
    // output
    outBox.setBounds (758, 142, 208, 128);

    background = {};
}

// ------------------------------------------------------------------ painting
void KickView::paint (juce::Graphics& g)
{
    const float scale = juce::jlimit (1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! background.isValid() || std::abs (scale - backgroundScale) > 0.01f)
    {
        backgroundScale = scale;
        background = juce::Image (juce::Image::ARGB, juce::roundToInt ((float) canvasW * scale), juce::roundToInt ((float) canvasH * scale), true);
        juce::Graphics bg (background);
        bg.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        bg.addTransform (juce::AffineTransform::scale (scale));
        paintStatic (bg);
    }
    g.drawImage (background, juce::Rectangle<float> (0.0f, 0.0f, (float) canvasW, (float) canvasH));
    paintStatus (g);
}

void KickView::paintStatic (juce::Graphics& g)
{
    const auto& t = skin.theme;

    if (t.bgData != nullptr)
        g.drawImage (juce::ImageCache::getFromMemory (t.bgData, t.bgSize), juce::Rectangle<float> (0.0f, 0.0f, (float) canvasW, (float) canvasH));
    else
        g.fillAll (juce::Colours::black);

    // ---- header: logo screen (click it to change theme)
    {
        const auto c = layout::logoCentre;
        const float r = layout::logoRadius;
        g.setColour (juce::Colours::black.withAlpha (t.kind == Theme::Kind::kawaii ? 0.12f : 0.4f));
        g.fillEllipse (c.x - r - 4.0f, c.y - r - 1.0f, (r + 4.0f) * 2.0f, (r + 4.0f) * 2.0f + 3.0f);
        g.setColour (t.logoRing);
        g.fillEllipse (c.x - r - 5.0f, c.y - r - 5.0f, (r + 5.0f) * 2.0f, (r + 5.0f) * 2.0f);
        g.setColour (t.kind == Theme::Kind::kawaii ? juce::Colour (0xffffc3dc) : t.bezelMid);
        g.fillEllipse (c.x - r - 4.0f, c.y - r - 4.0f, (r + 4.0f) * 2.0f, (r + 4.0f) * 2.0f);
        g.setColour (t.logoScreen);
        g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        juce::Graphics::ScopedSaveState s (g);
        juce::Path clipPath; clipPath.addEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        g.reduceClipRegion (clipPath);
        drawGlitchSmiley (g, { c.x, c.y + 3.0f }, 12.5f, t, 1.5f, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.3f));
        for (float y = c.y - r; y < c.y + r; y += 3.0f) g.fillRect (c.x - r, y, r * 2.0f, 1.0f);
        g.setColour (t.glare.withMultipliedAlpha (1.5f));
        g.fillEllipse (c.x - r * 0.8f, c.y - r * 1.1f, r * 1.3f, r * 0.8f);
    }

    // ---- title, katakana, part code
    {
        const juce::String name ("KICK CONTROL");
        const auto f = skin.title();
        juce::GlyphArrangement ga;
        if (t.kind == Theme::Kind::kawaii)
        {
            ga.addLineOfText (f, name, 84.0f, 6.0f + f.getAscent());
            juce::Path p; ga.createPath (p);
            g.setColour (t.titleShadow); g.fillPath (p, juce::AffineTransform::translation (2.0f, 3.0f));
            g.setColour (t.titleStroke); g.strokePath (p, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (t.title); g.fillPath (p);
        }
        else
        {
            ga.addLineOfText (f, name, 84.0f, 9.0f + f.getAscent() + 2.0f);
            juce::Path p; ga.createPath (p);
            if (t.titleGlow) glowFill (g, p, t.title, 1.6f);
            else
            {
                g.setColour (t.titleShadow); g.fillPath (p, juce::AffineTransform::translation (0.0f, 1.0f));
                g.setColour (t.title); g.fillPath (p);
            }
        }
        g.setColour (t.ink2);
        g.setFont (juce::Font (skin.readout (13.0f)).withExtraKerningFactor (0.08f));
        g.drawText (juce::String::fromUTF8 ("\xe3\x82\xad\xe3\x83\x83\xe3\x82\xaf\xe3\x82\xb3\xe3\x83\xb3\xe3\x83\x88\xe3\x83\xad\xe3\x83\xbc\xe3\x83\xab"), // キックコントロール
                    juce::Rectangle<float> (t.kind == Theme::Kind::kawaii ? 88.0f : 86.0f, 50.0f, 150.0f, 17.0f), juce::Justification::centredLeft, false);
        g.setFont (skin.mono (8.5f, true, 0.14f));
        g.drawText ("KC-909 // KICK DESIGNER", juce::Rectangle<float> (232.0f, 53.0f, 180.0f, 12.0f), juce::Justification::centredLeft, false);
    }

    // ---- divider under the header
    g.setColour (t.divider);
    g.fillRect (0.0f, 76.0f, (float) canvasW, 2.0f);
    if (! t.dividerHighlight.isTransparent()) { g.setColour (t.dividerHighlight); g.fillRect (0.0f, 78.0f, (float) canvasW, 1.0f); }

    // ---- panels and captions
    auto caption = [&] (const juce::String& text, float x, float y, float w = 120.0f, juce::Justification j = juce::Justification::centredLeft)
    {
        g.setColour (t.ink);
        g.setFont (skin.label (10.0f));
        g.drawText (text, juce::Rectangle<float> (x, y, w, 14.0f), j, false);
    };
    auto body = [&] (const juce::String& text, juce::Rectangle<int> r, int lines)
    {
        g.setColour (t.ink2);
        g.setFont (t.roundedFont ? Skin::make (skin.fredoka, 12.5f, 0.02f) : skin.mono (10.5f, false, 0.02f));
        g.drawFittedText (text, r, juce::Justification::topLeft, lines, 1.0f);
    };

    if (page == 0)
    {
        drawSection (g, layout::bodyPanel, "BODY", "SINE + PITCH DROP", skin);
        drawSection (g, layout::clickPanel, "CLICK + SCOPE", "CH1 KICK" + sep + "CH2 PITCH", skin);
        drawSection (g, layout::samplePanel, "SAMPLE", "LAYER", skin);
        caption ("CLICK TYPE", 292.0f, 318.0f, 110.0f);
        body ("The scope redraws the kick as you turn any knob, effects included. "
              "Play a note to see the beam.", { 292, 470, 330, 50 }, 3);
    }
    else if (page == 2)
    {
        drawSection (g, layout::genPanel, "RUMBLE", "FROM THE KICK", skin);
        drawSection (g, layout::duckPanel, "DUCK + SCOPE", "CH1 OUT" + sep + "CH2 RUMBLE", skin);
        drawSection (g, layout::routePanel, "OUTPUT", "MODE", skin);
        caption ("LENGTH", 292.0f, 318.0f, 110.0f);
        body ("The rumble is made from the kick: change the kick and the rumble follows.",
              { 36, 470, 200, 50 }, 3);
        body ("DUCK dips the rumble on each kick, SWELL brings it back. "
              "Long SWELL + full DUCK = reverse-bass swell.", { 420, 470, 290, 50 }, 3);
        body ("Two-instance trick: load Kick Control twice with the same preset. "
              "One on KICK ONLY (channel rack), one on RUMBLE ONLY + NOTE "
              "(piano roll), each on its own mixer track.", { 758, 290, 208, 140 }, 9);
    }
    else
    {
        drawSection (g, layout::drivePanel, "DRIVE", "4X OVERSAMPLED", skin);
        drawSection (g, layout::eqPanel, "EQ", "100 HZ" + sep + "350 HZ" + sep + "5 KHZ", skin);
        drawSection (g, layout::outPanel, "GLUE + OUT", "COMP" + sep + "CLIP", skin);
        body ("SOFT round, HARD aggressive, TUBE warm, FOLD metallic, CRUSH lo-fi. "
              "TONE darkens the distortion.", { 36, 440, 220, 80 }, 5);
        body ("COMP fattens the body. CLIP adds loudness and edge. "
              "Drag the OUT bar (bottom right) for volume.", { 694, 380, 200, 100 }, 5);
    }

    // ---- footer strip (static parts)
    {
        const juce::Rectangle<float> f (0.0f, 556.0f, (float) canvasW, 44.0f);
        g.setGradientFill (juce::ColourGradient (t.footTop, 0.0f, f.getY(), t.footBottom, 0.0f, f.getBottom(), false));
        g.fillRect (f);
        if (t.kind == Theme::Kind::phosphor) { g.setColour (juce::Colour (0x99ff96e6)); g.fillRect (0.0f, 555.0f, (float) canvasW, 1.0f); }
        g.setColour (t.footBorder);
        g.fillRect (0.0f, 556.0f, (float) canvasW, 2.0f);

        float x = 560.0f;
        const int bars[] = { 2,1,1,3,1,2,1,1,2,3,1,1,2,1,3,1,2,2,1,1 };
        g.setColour (t.barcode);
        for (int i = 0; i < 20; ++i)
        {
            if (i % 2 == 0) g.fillRect (x, 568.0f, (float) bars[i] * 1.3f, 20.0f);
            x += (float) bars[i] * 1.3f + 0.6f;
        }
        g.setColour (t.footText.withMultipliedAlpha (0.6f));
        g.setFont (skin.mono (8.0f, false, 0.1f));
        g.drawText ("SN 0909-0001", juce::Rectangle<float> (636.0f, 572.0f, 100.0f, 12.0f), juce::Justification::centredLeft, false);
        g.drawText (version, juce::Rectangle<float> (636.0f, 583.0f, 100.0f, 10.0f), juce::Justification::centredLeft, false);
    }

    if (t.stickers) paintStickers (g);
}

void KickView::paintStickers (juce::Graphics& g)
{
    using S = Sticker;
    auto st = [&] (S k, float x, float y, float rot, float sc) { drawSticker (g, k, x, y, rot, sc, skin); };
    st (S::banner, 424.0f, 66.0f, -6.0f, 0.78f);

    if (page == 0)
    {
        st (S::bow, 986.0f, 330.0f, 16.0f, 0.8f);
        st (S::mascot, 246.0f, 540.0f, -12.0f, 0.75f);
        st (S::heart, 668.0f, 500.0f, 10.0f, 0.85f);
        st (S::sparkle, 720.0f, 470.0f, -14.0f, 0.7f);
        st (S::badge303, 790.0f, 512.0f, 8.0f, 0.8f);
        st (S::acidPill, 875.0f, 505.0f, -4.0f, 0.9f);
        st (S::cherries, 952.0f, 522.0f, -10.0f, 0.75f);
    }
    else if (page == 2)
    {
        st (S::bolt, 230.0f, 140.0f, 18.0f, 0.75f);
        st (S::melting, 360.0f, 500.0f, -6.0f, 0.85f);
        st (S::heart, 905.0f, 470.0f, 10.0f, 0.85f);
        st (S::badge303, 790.0f, 505.0f, 8.0f, 0.8f);
        st (S::cherries, 955.0f, 520.0f, -10.0f, 0.75f);
        st (S::mascot, 246.0f, 540.0f, -12.0f, 0.75f);
    }
    else
    {
        st (S::yellowSmiley, 300.0f, 480.0f, -8.0f, 0.8f);
        st (S::heart, 520.0f, 505.0f, 10.0f, 0.85f);
        st (S::acidPill, 610.0f, 520.0f, -4.0f, 0.85f);
        st (S::mascot, 760.0f, 515.0f, -12.0f, 0.85f);
        st (S::badge303, 935.0f, 500.0f, 8.0f, 0.85f);
        st (S::sparkle, 965.0f, 150.0f, -14.0f, 0.7f);
    }
}

void KickView::paintStatus (juce::Graphics& g)
{
    const auto& t = skin.theme;
    const float cy = 579.0f;
    const auto ledCol = t.kind == Theme::Kind::kawaii ? juce::Colours::white : t.phos;
    const bool lit = juce::Time::getMillisecondCounter() < hitLedUntil;

    drawLed (g, { 18.0f, cy - 4.0f, 8.0f, 8.0f }, lit, t, ledCol);
    g.setColour (t.footText);
    g.setFont (skin.mono (10.5f, true, 0.12f));
    g.drawText ("MIDI", juce::Rectangle<float> (34.0f, cy - 8.0f, 40.0f, 16.0f), juce::Justification::centredLeft, false);

    const int note = proc.lastNote.load();
    juce::String status;
    if (toast.isNotEmpty())  status = toast;
    else if (note < 0)       status = "ONE-SHOT" + sep + "PLAY C5 FOR THE TUNED PITCH";
    else                     status = "LAST HIT " + flNoteName (note) + (note == 60 ? sep + "AS TUNED" : sep + "TRANSPOSED " + juce::String (note - 60 > 0 ? "+" : "") + juce::String (note - 60));
    const float bpm = proc.hostTempo.load();
    if (toast.isEmpty())
        status += sep + (bpm > 0.0f ? juce::String (juce::roundToInt (bpm)) + " BPM" : juce::String ("NO HOST TEMPO (130)"));
    g.setColour (t.footText.withMultipliedAlpha (toast.isNotEmpty() ? 1.0f : 0.7f));
    g.setFont (skin.mono (10.5f, false, 0.12f));
    g.drawFittedText (status, juce::Rectangle<float> (76.0f, cy - 8.0f, 470.0f, 16.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
}

// ------------------------------------------------------------------ editor
KickEditor::KickEditor (KickProcessor& p)
    : AudioProcessorEditor (p), proc (p), view (p, skin)
{
    skin.loadFonts();

    view.onThemeToggle = [this]
    {
        proc.setTheme ((proc.getTheme() + 1) % 3);
        applyTheme();
    };
    applyTheme();
    addAndMakeVisible (view);

    setResizable (true, true);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) KickView::canvasW / (double) KickView::canvasH);
    setResizeLimits (700, 420, 1600, 960);
    setSize (KickView::canvasW, KickView::canvasH);

    startTimerHz (30);
}

KickEditor::~KickEditor() { stopTimer(); }

void KickEditor::applyTheme()
{
    skin.theme = Theme::byIndex (proc.getTheme());
    view.themeChanged();
}

void KickEditor::resized()
{
    const float scale = (float) getWidth() / (float) KickView::canvasW;
    view.setBounds (0, 0, KickView::canvasW, KickView::canvasH);
    view.setTransform (juce::AffineTransform::scale (scale));
}
