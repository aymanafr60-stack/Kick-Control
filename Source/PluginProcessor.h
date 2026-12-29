#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "Styles.h"

// Renders scope previews off the audio thread: your last kick (or a reference kick) through the current settings.
class PreviewRenderer : private juce::Thread
{
public:
    PreviewRenderer() : juce::Thread ("Kick Control preview") { startThread (juce::Thread::Priority::low); }
    ~PreviewRenderer() override { stopThread (2000); }

    void request (const std::vector<float>& values, const std::vector<float>& kick, double sr, float bpm)
    {
        const juce::ScopedLock sl (lock);
        pendingValues = values; pendingKick = kick; pendingSr = sr; pendingBpm = bpm; hasRequest = true;
        notify();
    }

    // true (and fills dst) when a new preview is ready
    bool fetch (kc::ScopeFrame& dst)
    {
        const juce::ScopedLock sl (lock);
        if (! hasResult) return false;
        dst = result;
        hasResult = false;
        return true;
    }

private:
    void run() override
    {
        while (! threadShouldExit())
        {
            wait (200);
            std::vector<float> values, kick; double sr = 48000.0; float bpm = 130.0f;
            {
                const juce::ScopedLock sl (lock);
                if (! hasRequest) continue;
                values = pendingValues; kick = pendingKick; sr = pendingSr; bpm = pendingBpm; hasRequest = false;
            }
            values[kc::gSync] = 0.0f;   // previews find the kick by itself
            kc::RumbleEngine e;
            e.prepare (sr);
            e.setTempo (bpm);
            e.setParams (kc::paramsFromValues (values));
            const int beat = (int) (sr * 60.0 / bpm);
            std::vector<float> buf ((size_t) beat * 2 + kc::RumbleEngine::latency + 64, 0.0f);
            for (int b = 0; b < 2; ++b)
                for (int i = 0; i < beat && i < (int) kick.size(); ++i) buf[(size_t) (b * beat + i)] = kick[(size_t) i];
            e.process (buf.data(), nullptr, (int) buf.size());
            kc::ScopeFrame f;
            if (e.copyLatestFrame (f, 0))
            {
                const juce::ScopedLock sl (lock);
                result = std::move (f);
                hasResult = true;
            }
        }
    }

    juce::CriticalSection lock;
    std::vector<float> pendingValues, pendingKick;
    double pendingSr = 48000.0;
    float pendingBpm = 130.0f;
    bool hasRequest = false, hasResult = false;
    kc::ScopeFrame result;
};

class KickProcessor : public juce::AudioProcessor
{
public:
    KickProcessor();
    ~KickProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }

    int getNumPrograms() override { return kc::numFactoryPresets; }
    int getCurrentProgram() override { const int i = getPresetIndex(); return i < kc::numFactoryPresets ? i : 0; }
    void setCurrentProgram (int index) override { loadPreset (index); }
    const juce::String getProgramName (int index) override { return kc::factoryPresetName (index); }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- presets (factory first, then the user's own)
    void loadPreset (int index);
    int  getPresetIndex() const;
    int  getNumPresetsTotal() const { return kc::numFactoryPresets + userPresetFiles.size(); }
    juce::String getPresetDisplayName (int index) const;
    bool saveUserPreset (const juce::String& name);
    juce::File getUserPresetFolder() const;
    void refreshUserPresets();

    // --- generator (message thread)
    void generate();                  // all unlocked chains, current style
    bool randomizeChain (int chain);  // false if the chain is locked
    bool undo();                      // false if there's nothing to undo
    bool canUndo() const { return ! history.empty(); }
    bool isLocked (int chain) const;
    void setLocked (int chain, bool locked);

    // --- scope
    void pollScope();                                   // call ~30x/s from the editor
    const kc::ScopeFrame& getScopeFrame() const { return shownFrame; }
    enum class ScopeSource { none, live, previewYourKick, previewReference };
    ScopeSource getScopeSource() const { return shownSource; }
    std::vector<float> getValues() const;               // every parameter, in table order

    // --- interface state
    int  getTheme() const;
    void setTheme (int theme);
    int  getPage() const;   // 0 = rumble, 1 = blend
    void setPage (int page);
    float getTempo() const { const float t = hostTempo.load(); return t > 0.0f ? t : 130.0f; }
    bool hasHostTempo() const { return hostTempo.load() > 0.0f; }

    std::atomic<float> outputPeak { 0.0f };
    std::atomic<double> currentSampleRate { 44100.0 };
    juce::uint32 hitCount() const { return engine.hitCount(); }

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void setValues (const std::vector<float>& values, bool presetOnly);
    std::vector<float> kickForAnalysis() const;
    void pushHistory();

    kc::RumbleEngine engine;
    std::vector<std::atomic<float>*> raw;   // table order
    std::vector<float> audioValues;         // reused every block (no allocation on the audio thread)
    std::atomic<float> hostTempo { 0.0f };
    juce::Array<juce::File> userPresetFiles;
    std::vector<std::vector<float>> history;

    // scope
    PreviewRenderer preview;
    kc::ScopeFrame liveFrame, shownFrame;
    ScopeSource shownSource = ScopeSource::none;
    juce::uint32 lastLiveMs = 0;
    std::vector<float> lastPreviewValues;
    juce::uint32 lastPreviewRequestMs = 0;
    bool haveYourKick = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickProcessor)
};
