#include "PluginEditor.h"
#include "Stickers.h"

using namespace kc::ui;

namespace layout
{
    using R = juce::Rectangle<float>;
    inline R chainPanel (int i) { return { 18.0f + (float) i * 327.0f, 162.0f, 311.0f, 376.0f }; }
    const R scopePanel  { 18.0f, 98.0f, 480.0f, 262.0f };
    const R levelsPanel { 514.0f, 98.0f, 468.0f, 262.0f };
    const R shapePanel  { 18.0f, 376.0f, 630.0f, 162.0f };
    const R bandPanel   { 664.0f, 376.0f, 318.0f, 162.0f };

    const juce::Point<float> logoCentre { 43.0f, 37.0f };
    constexpr float logoRadius = 25.0f;
    const juce::Rectangle<int> statusArea { 0, 558, 560, 40 };
}

static const juce::String sep = juce::String::fromUTF8 (" \xc2\xb7 ");
static const char* const version = "V0.3.2";

// ------------------------------------------------------------------ one chain's controls
KickView::ChainControls::ChainControls (Skin& s, KickProcessor& p, int i, std::function<juce::RangedAudioParameter& (const std::string&)> prm)
    : onSwitch (s, prm ("c" + std::to_string (i + 1) + "_on")),
      solo (s, "SOLO", prm ("c" + std::to_string (i + 1) + "_solo")),
      lock (s, "LOCK"), roll (s, "ROLL", false, Icon::sparkle),
      strip (s, p, i),
      space (s, prm ("c" + std::to_string (i + 1) + "_space"), "SPACE"),
      drive (s, prm ("c" + std::to_string (i + 1) + "_drive"), "DRIVE"),
      tone (s, prm ("c" + std::to_string (i + 1) + "_tone"), "TONE"),
      level (s, prm ("c" + std::to_string (i + 1) + "_level"), "LEVEL")
{
    solo.init();
    onSwitch.setTooltip ("Chain on/off");
    solo.setTooltip ("Hear only this chain (with the kick)");
    lock.setTooltip ("Locked chains are kept when you press GENERATE");
    roll.setTooltip ("New random settings for this chain only, in the current style (UNDO brings the old ones back)");
    space.setTooltip ("Reverb size: longer tail, more wash");
    drive.setTooltip ("How hard this chain is distorted");
    tone.setTooltip ("Filter frequency: lower = deeper, higher = grittier");
    level.setTooltip ("This chain's level in the rumble");
}

