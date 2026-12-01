// Kick Control — the kick scope (CRT screen that draws the current kick) and the sample slot.
#pragma once

#include "Ui.h"
#include "PluginProcessor.h"

namespace kc::ui
{

// ============================================================ kick scope
// Renders the current sound offline (same engine as the plugin, at a low sample rate) whenever a
// knob, the sample or the tempo changes, and draws it like Squelch's filter screen.
// KICK page:   CH1 = one kick as it leaves the plugin (no rumble), CH2 = the body's pitch drop
// RUMBLE page: CH1 = two beats of the output (kick + rumble, as the OUTPUT mode says),
//              CH2 = the rumble on its own
// A beam sweeps across while a hit is playing.
class KickScope : public juce::Component
{
public:
    KickScope (const Skin& s, KickProcessor& p, bool rumbleView = false) : skin (s), proc (p), rumble (rumbleView) {}

    // ~30x per second from the editor
    void tick()
    {
        std::array<float, numSoundParams + numSettingParams + 1> now {};
        for (int i = 0; i < numSoundParams; ++i)
            if (auto* v = proc.apvts.getRawParameterValue (soundParamIds[i])) now[(size_t) i] = v->load();
        for (int i = 0; i < numSettingParams; ++i)
            if (auto* v = proc.apvts.getRawParameterValue (settingParamIds[i])) now[(size_t) (numSoundParams + i)] = v->load();
        now.back() = std::round (proc.hostTempo.load() * 10.0f) / 10.0f;
        const auto smp = proc.getSample();
        if (now != shown || smp.get() != shownSample || cols.empty())
        {
            shown = now;
            shownSample = smp.get();
            render (smp);
            repaint();
        }
        const int ph = proc.playheadSamples.load();
        if (ph != lastPlayhead) { lastPlayhead = ph; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = skin.theme;
        auto outer = getLocalBounds().toFloat();

        // bezel (same as Squelch's screen)
        {
            juce::ColourGradient bez (t.bezelTop, 0, outer.getY(), t.bezelBottom, 0, outer.getBottom(), false);
            bez.addColour (0.35, t.bezelMid);
            g.setColour (juce::Colours::black.withAlpha (t.kind == Theme::Kind::kawaii ? 0.0f : 0.35f));
            g.fillRoundedRectangle (outer.translated (0, 4).expanded (1), t.bezelRadius);
            if (t.kind == Theme::Kind::kawaii) { g.setColour (juce::Colour (0xfff2a6c8)); g.fillRoundedRectangle (outer.translated (0, 3), t.bezelRadius); }
            g.setGradientFill (bez);
            g.fillRoundedRectangle (outer, t.bezelRadius);
            g.setColour (t.bezelHighlight);
            g.drawLine (outer.getX() + t.bezelRadius, outer.getY() + 1, outer.getRight() - t.bezelRadius, outer.getY() + 1, 1.0f);
            for (auto [x, y, top] : { std::tuple { 7.0f, 7.0f, true }, { outer.getRight() - 7.0f, 7.0f, true },
                                      { 7.0f, outer.getBottom() - 7.0f, false }, { outer.getRight() - 7.0f, outer.getBottom() - 7.0f, false } })
            {
                g.setColour (top ? t.screwTop : t.screwBottom);
                g.fillEllipse (x - 3, y - 3, 6, 6);
            }
        }

        auto box = outer.reduced (12.0f);
        const float W = box.getWidth(), H = box.getHeight();
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip; clip.addRoundedRectangle (box, 8.0f);
        g.reduceClipRegion (clip);
        g.setOrigin (box.getPosition().toInt());
        g.setColour (t.screen);
        g.fillRect (0.0f, 0.0f, W, H);

        // graticule
        g.setColour (t.grid);
        for (int i = 1; i < 10; ++i) g.fillRect ((float) i * W / 10.0f, 0.0f, 1.0f, H);
        for (int j = 1; j < 6; ++j)  g.fillRect (0.0f, (float) j * H / 6.0f, W, 1.0f);
        g.setColour (t.gridTick);
        for (int i = 0; i < 50; ++i) g.fillRect ((float) i * W / 50.0f, H * 0.5f - 3.0f, 1.0f, 6.0f);

        // the mascot, faint, behind the beam
        drawGlitchSmiley (g, { W * 0.82f, H * 0.5f + 8.0f }, 30.0f, t, 1.6f, 0.25f);

        const float mid = H * 0.56f, amp = H * 0.40f;

        // RUMBLE view: beat lines, and CH2 = the rumble alone, drawn faint underneath
        if (rumble)
        {
            g.setColour (t.phos2.withAlpha (0.35f));
            g.fillRect (W * 0.5f - 0.5f, 0.0f, 1.0f, H);
            if (! rumbleCols.empty())
            {
                juce::Path rb;
                const float n = (float) rumbleCols.size();
                for (size_t i = 0; i < rumbleCols.size(); ++i)
                {
                    const float x = W * (float) i / (n - 1.0f), y = mid - juce::jlimit (-1.0f, 1.0f, rumbleCols[i].second) * amp;
                    if (i == 0) rb.startNewSubPath (x, y); else rb.lineTo (x, y);
                }
                for (size_t i = rumbleCols.size(); i-- > 0;)
                    rb.lineTo (W * (float) i / (n - 1.0f), mid - juce::jlimit (-1.0f, 1.0f, rumbleCols[i].first) * amp);
                rb.closeSubPath();
                g.setColour (t.phos2.withAlpha (0.18f));
                g.fillPath (rb);
                glowStroke (g, rb, t.phos2.withAlpha (0.6f), 0.9f, 0.5f);
            }
        }

        // CH2: pitch drop on a log scale (20 Hz at the bottom .. 2 kHz at the top)
        if (! rumble && ! pitch.empty())
        {
            juce::Path p;
            for (size_t i = 0; i < pitch.size(); ++i)
            {
                const float x = W * (float) i / (float) (pitch.size() - 1);
                const float y = H * (1.0f - std::log (std::max (20.0f, pitch[i]) / 20.0f) / std::log (100.0f));
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            glowStroke (g, p, t.phos2.withAlpha (0.55f), 1.2f, 0.6f);
        }

        // CH1: the kick, drawn as a min/max band per column
        if (! cols.empty())
        {
            juce::Path band;
            const float n = (float) cols.size();
            for (size_t i = 0; i < cols.size(); ++i)
            {
                const float x = W * (float) i / (n - 1.0f);
                const float y = mid - juce::jlimit (-1.0f, 1.0f, cols[i].second) * amp;
                if (i == 0) band.startNewSubPath (x, y); else band.lineTo (x, y);
            }
            for (size_t i = cols.size(); i-- > 0;)
            {
                const float x = W * (float) i / (n - 1.0f);
                band.lineTo (x, mid - juce::jlimit (-1.0f, 1.0f, cols[i].first) * amp);
            }
            band.closeSubPath();
            g.setColour (t.phos.withAlpha (0.22f));
            g.fillPath (band);
            glowStroke (g, band, t.phos, 1.1f, 0.8f);
        }

        // beam while a hit plays
        const int ph = lastPlayhead;
        if (ph >= 0 && windowMs > 0.0f)
        {
            const float ms = (float) ph * 1000.0f / (float) proc.currentSampleRate.load();
            if (ms < windowMs)
            {
                const float x = W * ms / windowMs;
                g.setColour (t.phos.withAlpha (0.15f)); g.fillRect (x - 5.0f, 0.0f, 10.0f, H);
                g.setColour (t.phos.withAlpha (0.8f));  g.fillRect (x - 0.75f, 0.0f, 1.5f, H);
            }
        }

        // labels
        g.setFont (skin.readout (11.0f));
        auto lab = [&] (const juce::String& s, float x, float y, juce::Justification j, juce::Colour c)
        {
            g.setColour (c.withAlpha (0.85f));
            g.drawText (s, juce::Rectangle<float> (j == juce::Justification::centredRight ? x - 160.0f : x, y - 10.0f, 160.0f, 14.0f), j, false);
        };
        lab (rumble ? "CH1 OUT" : "CH1 KICK", 8.0f, 14.0f, juce::Justification::centredLeft, t.phos);
        lab (rumble ? "CH2 RUMBLE" : "CH2 PITCH", 8.0f, 28.0f, juce::Justification::centredLeft, t.phos2);
        lab (rumble ? tempoText : tuneText, W - 8.0f, 14.0f, juce::Justification::centredRight, t.phos);
        lab (peakText, W - 8.0f, 28.0f, juce::Justification::centredRight, peakDb > -0.5f ? t.ghostA : t.phos);
        if (rumble)
        {
            lab ("BEAT 1", 8.0f, H - 8.0f, juce::Justification::centredLeft, t.phos);
            lab ("BEAT 2", W * 0.5f + 6.0f, H - 8.0f, juce::Justification::centredLeft, t.phos);
            lab (lengthText, W - 8.0f, H - 8.0f, juce::Justification::centredRight, t.phos);
        }
        else
        {
            lab ("0 ms", 8.0f, H - 8.0f, juce::Justification::centredLeft, t.phos);
            lab (juce::String (juce::roundToInt (windowMs)) + " ms", W - 8.0f, H - 8.0f, juce::Justification::centredRight, t.phos);
        }

        // glass + scanlines
        g.setColour (t.glare);
        g.fillEllipse (W * 0.22f - W * 0.45f, -10.0f - 46.0f, W * 0.9f, 92.0f);
        {
            juce::Path streak; streak.startNewSubPath (W * 0.04f, 10.0f); streak.quadraticTo (W * 0.5f, 2.0f, W * 0.96f, 12.0f);
            g.setColour (t.glareLine.withMultipliedAlpha (0.12f)); g.strokePath (streak, juce::PathStrokeType (7.0f));
            g.setColour (t.glareLine.withMultipliedAlpha (0.25f)); g.strokePath (streak, juce::PathStrokeType (3.0f));
            juce::Path bandG; bandG.startNewSubPath (W * 0.62f, H); bandG.lineTo (W * 0.78f, 0.0f);
            g.setColour (t.glare.withMultipliedAlpha (0.5f)); g.strokePath (bandG, juce::PathStrokeType (26.0f));
        }
        g.setColour (juce::Colours::black.withAlpha (t.kind == Theme::Kind::kawaii ? 0.25f : 0.35f));
        for (float y = 0.0f; y < H; y += 3.0f) g.fillRect (0.0f, y, W, 1.0f);
    }

private:
    // min/max per screen column of one render
    static std::vector<std::pair<float, float>> columns (const std::vector<float>& x, int numCols, float& peak)
    {
        std::vector<std::pair<float, float>> c ((size_t) numCols, { 0.0f, 0.0f });
        const int len = (int) x.size();
        for (int i = 0; i < len; ++i)
        {
            auto& col = c[(size_t) std::min (numCols - 1, (int) ((juce::int64) i * numCols / std::max (1, len)))];
            col.first = std::min (col.first, x[(size_t) i]);
            col.second = std::max (col.second, x[(size_t) i]);
            peak = std::max (peak, std::abs (x[(size_t) i]));
        }
        return c;
    }

    void render (const SamplePtr& smp)
    {
        KickParams p;
        for (int i = 0; i < numSoundParams; ++i) applyParam (p, soundParamIds[i], shown[(size_t) i]);
        for (int i = 0; i < numSettingParams; ++i) applyParam (p, settingParamIds[i], shown[(size_t) (numSoundParams + i)]);

        const int sr = 22050;
        const int numCols = std::max (60, getWidth() - 24);
        const float hostBpm = shown.back();
        const float bpm = hostBpm > 0.0f ? hostBpm : 130.0f;
        float peak = 0.0f;

        // runs the engine: hits at the given times (samples), note-offs after noteLen samples
        auto run = [&] (const KickParams& q, int len, const std::vector<int>& hitsAt, int noteLen)
        {
            KickEngine e;
            e.prepare (sr);
            e.setParams (q);
            e.setSample (smp);
            e.setTempo (bpm);
            std::vector<float> out ((size_t) len);
            for (int i = -KickEngine::latency; i < len; ++i)
            {
                for (int h : hitsAt) { if (i + KickEngine::latency == h) e.noteOn (60); if (i + KickEngine::latency == h + noteLen) e.noteOff (60); }
                const float v = e.processSample();
                if (i >= 0) out[(size_t) i] = v;
            }
            return out;
        };

        if (! rumble)
        {
            // one kick, no rumble: hold + decay (+ a little), 100 ms .. 2.1 s
            p.rmbOn = false; p.outMode = 0;
            windowMs = juce::jlimit (100.0f, 2100.0f, p.hold + p.decay * 0.9f + 20.0f);
            if (smp != nullptr && p.sampleLevel > 0.0f)
                windowMs = juce::jlimit (100.0f, 2100.0f, std::max (windowMs, std::min (p.hold + p.decay, (float) (smp->data.size() / smp->sampleRate * 1000.0))));
            const int len = (int) (windowMs * 0.001f * (float) sr);
            cols = columns (run (p, len, { 0 }, len + 10), numCols, peak);
            rumbleCols.clear();

            pitch.resize ((size_t) numCols);
            const float endHz = midiToHz (p.tune);
            for (int i = 0; i < numCols; ++i)
            {
                const float ms = windowMs * (float) i / (float) (numCols - 1);
                pitch[(size_t) i] = p.synthLevel > 0.0f ? endHz * std::pow (2.0f, p.pitchAmt * std::exp (-ms / std::max (0.5f, p.pitchTime)) / 12.0f) : 0.0f;
            }
            static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            const int note = juce::roundToInt (p.tune);
            tuneText = "TUNE " + juce::String (names[note % 12]) + juce::String (note / 12) + " " + juce::String (endHz, 1) + " HZ";
        }
        else
        {
            // two beats at the project tempo; in NOTE mode the notes are drawn as 1/8 notes
            const int beat = (int) ((float) sr * 60.0f / bpm);
            windowMs = 2.0f * 60000.0f / bpm;
            const int noteLen = p.rmbLength == 0 ? beat / 2 : beat - 10;
            cols = columns (run (p, beat * 2, { 0, beat }, noteLen), numCols, peak);
            auto onlyRumble = p; onlyRumble.outMode = 2;
            float rPeak = 0.0f;
            rumbleCols = p.rmbOn ? columns (run (onlyRumble, beat * 2, { 0, beat }, noteLen), numCols, rPeak) : std::vector<std::pair<float, float>> {};
            pitch.clear();
            tempoText = juce::String (juce::roundToInt (bpm)) + (hostBpm > 0.0f ? " BPM (HOST)" : " BPM (NO HOST)");
            static const char* lengths[] = { "NOTE: SHOWN AS 1/8 NOTES", "AUTO: CUT AT EACH BEAT", "FREE: REVERB DECIDES" };
            lengthText = p.rmbOn ? juce::String (lengths[juce::jlimit (0, 2, p.rmbLength)]) : juce::String ("RUMBLE IS OFF");
        }

        peakDb = juce::Decibels::gainToDecibels (peak, -60.0f);
        peakText = "PEAK " + (peakDb <= -59.9f ? juce::String ("-INF") : juce::String (peakDb, 1) + " DB");
    }

    const Skin& skin;
    KickProcessor& proc;
    bool rumble = false;
    std::array<float, numSoundParams + numSettingParams + 1> shown {};
    const SampleData* shownSample = nullptr;
    std::vector<std::pair<float, float>> cols, rumbleCols;
    std::vector<float> pitch;
    float windowMs = 400.0f, peakDb = -60.0f;
    juce::String tuneText, tempoText, lengthText, peakText;
    int lastPlayhead = -1;
};

// ============================================================ sample slot
// A readout window that shows the loaded sample. Click to browse, or drop a file on it.
class SampleSlot : public juce::Component, public juce::FileDragAndDropTarget, public juce::SettableTooltipClient
{
public:
    explicit SampleSlot (const Skin& s) : skin (s)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("Click to choose a kick sample, or drag a WAV / AIFF / FLAC file here");
    }

    std::function<juce::String()> getName;
    std::function<bool()> isMissing;
    std::function<void (const juce::File&)> onFile;

    static bool isAudioFile (const juce::String& path)
    {
        return juce::File (path).hasFileExtension ("wav;aif;aiff;flac;ogg");
    }

    void browse()
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose a kick sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe = juce::Component::SafePointer<SampleSlot> (this)] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr) return;
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile() && safe->onFile) safe->onFile (f);
                                  safe->repaint();
                              });
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = skin.theme;
        auto r = getLocalBounds().toFloat().reduced (4.5f);
        g.setColour (dragOver ? t.phos : t.screenRing); g.drawRoundedRectangle (r.expanded (4.0f), 9.0f, dragOver ? 2.0f : 1.0f);
        g.setColour (t.bezelMid);   g.fillRoundedRectangle (r.expanded (3.0f), 8.5f);
        g.setColour (t.readoutBg);  g.fillRoundedRectangle (r, 6.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);

        const auto name = getName ? getName() : juce::String();
        const bool missing = isMissing && isMissing();
        juce::String text = name.isEmpty() ? juce::String ("DROP A KICK HERE") : (missing ? "MISSING: " + name : name);
        g.setFont (skin.readout (14.0f));
        const auto col = missing ? t.ghostA : t.phos;
        g.setColour (col.withAlpha (name.isEmpty() ? 0.45f : 1.0f));
        g.drawFittedText (text.toUpperCase(), r.reduced (10.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.6f);
    }

    void mouseUp (const juce::MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition())) browse(); }

    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        for (const auto& f : files) if (isAudioFile (f)) return true;
        return false;
    }
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override            { dragOver = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        dragOver = false;
        for (const auto& f : files)
            if (isAudioFile (f)) { if (onFile) onFile (juce::File (f)); break; }
        repaint();
    }

private:
    const Skin& skin;
    bool dragOver = false;
    std::unique_ptr<juce::FileChooser> chooser;
};

} // namespace kc::ui
