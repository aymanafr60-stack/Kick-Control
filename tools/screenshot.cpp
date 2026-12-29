// Developer tool: self-test of the plugin glue + screenshots of every theme and page (no window needed).
// Build with -DKC_TOOLS=ON, run: KickShots <outdir>
#include "PluginProcessor.h"
#include "PluginEditor.h"

static void feed (KickProcessor& proc, const std::vector<float>& kick, int beats, double sr, float bpm)
{
    const int beat = (int) (sr * 60.0 / bpm);
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    long pos = 0;
    for (int b = 0; b < beats; ++b)
        for (int i = 0; i < beat; i += 512)
        {
            const int n = std::min (512, beat - i);
            buf.setSize (2, n, false, false, true);
            for (int k = 0; k < n; ++k) { const float v = i + k < (int) kick.size() ? kick[(size_t) (i + k)] : 0.0f; buf.setSample (0, k, v); buf.setSample (1, k, v); }
            proc.processBlock (buf, midi);
            pos += n;
        }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File dir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    dir.createDirectory();
    const double sr = 48000.0;
    const auto kick = kc::makeReferenceKick (sr, (int) sr);

    KickProcessor proc;
    proc.prepareToPlay (sr, 512);

    // ---- self test
    {
        // all chains off: output = input (delayed by the reported latency)
        for (int c = 1; c <= 3; ++c) if (auto* p = proc.apvts.getParameter ("c" + juce::String (c) + "_on")) p->setValueNotifyingHost (0.0f);
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        for (int k = 0; k < 512; ++k) { buf.setSample (0, k, kick[(size_t) k]); buf.setSample (1, k, kick[(size_t) k]); }
        proc.processBlock (buf, midi);
        double err = 0;
        for (int k = proc.getLatencySamples(); k < 512; ++k) err = std::max (err, (double) std::abs (buf.getSample (0, k) - kick[(size_t) (k - proc.getLatencySamples())]));
        std::printf ("kick through, rumble off: max difference %.1e (latency %d samples)\n", err, proc.getLatencySamples());

        proc.loadPreset (1);
        feed (proc, kick, 6, sr, 130.0f);
        proc.pollScope();
        const auto& f = proc.getScopeFrame();
        float rp = 0; for (int i = 0; i < f.length; ++i) rp = std::max (rp, std::abs (f.rumble[(size_t) i]));
        std::printf ("PEAK TIME preset, 6 beats: hits %u, scope frame %d samples (%s), rumble peak %.2f\n", proc.hitCount(), f.length,
                     proc.getScopeSource() == KickProcessor::ScopeSource::live ? "live" : "not live", rp);

        const auto before = proc.getValues();
        proc.generate();
        const auto after = proc.getValues();
        int changed = 0; for (size_t i = 0; i < before.size(); ++i) changed += std::abs (before[i] - after[i]) > 1e-6f;
        proc.undo();
        const auto undone = proc.getValues();
        int diff = 0; for (size_t i = 0; i < before.size(); ++i) diff += std::abs (before[i] - undone[i]) > 1e-4f;
        std::printf ("GENERATE changed %d values; UNDO restored all but %d\n", changed, diff);

        proc.setLocked (1, true);
        const auto c2 = proc.apvts.getRawParameterValue ("c2_space")->load();
        proc.generate();
        std::printf ("locked chain 2 kept through GENERATE: %s; ROLL on locked chain refused: %s\n",
                     std::abs (proc.apvts.getRawParameterValue ("c2_space")->load() - c2) < 1e-6f ? "yes" : "NO", proc.randomizeChain (1) ? "NO" : "yes");
        proc.setLocked (1, false);

        // OUTPUT switch survives a preset change and mutes only the kick
        if (auto* o = proc.apvts.getParameter ("output")) o->setValueNotifyingHost (1.0f);
        proc.loadPreset (2);
        std::printf ("OUTPUT kept through preset change: %s\n", proc.apvts.getRawParameterValue ("output")->load() > 0.5f ? "yes" : "NO");
        if (auto* o = proc.apvts.getParameter ("output")) o->setValueNotifyingHost (0.0f);

        juce::MemoryBlock state;
        proc.loadPreset (3);
        const float tone = proc.apvts.getRawParameterValue ("c1_tone")->load();
        proc.getStateInformation (state);
        proc.loadPreset (0);
        proc.setStateInformation (state.getData(), (int) state.getSize());
        std::printf ("state restore: preset '%s', chain 1 tone %.0f vs %.0f\n", proc.getPresetDisplayName (proc.getPresetIndex()).toRawUTF8(),
                     proc.apvts.getRawParameterValue ("c1_tone")->load(), tone);
    }

    proc.loadPreset (1);
    if (auto* o = proc.apvts.getParameter ("output")) o->setValueNotifyingHost (1.0f);
    feed (proc, kick, 4, sr, 130.0f);
    proc.pollScope();
    const char* themes[] = { "phosphor", "matrix", "kawaii" };
    const char* pages[] = { "_rumble.png", "_blend.png" };
    for (int theme = 0; theme < 3; ++theme)
        for (int page = 0; page < 2; ++page)
        {
            proc.setTheme (theme);
            proc.setPage (page);
            std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
            ed->setSize (1000, 600);
            if (auto* kv = dynamic_cast<KickView*> (ed->getChildComponent (0))) kv->tick();
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::PNGImageFormat png;
            auto file = dir.getChildFile (juce::String (themes[theme]) + pages[page]);
            file.deleteFile();
            juce::FileOutputStream os (file);
            png.writeImageToStream (img, os);
            std::printf ("wrote %s\n", file.getFullPathName().toRawUTF8());
        }
    return 0;
}
