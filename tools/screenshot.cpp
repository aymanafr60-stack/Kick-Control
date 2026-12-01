// Developer tool: renders the plugin window to PNGs (every theme and page), no window needed.
// Build with -DKC_TOOLS=ON, run: KickShots <outdir>
#include "PluginProcessor.h"
#include "PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File dir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    dir.createDirectory();

    KickProcessor proc;
    proc.prepareToPlay (48000.0, 512);

    // ---- self test of the plugin glue: MIDI in -> sound out, presets, sample, saved state
    {
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 100);
        proc.processBlock (buf, midi);
        float peak = buf.getMagnitude (0, 512);
        midi.clear();
        for (int i = 0; i < 20; ++i) { proc.processBlock (buf, midi); peak = std::max (peak, buf.getMagnitude (0, 512)); }
        std::printf ("note in -> peak out %.3f, channels equal: %s\n", peak,
                     buf.getSample (0, 300) == buf.getSample (1, 300) ? "yes" : "NO");

        // a test sample: 200 ms decaying 60 Hz sine with 30 ms of silence in front
        const auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("kc_test_kick.wav");
        {
            wav.deleteFile();
            juce::WavAudioFormat fmt;
            std::unique_ptr<juce::OutputStream> os (wav.createOutputStream().release());
            std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), 44100.0, 1, 16, {}, 0));
            if (w != nullptr)
            {
                os.release();
                juce::AudioBuffer<float> s (1, 44100 / 4);
                s.clear();
                for (int i = 1323; i < s.getNumSamples(); ++i)
                    s.setSample (0, i, 0.5f * std::sin (2.0f * 3.14159f * 60.0f * (float) (i - 1323) / 44100.0f) * std::exp (-(float) (i - 1323) / 4000.0f));
                w->writeFromAudioSampleBuffer (s, 0, s.getNumSamples());
            }
        }
        const bool loaded = proc.loadSample (wav);
        const auto smp = proc.getSample();
        std::printf ("sample load: %s, name '%s', %d samples, starts at %.3f (silence trimmed), peak-normalised\n",
                     loaded ? "ok" : "FAILED", proc.getSampleName().toRawUTF8(), smp ? (int) smp->data.size() : 0,
                     smp ? smp->data.size() > 10 ? std::abs (smp->data[10]) : 0.0f : 0.0f);

        juce::MemoryBlock state;
        proc.loadPreset (5);
        proc.getStateInformation (state);
        proc.loadPreset (0);
        proc.clearSample();
        proc.setStateInformation (state.getData(), (int) state.getSize());
        std::printf ("state restore: preset '%s' (expect PSYTRANCE), tune %.0f (expect 30), sample back: %s\n",
                     proc.getPresetDisplayName (proc.getPresetIndex()).toRawUTF8(),
                     proc.apvts.getRawParameterValue ("tune")->load(), proc.getSample() != nullptr ? "yes" : "NO");
        wav.deleteFile();
        proc.clearSample();
    }

    // ---- rumble through the real processor: note on, held, note off in NOTE mode
    {
        proc.loadPreset (7);
        if (auto* lenP = proc.apvts.getParameter ("rmb_length")) lenP->setValueNotifyingHost (lenP->convertTo0to1 (0.0f));
        juce::AudioBuffer<float> buf (2, 480);
        juce::MidiBuffer midi;
        auto blockRms = [&] { return buf.getRMSLevel (0, 0, 480); };
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
        float heldRms = 0.0f;
        for (int b = 0; b < 40; ++b) { proc.processBlock (buf, midi); midi.clear(); if (b >= 30) heldRms = std::max (heldRms, blockRms()); }
        midi.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
        float afterRms = 0.0f;
        for (int b = 0; b < 6; ++b) { proc.processBlock (buf, midi); midi.clear(); if (b >= 2) afterRms = std::max (afterRms, blockRms()); }
        std::printf ("rumble NOTE mode: while held %.1f dB, after note-off %.1f dB\n",
                     juce::Decibels::gainToDecibels (heldRms), juce::Decibels::gainToDecibels (afterRms));
        if (auto* lenP = proc.apvts.getParameter ("rmb_length")) lenP->setValueNotifyingHost (lenP->convertTo0to1 (1.0f));
        proc.loadPreset (0);
        std::printf ("after INIT preset, length mode still NOTE->AUTO as set by hand (settings are not in presets): %s\n",
                     proc.apvts.getRawParameterValue ("rmb_length")->load() > 0.5f ? "ok" : "NO");
    }

    proc.loadPreset (7);
    const char* themes[] = { "phosphor", "matrix", "kawaii" };
    const char* pages[] = { "_kick.png", "_fx.png", "_rumble.png" };
    for (int theme = 0; theme < 3; ++theme)
        for (int page = 0; page < 3; ++page)
        {
            proc.setTheme (theme);
            proc.setPage (page);
            std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
            ed->setSize (1000, 600);
            // let the scope render once
            if (auto* view = ed->getChildComponent (0))
                if (auto* kv = dynamic_cast<KickView*> (view)) kv->tick();
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::PNGImageFormat png;
            auto f = dir.getChildFile (juce::String (themes[theme]) + pages[page]);
            f.deleteFile();
            juce::FileOutputStream os (f);
            png.writeImageToStream (img, os);
            std::printf ("wrote %s\n", f.getFullPathName().toRawUTF8());
        }
    return 0;
}
