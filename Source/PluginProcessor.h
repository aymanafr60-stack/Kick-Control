#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "KickEngine.h"
#include "Presets.h"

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
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.5; }

    // factory presets are also listed in the host's own preset menu
    int getNumPrograms() override { return kc::numFactoryPresets; }
    int getCurrentProgram() override { const int i = getPresetIndex(); return i < kc::numFactoryPresets ? i : 0; }
    void setCurrentProgram (int index) override { loadPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- presets (factory first, then the user's own)
    void loadPreset (int index);
    int  getPresetIndex() const;
    int  getNumPresetsTotal() const;
    juce::String getPresetDisplayName (int index) const;
    bool isUserPreset (int index) const { return index >= kc::numFactoryPresets; }
    bool saveUserPreset (const juce::String& name);
    juce::File getUserPresetFolder() const;
    void refreshUserPresets();

    // --- sample layer (message thread only)
    bool loadSample (const juce::File& file);   // false if the file can't be read
    void clearSample();
    juce::String getSampleName() const;          // empty when no sample is loaded
    bool sampleMissing() const;                  // a saved sample path that no longer exists
    kc::SamplePtr getSample() const { return std::atomic_load (&sample); }

    // --- interface state
    int  getTheme() const;   // 0 = phosphor lab, 1 = matrix, 2 = kawaii
    void setTheme (int theme);
    int  getPage() const;    // 0 = kick, 1 = fx, 2 = rumble
    void setPage (int page);

    kc::KickParams readParams() const;  // the current knob settings, for the scope

    std::atomic<float> outputPeak { 0.0f };
    std::atomic<int>   lastNote { -1 };
    std::atomic<int>   hitCounter { 0 };
    std::atomic<int>   playheadSamples { -1 };  // samples since the current hit started (-1 = silent)
    std::atomic<double> currentSampleRate { 44100.0 };
    std::atomic<float> hostTempo { 0.0f };          // 0 = no tempo from the host (standalone)

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void resetSoundToDefaults();
    void setParamValue (const juce::String& id, float value);
    bool loadSampleFromPath (const juce::String& path);

    kc::KickEngine engine;
    kc::SamplePtr sample;                        // swapped atomically
    std::vector<kc::SamplePtr> retiredSamples;   // old samples are freed here, never on the audio thread
    std::vector<std::atomic<float>*> rawParams;  // kc::soundParamIds, then kc::settingParamIds
    juce::Array<juce::File> userPresetFiles;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickProcessor)
};