// ------------------------------------------------------------------ construction
KickView::KickView (KickProcessor& p, Skin& s)
    : proc (p), skin (s),
      tabRumble (s, "RUMBLE"), tabBlend (s, "BLEND"),
      presetBar (s), meter (s, param ("volume")),
      style (s, param ("style")),
      generateBtn (s, "GENERATE", false, Icon::sparkle), undoBtn (s, "UNDO", false),
      miniScope (s, p, true),
      bigScope (s, p, false),
      punch (s, param ("punch"), "PUNCH"), rumble (s, param ("rumble"), "RUMBLE"), align (s, param ("align"), "ALIGN"), clip (s, param ("clip"), "CLIP"),
      flip (s, "FLIP", param ("flip")),
      duck (s, param ("duck"), "DUCK"), swell (s, param ("swell"), "SWELL"), length (s, param ("length"), "LENGTH"),
      rollOff (s, "OFF"), roll8 (s, "1/8"), roll16 (s, "1/16"), syncHit (s, "HIT"), syncBeat (s, "BEAT"),
      outBoth (s, "KICK + RUMBLE"), outRumble (s, "RUMBLE ONLY"),
      rollBox (s, { &rollOff, &roll8, &roll16 }, 3, 8, 8), syncBox (s, { &syncHit, &syncBeat }, 2, 8, 8),
      outBox (s, { &outBoth, &outRumble }, 2, 8, 8),
      rollGroup (param ("roll"), { &rollOff, &roll8, &roll16 }), syncGroup (param ("sync"), { &syncHit, &syncBeat }),
      outGroup (param ("output"), { &outBoth, &outRumble }),
      lowCut (s, param ("low_cut"), "LOW CUT"), highCut (s, param ("high_cut"), "HIGH CUT")
{
    for (int i = 0; i < kc::numChains; ++i)
    {
        chains.push_back (std::make_unique<ChainControls> (s, p, i, [this] (const std::string& id) -> juce::RangedAudioParameter& { return param (id); }));
        auto& c = *chains.back();
        c.lock.setToggleState (proc.isLocked (i), juce::dontSendNotification);
        c.lock.onClick = [this, i, &c]
        {
            const bool now = ! proc.isLocked (i);
            proc.setLocked (i, now);
            c.lock.setToggleState (now, juce::dontSendNotification);
            showToast ("CHAIN " + juce::String (i + 1) + (now ? " LOCKED" : " UNLOCKED"));
        };
        c.roll.onClick = [this, i]
        {
            if (proc.randomizeChain (i)) showToast ("CHAIN " + juce::String (i + 1) + " ROLLED" + sep + "UNDO TO GO BACK");
            else                         showToast ("CHAIN " + juce::String (i + 1) + " IS LOCKED");
        };
        for (auto* comp : std::initializer_list<juce::Component*> { &c.onSwitch, &c.solo, &c.lock, &c.roll, &c.strip, &c.space, &c.drive, &c.tone, &c.level })
            rumblePage.push_back (comp);
    }
    rumblePage.insert (rumblePage.begin(), { &style, &generateBtn, &undoBtn, &miniScope });
    blendPage = { &bigScope, &punch, &rumble, &align, &clip, &flip, &outBox, &duck, &swell, &length, &rollBox, &syncBox, &lowCut, &highCut };

    for (auto* c : rumblePage) addChildComponent (c);
    for (auto* c : blendPage)  addChildComponent (c);
    for (auto* c : std::initializer_list<juce::Component*> { &tabRumble, &tabBlend, &presetBar, &meter }) addAndMakeVisible (c);
    flip.init();

    tabRumble.onClick = [this] { setPage (0); };
    tabBlend.onClick  = [this] { setPage (1); };

    generateBtn.onClick = [this] { proc.generate(); showToast ("GENERATED " + juce::String (kc::styleNames[juce::roundToInt (proc.apvts.getRawParameterValue ("style")->load())]) + sep + "UNDO TO GO BACK"); };
    undoBtn.onClick     = [this] { showToast (proc.undo() ? "UNDONE" : "NOTHING TO UNDO"); };
    style.onChange      = [this] { showToast ("NOW PRESS GENERATE"); };

    presetBar.getIndex = [this] { return proc.getPresetIndex(); };
    presetBar.getCount = [this] { return proc.getNumPresetsTotal(); };
    presetBar.getFactoryCount = [] { return kc::numFactoryPresets; };
    presetBar.getName  = [this] (int i) { return proc.getPresetDisplayName (i); };
    presetBar.load     = [this] (int i) { proc.loadPreset (i); presetBar.repaint(); };
    presetBar.save     = [this] (const juce::String& name) { const bool ok = proc.saveUserPreset (name); presetBar.repaint(); return ok; };
    presetBar.openFolder = [this] { auto f = proc.getUserPresetFolder(); f.createDirectory(); f.startAsProcess(); };

    generateBtn.setTooltip ("Builds new rumble chains in the chosen style (locked chains are kept). Every result is levelled against your kick");
    undoBtn.setTooltip ("Back to the settings before the last GENERATE, ROLL or preset");
    punch.setTooltip ("Level of your kick. Your kick is never processed, only turned up or down");
    rumble.setTooltip ("Level of the whole rumble");
    align.setTooltip ("Delays the rumble. If the low end sounds hollow or thin, try 2-10 ms");
    clip.setTooltip ("Soft clipper on the kick + rumble: louder and denser. Leaves everything under -6 dB alone");
    flip.setTooltip ("Flips the rumble's polarity. Try it if kick and rumble seem to cancel each other");
    duck.setTooltip ("How far the rumble dips on every kick (100% = silent on the hit)");
    swell.setTooltip ("How long the rumble takes to come back after each kick (or each roll step)");
    length.setTooltip ("Where the rumble stops, as a share of the beat. The reverb and echo are emptied there, so nothing bleeds into the next kick. Fully right = RING (no cut)");
    rollOff.setTooltip ("One dip per kick");
    roll8.setTooltip ("The dip repeats every 1/8: a pulsing rumble");
    roll16.setTooltip ("The dip repeats every 1/16: the classic rolling rumble");
    syncHit.setTooltip ("The shape starts on every kick it hears (works with any pattern)");
    syncBeat.setTooltip ("The shape starts on every beat of the project grid, even without a kick");
    outBoth.setTooltip ("Your kick and the rumble come out of this track");
    outRumble.setTooltip ("Only the rumble comes out (your kick still drives it). For a separate rumble track: send your kick track to a second track and put Kick Control there on RUMBLE ONLY");
    outGroup.onChange = [this] (int v) { punch.setAlpha (v == 1 ? 0.35f : 1.0f); };
    punch.setAlpha (proc.apvts.getRawParameterValue ("output")->load() > 0.5f ? 0.35f : 1.0f);
    lowCut.setTooltip ("Removes the rumble below this frequency (keeps the sub for your kick)");
    highCut.setTooltip ("Removes the rumble above this frequency (keeps it out of your bass and synths)");

    setSize (canvasW, canvasH);
    setPage (proc.getPage());
    lastHits = proc.hitCount();
}

