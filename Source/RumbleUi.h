// Kick Control v0.3 — scope (kick and rumble in two colours), module strip, style selector.
#pragma once

#include "Ui.h"
#include "PluginProcessor.h"

namespace kc::ui
{

// the rumble's colour on the scope: clearly different from the kick's phosphor colour in every theme
inline juce::Colour rumbleColour (const Theme& t)
{
    switch (t.kind)
    {
        case Theme::Kind::matrix: return juce::Colour (0xffffc23d);   // amber on green
        case Theme::Kind::kawaii: return juce::Colour (0xff6fd8ff);   // sky blue on pink
        default:                  return juce::Colour (0xffff4fd2);   // magenta on green
    }
}

// ============================================================ scope
// One beat from the last hit. Live while audio plays; when it stops, a preview of the current
// settings on your last kick (or a reference kick before any audio came in).
class RumbleScope : public juce::Component
{
public:
    RumbleScope (const Skin& s, KickProcessor& p, bool miniView) : skin (s), proc (p), mini (miniView) {}

    void tick()
    {
        const auto& f = proc.getScopeFrame();
        const auto src = proc.getScopeSource();
        const bool ro = rumbleOnly();
        if (ro != shownRumbleOnly) { shownRumbleOnly = ro; repaint(); }
        if (f.serial != shownSerial || f.length != shownLength || src != shownSource || f.input.data() != shownData)
        {
            shownSerial = f.serial; shownLength = f.length; shownSource = src; shownData = f.input.data();
            analyse();
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = skin.theme;
        auto outer = getLocalBounds().toFloat();
        const float pad = mini ? 6.0f : 12.0f;

        // bezel
        {
            juce::ColourGradient bez (t.bezelTop, 0, outer.getY(), t.bezelBottom, 0, outer.getBottom(), false);
            bez.addColour (0.35, t.bezelMid);
            if (t.kind == Theme::Kind::kawaii) { g.setColour (juce::Colour (0xfff2a6c8)); g.fillRoundedRectangle (outer.translated (0, 3), t.bezelRadius); }
            g.setGradientFill (bez);
            g.fillRoundedRectangle (outer, mini ? 8.0f : t.bezelRadius);
            if (! mini)
                for (auto [x, y, top] : { std::tuple { 7.0f, 7.0f, true }, { outer.getRight() - 7.0f, 7.0f, true },
                                          { 7.0f, outer.getBottom() - 7.0f, false }, { outer.getRight() - 7.0f, outer.getBottom() - 7.0f, false } })
                {
                    g.setColour (top ? t.screwTop : t.screwBottom);
                    g.fillEllipse (x - 3, y - 3, 6, 6);
                }
        }

        auto box = outer.reduced (pad);
        const float W = box.getWidth(), H = box.getHeight();
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clipPath; clipPath.addRoundedRectangle (box, mini ? 4.0f : 8.0f);
        g.reduceClipRegion (clipPath);
        g.setOrigin (box.getPosition().toInt());
        g.setColour (t.screen);
        g.fillRect (0.0f, 0.0f, W, H);

        // grid: quarters of the beat
        g.setColour (t.grid);
        for (int i = 1; i < 4; ++i) g.fillRect ((float) i * W / 4.0f, 0.0f, 1.0f, H);
        if (! mini) for (int j = 1; j < 4; ++j) g.fillRect (0.0f, (float) j * H / 4.0f, W, 1.0f);

        const auto rc = rumbleColour (t);
        const float mid = mini ? H * 0.55f : H * 0.58f, amp = mini ? H * 0.42f : H * 0.36f;
        const float scale = displayScale();

        if (! punchCols.empty())
        {
            const int n = (int) punchCols.size();
            auto band = [&] (const std::vector<std::pair<float, float>>& cols)
            {
                juce::Path p;
                for (int i = 0; i < n; ++i)
                {
                    const float x = W * (float) i / (float) (n - 1), y = mid - juce::jlimit (-1.2f, 1.2f, cols[(size_t) i].second * scale) * amp;
                    if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                }
                for (int i = n; i-- > 0;)
                    p.lineTo (W * (float) i / (float) (n - 1), mid - juce::jlimit (-1.2f, 1.2f, cols[(size_t) i].first * scale) * amp);
                p.closeSubPath();
                return p;
            };

            // shape (dashed, top area)
            if (! mini && ! gainCols.empty())
            {
                juce::Path s;
                for (int i = 0; i < n; ++i)
                {
                    const float x = W * (float) i / (float) (n - 1), y = 10.0f + (1.0f - gainCols[(size_t) i]) * H * 0.22f;
                    if (i == 0) s.startNewSubPath (x, y); else s.lineTo (x, y);
                }
                juce::Path dashed;
                const float dashes[] = { 4.0f, 3.0f };
                juce::PathStrokeType (1.0f).createDashedStroke (dashed, s, dashes, 2);
                g.setColour (t.phos2.withAlpha (0.7f));
                g.fillPath (dashed);
            }

            // kick, then rumble on top
            const auto kickBand = band (punchCols), rumbleBand = band (rumbleCols);
            const float kickA = rumbleOnly() ? 0.35f : 1.0f;   // RUMBLE ONLY: the kick is drawn faintly, for reference
            g.setColour (t.phos.withAlpha (0.18f * kickA)); g.fillPath (kickBand);
            glowStroke (g, kickBand, t.phos.withAlpha (kickA), 1.0f, (mini ? 0.4f : 0.7f) * kickA);
            g.setColour (rc.withAlpha (0.55f)); g.fillPath (rumbleBand);
            glowStroke (g, rumbleBand, rc, 0.9f, mini ? 0.3f : 0.6f);

            // where the rumble starts and stops
            if (rumbleStart >= 0)
            {
                const float xs = W * (float) rumbleStart / (float) (n - 1), xe = W * (float) rumbleEnd / (float) (n - 1);
                const float dashes[] = { 3.0f, 3.0f };
                for (float x : { xs, xe })
                {
                    juce::Path l, d; l.startNewSubPath (x, 0.0f); l.lineTo (x, H);
                    juce::PathStrokeType (1.0f).createDashedStroke (d, l, dashes, 2);
                    g.setColour (rc.withAlpha (0.9f)); g.fillPath (d);
                }
                if (! mini)
                {
                    g.setFont (skin.readout (11.0f));
                    g.setColour (rc);
                    g.drawText ("IN " + juce::String (juce::roundToInt (startMs)) + " MS", juce::Rectangle<float> (xs + 4.0f, H - 34.0f, 90.0f, 12.0f), juce::Justification::centredLeft, false);
                    g.drawText ("ENDS " + juce::String (juce::roundToInt (endPct)) + "%", juce::Rectangle<float> (xe - 94.0f, H - 34.0f, 90.0f, 12.0f), juce::Justification::centredRight, false);
                }
            }
        }

        // labels
        auto lab = [&] (const juce::String& s, float x, float y, juce::Justification j, juce::Colour c, float h)
        {
            g.setFont (skin.readout (h));
            g.setColour (c.withAlpha (0.9f));
            g.drawText (s, juce::Rectangle<float> (j == juce::Justification::centredRight ? x - 240.0f : x, y - 10.0f, 240.0f, 14.0f), j, false);
        };
        const float lh = mini ? 10.0f : 11.0f;
        if (punchCols.empty())
            lab (mini ? "WAITING FOR A KICK" : "PLAY YOUR KICK THROUGH THE PLUGIN", W * 0.5f - 120.0f, H * 0.5f, juce::Justification::centred, t.phos, lh);
        else
        {
            const juce::String kickTxt = rumbleOnly() ? juce::String ("KICK: NOT SENT") : "KICK " + dbText (kickPeakDb), rumbleTxt = "RUMBLE " + dbText (rumblePeakDb);
            lab (kickTxt, 6.0f, mini ? 11.0f : 14.0f, juce::Justification::centredLeft, t.phos, lh);
            lab (rumbleTxt, mini ? 110.0f : 6.0f, mini ? 11.0f : 28.0f, juce::Justification::centredLeft, rc, lh);
            lab (sourceText(), W - 6.0f, mini ? 11.0f : 14.0f, juce::Justification::centredRight, t.phos, lh);
            if (! mini)
            {
                if ((rumbleOnly() ? rumblePeakDb : std::max (kickPeakDb, sumPeakDb)) > -0.1f) lab ("OVER 0 DB: LOWER PUNCH OR USE CLIP", W - 6.0f, 28.0f, juce::Justification::centredRight, t.ghostA, lh);
                lab ("HIT", 6.0f, H - 8.0f, juce::Justification::centredLeft, t.phos, lh);
                lab ("1/2", W * 0.5f - 10.0f, H - 8.0f, juce::Justification::centredLeft, t.phos, lh);
                lab ("NEXT BEAT", W - 6.0f, H - 8.0f, juce::Justification::centredRight, t.phos, lh);
                lab ("SHAPE", W * 0.25f + 4.0f, 14.0f, juce::Justification::centredLeft, t.phos2, lh);
            }
        }

        // glass + scanlines
        g.setColour (t.glare);
        g.fillEllipse (W * 0.22f - W * 0.45f, -10.0f - H * 0.3f, W * 0.9f, H * 0.6f);
        g.setColour (juce::Colours::black.withAlpha (t.kind == Theme::Kind::kawaii ? 0.2f : 0.3f));
        for (float y = 0.0f; y < H; y += 3.0f) g.fillRect (0.0f, y, W, 1.0f);
    }

private:
    bool rumbleOnly() const { return proc.apvts.getRawParameterValue ("output")->load() > 0.5f; }
    static juce::String dbText (float db) { return db <= -59.0f ? juce::String ("-INF") : juce::String (db, 1) + " DB"; }

    juce::String sourceText() const
    {
        const juce::String bpm = juce::String (juce::roundToInt (proc.getTempo())) + " BPM";
        switch (shownSource)
        {
            case KickProcessor::ScopeSource::live:              return "LIVE  " + bpm;
            case KickProcessor::ScopeSource::previewYourKick:   return mini ? "PREVIEW" : "PREVIEW: YOUR LAST KICK  " + bpm;
            case KickProcessor::ScopeSource::previewReference:  return mini ? "PREVIEW" : "PREVIEW: TEST KICK  " + bpm;
            case KickProcessor::ScopeSource::none:              break;
        }
        return {};
    }

    // both curves share one scale so their sizes compare honestly; quiet kicks are scaled up to fill the screen
    float displayScale() const { return maxAbs > 1.0e-4f ? std::min (8.0f, 1.0f / std::max (0.25f, maxAbs)) : 1.0f; }

    void analyse()
    {
        const auto& f = proc.getScopeFrame();
        punchCols.clear(); rumbleCols.clear(); gainCols.clear();
        rumbleStart = rumbleEnd = -1;
        if (f.length < 16) return;
        const int n = std::max (40, (int) getWidth() - (mini ? 12 : 24));
        punchCols.assign ((size_t) n, { 0.0f, 0.0f });
        rumbleCols.assign ((size_t) n, { 0.0f, 0.0f });
        gainCols.assign ((size_t) n, 1.0f);
        std::vector<int> counts ((size_t) n, 0);
        const int len = f.length;
        float kp = 0, rp = 0, sp = 0;
        for (int i = 0; i < len; ++i)
        {
            const auto c = (size_t) std::min (n - 1, (int) ((juce::int64) i * n / len));
            const float k = f.punch[(size_t) i], r = f.rumble[(size_t) i];
            punchCols[c].first = std::min (punchCols[c].first, k); punchCols[c].second = std::max (punchCols[c].second, k);
            rumbleCols[c].first = std::min (rumbleCols[c].first, r); rumbleCols[c].second = std::max (rumbleCols[c].second, r);
            gainCols[c] = counts[c] == 0 ? f.gain[(size_t) i] : std::min (gainCols[c], f.gain[(size_t) i]);
            ++counts[c];
            kp = std::max (kp, std::abs (k)); rp = std::max (rp, std::abs (r)); sp = std::max (sp, std::abs (k + r));
        }
        kickPeakDb = kc::gainToDb (kp); rumblePeakDb = kc::gainToDb (rp); sumPeakDb = kc::gainToDb (sp);
        maxAbs = std::max (kp, rp);
        if (rp > 1.0e-4f)
        {
            for (int c = 0; c < n; ++c)
                if (std::max (std::abs (rumbleCols[(size_t) c].first), rumbleCols[(size_t) c].second) > rp * 0.1f)
                {
                    if (rumbleStart < 0) rumbleStart = c;
                    rumbleEnd = c;
                }
            const float beatMs = (float) (f.beatSamples / f.sampleRate * 1000.0);
            startMs = beatMs * (float) rumbleStart / (float) n;
            endPct = 100.0f * (float) (rumbleEnd + 1) / (float) n;
        }
    }

    const Skin& skin;
    KickProcessor& proc;
    bool mini;
    uint32_t shownSerial = 0;
    int shownLength = -1;
    const float* shownData = nullptr;
    bool shownRumbleOnly = false;
    KickProcessor::ScopeSource shownSource = KickProcessor::ScopeSource::none;
    std::vector<std::pair<float, float>> punchCols, rumbleCols;
    std::vector<float> gainCols;
    float kickPeakDb = -60, rumblePeakDb = -60, sumPeakDb = -60, maxAbs = 0, startMs = 0, endPct = 0;
    int rumbleStart = -1, rumbleEnd = -1;
};

// ============================================================ module strip: the chain's 4 modules in order
// Click a block to switch it on/off. Drag a block onto another to swap them.
class ModuleStrip : public juce::Component, public juce::SettableTooltipClient
{
public:
    ModuleStrip (const Skin& s, KickProcessor& p, int chainIndex) : skin (s), proc (p), chain (chainIndex)
    {
        setTooltip ("The chain, left to right. Click a block to switch it on or off. Drag a block onto another to swap them");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    // ~30x per second: repaint when anything shown changed
    void tick()
    {
        const auto v = proc.getValues();
        std::array<float, kc::numChainParams> now {};
        for (int i = 0; i < kc::numChainParams; ++i) now[(size_t) i] = v[(size_t) kc::chainParamIndex (chain, i)];
        if (now != shown) { shown = now; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = skin.theme;
        const auto order = kc::orderFromIndex (juce::roundToInt (shown[kc::cOrder]));
        for (int slot = 0; slot < 4; ++slot)
        {
            const int m = order[(size_t) slot];
            auto r = blockBounds (slot);
            if (dragging && slot == dragFrom) r = r.translated (dragOffset, -2.0f);
            const bool on = moduleOn (m);
            drawKey (g, r.withTrimmedBottom (3.0f), on, false, t);
            const auto ink = on ? t.keyOnText : t.keyText;
            drawLed (g, juce::Rectangle<float> (r.getX() + 6.0f, r.getY() + 7.0f, 7.0f, 7.0f), on, t);
            g.setColour (ink);
            g.setFont (skin.label (9.5f, 0.1f));
            g.drawText (moduleName (m), r.withTrimmedLeft (14.0f).withHeight (21.0f), juce::Justification::centredLeft, false);
            g.setFont (skin.readout (11.0f));
            g.setColour (ink.withAlpha (on ? 0.95f : 0.5f));
            g.drawText (moduleDetail (m), r.withTrimmedTop (21.0f).withTrimmedBottom (6.0f), juce::Justification::centred, false);
            if (slot < 3)
            {
                g.setColour (t.ink2.withAlpha (0.7f));
                g.setFont (skin.label (12.0f));
                g.drawText (">", juce::Rectangle<float> (r.getRight(), r.getY(), gap, r.getHeight()), juce::Justification::centred, false);
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override { dragFrom = slotAt (e.position.x); dragOffset = 0.0f; dragging = false; }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragFrom < 0) return;
        dragOffset = (float) e.getDistanceFromDragStartX();
        dragging = std::abs (dragOffset) > 6.0f;
        repaint();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragFrom < 0) return;
        auto order = kc::orderFromIndex (juce::roundToInt (shown[kc::cOrder]));
        if (dragging)
        {
            const int to = slotAt (e.position.x);
            if (to >= 0 && to != dragFrom)
            {
                std::swap (order[(size_t) dragFrom], order[(size_t) to]);
                set (kc::cOrder, (float) kc::indexFromOrder (order));
            }
        }
        else
        {
            const int m = order[(size_t) dragFrom];
            static const int onParam[] = { kc::cSpaceOn, kc::cEchoOn, kc::cDriveOn, kc::cFilterOn };
            set (onParam[m], moduleOn (m) ? 0.0f : 1.0f);
        }
        dragging = false; dragFrom = -1; dragOffset = 0.0f;
        repaint();
    }

private:
    static constexpr float gap = 12.0f;

    juce::Rectangle<float> blockBounds (int slot) const
    {
        const float w = ((float) getWidth() - gap * 3.0f) / 4.0f;
        return { (w + gap) * (float) slot, 0.0f, w, (float) getHeight() };
    }

    int slotAt (float x) const
    {
        for (int s = 0; s < 4; ++s) if (x >= blockBounds (s).getX() - gap * 0.5f && x < blockBounds (s).getRight() + gap * 0.5f) return s;
        return x < 0 ? 0 : 3;
    }

    bool moduleOn (int m) const
    {
        static const int onParam[] = { kc::cSpaceOn, kc::cEchoOn, kc::cDriveOn, kc::cFilterOn };
        return shown[(size_t) onParam[m]] > 0.5f;
    }

    static juce::String moduleName (int m)
    {
        static const char* names[] = { "SPACE", "ECHO", "DRIVE", "FILTER" };
        return names[m];
    }

    juce::String moduleDetail (int m) const
    {
        const auto& d = kc::paramDefs();
        auto choice = [&] (int local) { const auto& def = d[(size_t) kc::chainParamIndex (chain, local)];
            return juce::String (def.choices[(size_t) juce::jlimit (0, (int) def.choices.size() - 1, juce::roundToInt (shown[(size_t) local]))]); };
        switch (m)
        {
            case kc::modSpace:  return juce::String (0.3f * std::pow (20.0f, shown[kc::cSpace]), 1) + "S";
            case kc::modEcho:   return choice (kc::cEchoDiv);
            case kc::modDrive:  return choice (kc::cDriveType);
            case kc::modFilter: return choice (kc::cFilterType) + " " + juce::String (juce::roundToInt (shown[kc::cTone]));
            default: return {};
        }
    }

    void set (int local, float value)
    {
        if (auto* p = proc.apvts.getParameter (kc::paramDefs()[(size_t) kc::chainParamIndex (chain, local)].id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
    }

    const Skin& skin;
    KickProcessor& proc;
    int chain;
    std::array<float, kc::numChainParams> shown {};
    int dragFrom = -1;
    float dragOffset = 0.0f;
    bool dragging = false;
};

// ============================================================ style selector: < PEAK TIME >
class StyleSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    StyleSelector (const Skin& s, juce::RangedAudioParameter& p)
        : skin (s), param (p), attachment (p, [this] (float) { repaint(); })
    {
        attachment.sendInitialUpdate();
        setTooltip ("The style GENERATE and ROLL use. Arrows step through styles, click the name for the list");
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = skin.theme;
        auto r = getLocalBounds().toFloat().reduced (4.5f);
        g.setColour (t.screenRing); g.drawRoundedRectangle (r.expanded (4.0f), 9.0f, 1.0f);
        g.setColour (t.bezelMid);   g.fillRoundedRectangle (r.expanded (3.0f), 8.5f);
        g.setColour (t.readoutBg);  g.fillRoundedRectangle (r, 6.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        g.setColour (t.phos.withAlpha (0.55f));
        g.setFont (skin.readout (10.0f));
        g.drawText ("STYLE", r.withTrimmedLeft (30.0f).withHeight (16.0f).translated (0.0f, 3.0f), juce::Justification::centredLeft, false);
        g.setColour (t.phos);
        g.setFont (skin.readout (17.0f));
        g.drawText (kc::styleNames[current()], r.withTrimmedLeft (30.0f).withTrimmedRight (28.0f).withTrimmedTop (12.0f), juce::Justification::centredLeft, true);
        juce::Path l, rr;
        const float cy = r.getCentreY();
        l.addTriangle (r.getX() + 18, cy - 6, r.getX() + 18, cy + 6, r.getX() + 10, cy);
        rr.addTriangle (r.getRight() - 18, cy - 6, r.getRight() - 18, cy + 6, r.getRight() - 10, cy);
        g.setColour (t.phos.withAlpha (0.8f));
        g.fillPath (l); g.fillPath (rr);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.position.x < 28.0f)                          step (-1);
        else if (e.position.x > (float) getWidth() - 28.0f) step (1);
        else
        {
            juce::PopupMenu m;
            for (int i = 0; i < kc::numStyles; ++i) m.addItem (i + 1, kc::styleNames[i], true, i == current());
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                             [safe = juce::Component::SafePointer<StyleSelector> (this)] (int r) { if (safe != nullptr && r > 0) safe->setStyle (r - 1); });
        }
    }

    std::function<void()> onChange;

private:
    int current() const { return juce::jlimit (0, kc::numStyles - 1, juce::roundToInt (param.convertFrom0to1 (param.getValue()))); }
    void step (int d) { setStyle ((current() + d + kc::numStyles) % kc::numStyles); }
    void setStyle (int s) { attachment.setValueAsCompleteGesture ((float) s); if (onChange) onChange(); }

    const Skin& skin;
    juce::RangedAudioParameter& param;
    juce::ParameterAttachment attachment;
};

} // namespace kc::ui