juce::RangedAudioParameter& KickView::param (const std::string& id)
{
    auto* p = proc.apvts.getParameter (id);
    jassert (p != nullptr);
    return *p;
}

// ------------------------------------------------------------------ behaviour
void KickView::setPage (int newPage)
{
    page = juce::jlimit (0, 1, newPage);
    proc.setPage (page);
    tabRumble.setToggleState (page == 0, juce::dontSendNotification);
    tabBlend.setToggleState (page == 1, juce::dontSendNotification);
    for (auto* c : rumblePage) c->setVisible (page == 0);
    for (auto* c : blendPage)  c->setVisible (page == 1);
    background = {};
    repaint();
}

void KickView::themeChanged() { background = {}; repaint(); }

void KickView::showToast (const juce::String& text)
{
    toast = text;
    toastUntil = juce::Time::getMillisecondCounter() + 2500;
    repaint (layout::statusArea);
}

void KickView::tick()
{
    meterLevel = std::max (proc.outputPeak.exchange (0.0f), meterLevel * 0.86f);
    meter.setLevel (meterLevel);
    if (page == 0)
    {
        miniScope.tick();
        for (auto& c : chains) c->strip.tick();
    }
    else
        bigScope.tick();

    const int idx = proc.getPresetIndex();
    if (idx != lastPresetShown) { lastPresetShown = idx; presetBar.repaint(); }

    const auto now = juce::Time::getMillisecondCounter();
    const auto hits = proc.hitCount();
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
static void placeKnob (Knob& k, int cx, int cy, int body, int width = 0)
{
    k.setBodySize (body);
    const int f = k.frame();
    const int w = std::max (width > 0 ? width : f, 96);
    k.setBounds (cx - w / 2, cy - f / 2, w, f + 34);
}

void KickView::resized()
{
    tabRumble.setBounds (420, 18, 98, 36);
    tabBlend.setBounds (526, 18, 84, 36);
    presetBar.setBounds (672, 18, 312, 36);
    meter.setBounds (748, 556, 234, 44);

    // rumble page
    style.setBounds (18, 90, 250, 52);
    generateBtn.setBounds (276, 92, 148, 48);
    undoBtn.setBounds (432, 92, 92, 48);
    miniScope.setBounds (540, 86, 442, 62);
    for (int i = 0; i < kc::numChains; ++i)
    {
        auto& c = *chains[(size_t) i];
        const int x0 = 18 + i * 327, y0 = 162;
        c.onSwitch.setBounds (x0 + 16, y0 + 18, 90, 32);
        c.solo.setBounds (x0 + 112, y0 + 18, 58, 32);
        c.lock.setBounds (x0 + 176, y0 + 18, 58, 32);
        c.roll.setBounds (x0 + 240, y0 + 18, 58, 32);
        c.strip.setBounds (x0 + 12, y0 + 60, 287, 56);
        placeKnob (c.space, x0 + 80, y0 + 172, 46);
        placeKnob (c.drive, x0 + 231, y0 + 172, 46);
        placeKnob (c.tone, x0 + 80, y0 + 298, 46);
        placeKnob (c.level, x0 + 231, y0 + 298, 46);
    }

    // blend page
    bigScope.setBounds (32, 116, 452, 228);
    placeKnob (punch, 584, 192, 56);
    placeKnob (rumble, 694, 192, 56);
    placeKnob (align, 806, 197, 46);
    placeKnob (clip, 914, 197, 46);
    flip.setBounds (866, 300, 96, 34);
    outBox.setBounds (532, 300, 316, 34);
    placeKnob (duck, 82, 452, 46);
    placeKnob (swell, 182, 452, 46);
    placeKnob (length, 282, 452, 46);
    rollBox.setBounds (352, 410, 280, 34);
    syncBox.setBounds (352, 474, 186, 34);
    placeKnob (lowCut, 750, 452, 46);
    placeKnob (highCut, 900, 452, 46);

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

    // ---- logo screen (click it to change theme)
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
            else { g.setColour (t.titleShadow); g.fillPath (p, juce::AffineTransform::translation (0.0f, 1.0f)); g.setColour (t.title); g.fillPath (p); }
        }
        g.setColour (t.ink2);
        g.setFont (juce::Font (skin.readout (13.0f)).withExtraKerningFactor (0.08f));
        g.drawText (juce::String::fromUTF8 ("\xe3\x82\xad\xe3\x83\x83\xe3\x82\xaf\xe3\x82\xb3\xe3\x83\xb3\xe3\x83\x88\xe3\x83\xad\xe3\x83\xbc\xe3\x83\xab"), // キックコントロール
                    juce::Rectangle<float> (t.kind == Theme::Kind::kawaii ? 88.0f : 86.0f, 50.0f, 150.0f, 17.0f), juce::Justification::centredLeft, false);
        g.setFont (skin.mono (8.5f, true, 0.14f));
        g.drawText ("KC-909 // RUMBLE LAB FX", juce::Rectangle<float> (232.0f, 53.0f, 180.0f, 12.0f), juce::Justification::centredLeft, false);
    }

    g.setColour (t.divider);
    g.fillRect (0.0f, 76.0f, (float) canvasW, 2.0f);
    if (! t.dividerHighlight.isTransparent()) { g.setColour (t.dividerHighlight); g.fillRect (0.0f, 78.0f, (float) canvasW, 1.0f); }

    auto caption = [&] (const juce::String& text, float x, float y, float w = 120.0f)
    {
        g.setColour (t.ink);
        g.setFont (skin.label (10.0f));
        g.drawText (text, juce::Rectangle<float> (x, y, w, 14.0f), juce::Justification::centredLeft, false);
    };
    auto body = [&] (const juce::String& text, juce::Rectangle<int> r, int lines)
    {
        g.setColour (t.ink2);
        g.setFont (t.roundedFont ? Skin::make (skin.fredoka, 12.5f, 0.02f) : skin.mono (10.5f, false, 0.02f));
        g.drawFittedText (text, r, juce::Justification::topLeft, lines, 1.0f);
    };

    if (page == 0)
    {
        for (int i = 0; i < kc::numChains; ++i)
            drawSection (g, layout::chainPanel (i), "CHAIN " + juce::String (i + 1), i == 0 ? "MAIN" : (i == 1 ? "LAYER" : "EXTRA"), skin);
    }
    else
    {
        drawSection (g, layout::scopePanel, "SCOPE", "KICK" + sep + "RUMBLE", skin);
        drawSection (g, layout::levelsPanel, "LEVELS", "YOUR KICK STAYS UNTOUCHED", skin);
        drawSection (g, layout::shapePanel, "SHAPE", "PER BEAT", skin);
        drawSection (g, layout::bandPanel, "BAND", "RUMBLE ONLY", skin);
        caption ("ROLL", 352.0f, 393.0f);
        caption ("SYNC", 352.0f, 457.0f);
        caption ("OUTPUT", 532.0f, 282.0f);
        body ("LENGTH empties the reverb before the next kick: no bleeding.", { 556, 470, 84, 62 }, 5);
    }

    // ---- footer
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
        for (int i = 0; i < 20; ++i) { if (i % 2 == 0) g.fillRect (x, 568.0f, (float) bars[i] * 1.3f, 20.0f); x += (float) bars[i] * 1.3f + 0.6f; }
        g.setColour (t.footText.withMultipliedAlpha (0.6f));
        g.setFont (skin.mono (8.0f, false, 0.1f));
        g.drawText ("SN 0909-0003", juce::Rectangle<float> (636.0f, 572.0f, 100.0f, 12.0f), juce::Justification::centredLeft, false);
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
        st (S::sparkle, 532.0f, 92.0f, -14.0f, 0.6f);
        st (S::mascot, 250.0f, 548.0f, -12.0f, 0.72f);
        st (S::heart, 990.0f, 300.0f, 10.0f, 0.75f);
        st (S::cherries, 660.0f, 548.0f, -10.0f, 0.7f);
    }
    else
    {
        st (S::mascot, 505.0f, 548.0f, -12.0f, 0.75f);
        st (S::heart, 656.0f, 366.0f, 10.0f, 0.7f);
        st (S::badge303, 975.0f, 300.0f, 8.0f, 0.8f);
        st (S::bow, 22.0f, 545.0f, 16.0f, 0.7f);
    }
}

void KickView::paintStatus (juce::Graphics& g)
{
    const auto& t = skin.theme;
    const float cy = 579.0f;
    const auto ledCol = t.kind == Theme::Kind::kawaii ? juce::Colours::white : t.phos;
    drawLed (g, { 18.0f, cy - 4.0f, 8.0f, 8.0f }, juce::Time::getMillisecondCounter() < hitLedUntil, t, ledCol);
    g.setColour (t.footText);
    g.setFont (skin.mono (10.5f, true, 0.12f));
    g.drawText ("HIT", juce::Rectangle<float> (34.0f, cy - 8.0f, 40.0f, 16.0f), juce::Justification::centredLeft, false);

    juce::String status = toast;
    if (status.isEmpty())
    {
        const bool beatSync = proc.apvts.getRawParameterValue ("sync")->load() > 0.5f;
        status = juce::String (beatSync ? "SYNC: BEAT GRID" : "SYNC: KICK HITS") + sep + juce::String (juce::roundToInt (proc.getTempo())) + " BPM"
               + (proc.hasHostTempo() ? juce::String() : juce::String (" (NO HOST)"));
        if (proc.apvts.getRawParameterValue ("output")->load() > 0.5f) status += sep + "RUMBLE ONLY";
    }
    g.setColour (t.footText.withMultipliedAlpha (toast.isNotEmpty() ? 1.0f : 0.7f));
    g.setFont (skin.mono (10.5f, false, 0.12f));
    g.drawFittedText (status, juce::Rectangle<float> (70.0f, cy - 8.0f, 480.0f, 16.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
}

// ------------------------------------------------------------------ editor
KickEditor::KickEditor (KickProcessor& p)
    : AudioProcessorEditor (p), proc (p), view (p, skin)
{
    skin.loadFonts();
    view.onThemeToggle = [this] { proc.setTheme ((proc.getTheme() + 1) % 3); applyTheme(); };
    applyTheme();
    addAndMakeVisible (view);
    setResizable (true, true);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) KickView::canvasW / (double) KickView::canvasH);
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
