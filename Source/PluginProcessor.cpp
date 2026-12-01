#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

static const juce::Identifier presetProp     { "preset" };
static const juce::Identifier presetNameProp { "presetName" };
static const juce::Identifier themeProp      { "theme" };
static const juce::Identifier pageProp       { "page" };
static const juce::Identifier samplePathProp { "samplePath" };

// note name the way FL Studio writes it (middle C = C5)
static juce::String noteName (int midi)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[(midi % 12 + 12) % 12]) + juce::String (midi / 12);
}

APVTS::ParameterLayout KickProcessor::createLayout()
{
    using namespace juce;
    APVTS::ParameterLayout layout;
    const kc::KickParams d;   // defaults = the INIT preset

    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; };
    auto addPct = [&] (const char* id, const char* name, float def)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    };
    auto addMs = [&] (const char* id, const char* name, float lo, float hi, float skew, float def)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, 0.1f, skew), def,
                        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                        { return v < 1000.0f ? String (v < 10.0f ? String (v, 1) : String (roundToInt (v))) + " ms" : String (v / 1000.0f, 2) + " s"; })));
    };
    auto addDb = [&] (const char* id, const char* name, float def)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (-12.0f, 12.0f, 0.1f), def,
                        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                        { return (v >= 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    };

    // --- body
    // TUNE moves in semitones so the kick is always on a note (24..47 = FL's C2 .. B3, 33..123 Hz)
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "tune", 1 }, "Tune", NormalisableRange<float> (24.0f, 47.0f, 1.0f), d.tune,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                    { return noteName (roundToInt (v)) + " " + String (roundToInt (kc::midiToHz (v))) + "Hz"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "pitch_amt", 1 }, "Pitch Amount", NormalisableRange<float> (0.0f, 60.0f, 0.1f), d.pitchAmt,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " st"; })));
    addMs ("pitch_time", "Pitch Time", 1.0f, 150.0f, 0.4f, d.pitchTime);
    addMs ("hold", "Hold", 0.0f, 300.0f, 0.5f, d.hold);
    addMs ("decay", "Decay", 40.0f, 2000.0f, 0.4f, d.decay);
    addPct ("punch", "Punch", d.punch);
    addPct ("synth_lvl", "Synth Level", d.synthLevel);

    // --- click
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "click_type", 1 }, "Click Type", StringArray { "Noise", "Snap" }, d.clickType));
    addPct ("click_lvl", "Click Level", d.clickLevel);
    addPct ("click_tone", "Click Tone", d.clickTone);
    addMs ("click_len", "Click Length", 1.0f, 40.0f, 0.5f, d.clickLen);

    // --- sample layer
    addPct ("smp_lvl", "Sample Level", d.sampleLevel);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "smp_pitch", 1 }, "Sample Pitch", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), d.samplePitch,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                    { const float r = std::round (v * 10.0f) / 10.0f; return (r >= 0.05f ? "+" : "") + String (r, std::abs (r - std::round (r)) < 0.05f ? 0 : 1) + " st"; })));
    addMs ("smp_start", "Sample Start", 0.0f, 100.0f, 0.6f, d.sampleStart);

    // --- drive
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "drive_on", 1 }, "Drive On", d.driveOn));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "drive_type", 1 }, "Drive Type",
                                                        StringArray { "Soft", "Hard", "Tube", "Fold", "Crush" }, d.driveType));
    addPct ("drive", "Drive", d.drive);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "drive_tone", 1 }, "Drive Tone", NormalisableRange<float> (0.0f, 1.0f), d.driveTone,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                    { const float hz = std::min (20000.0f, 800.0f * std::pow (25.0f, v)); return hz < 1000.0f ? String (roundToInt (hz)) + " Hz" : String (hz / 1000.0f, 1) + " kHz"; })));
    addPct ("drive_mix", "Drive Mix", d.driveMix);

    // --- eq + glue + out
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "low_cut", 1 }, "Low Cut", NormalisableRange<float> (20.0f, 150.0f, 1.0f, 0.6f), d.lowCut,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < 20.5f ? String ("OFF") : String (roundToInt (v)) + " Hz"; })));
    addDb ("eq_low", "EQ Low", d.eqLow);
    addDb ("eq_mid", "EQ Mid", d.eqMid);
    addDb ("eq_high", "EQ High", d.eqHigh);
    addPct ("comp", "Comp", d.comp);
    addPct ("clip", "Clip", d.clip);
    addPct ("volume", "Volume", d.volume);

    // --- rumble
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "rmb_on", 1 }, "Rumble On", d.rmbOn));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "rmb_size", 1 }, "Rumble Size", NormalisableRange<float> (0.0f, 1.0f), d.rmbSize,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                    { return String (0.4f * std::pow (15.0f, v), 1) + " s"; })));
    addPct ("rmb_drive", "Rumble Drive", d.rmbDrive);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "rmb_filter", 1 }, "Rumble Filter", NormalisableRange<float> (40.0f, 800.0f, 1.0f, 0.4f), d.rmbFilter,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " Hz"; })));
    addPct ("rmb_level", "Rumble Level", d.rmbLevel);
    addPct ("rmb_duck", "Rumble Duck", d.rmbDuck);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "rmb_swell", 1 }, "Rumble Swell", NormalisableRange<float> (0.0f, 1.0f), d.rmbSwell,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                    { return String (roundToInt ((0.1f + 0.9f * v) * 100.0f)) + "% beat"; })));
    addMs ("rmb_offset", "Rumble Offset", 0.0f, 50.0f, 0.6f, d.rmbOffset);

    // --- settings (kept when you change presets)
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "rmb_length", 1 }, "Rumble Length",
                                                        StringArray { "Note", "Auto", "Free" }, d.rmbLength));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "out_mode", 1 }, "Output Mode",
                                                        StringArray { "Kick + Rumble", "Kick Only", "Rumble Only" }, d.outMode));
    return layout;
}

KickProcessor::KickProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (int i = 0; i < kc::numSoundParams; ++i)
    {
        rawParams.push_back (apvts.getRawParameterValue (kc::soundParamIds[i]));
        jassert (rawParams.back() != nullptr);
    }
    for (int i = 0; i < kc::numSettingParams; ++i)
    {
        rawParams.push_back (apvts.getRawParameterValue (kc::settingParamIds[i]));
        jassert (rawParams.back() != nullptr);
    }
    refreshUserPresets();
}

bool KickProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void KickProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate.store (sampleRate);
    engine.prepare (sampleRate);
    engine.setSample (getSample());
    setLatencySamples (kc::KickEngine::latency);
}

kc::KickParams KickProcessor::readParams() const
{
    kc::KickParams p;
    for (int i = 0; i < kc::numSoundParams; ++i)
        kc::applyParam (p, kc::soundParamIds[i], rawParams[(size_t) i]->load());
    for (int i = 0; i < kc::numSettingParams; ++i)
        kc::applyParam (p, kc::settingParamIds[i], rawParams[(size_t) (kc::numSoundParams + i)]->load());
    return p;
}

void KickProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    buffer.clear();

    engine.setParams (readParams());
    engine.setSample (getSample());

    // the rumble's AUTO cut and SWELL follow the host tempo
    double bpm = 0.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm()) bpm = *b;
    hostTempo.store ((float) bpm);
    engine.setTempo (bpm > 0.0 ? bpm : 130.0);

    auto* out = buffer.getWritePointer (0);
    int pos = 0;
    auto renderTo = [&] (int end) { for (; pos < end; ++pos) out[pos] = engine.processSample(); };

    // sample-accurate MIDI: render up to each note, then fire it
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        renderTo (juce::jlimit (0, numSamples, meta.samplePosition));
        if (msg.isNoteOn())
        {
            engine.noteOn (msg.getNoteNumber());
            lastNote.store (msg.getNoteNumber());
            hitCounter.fetch_add (1);
        }
        else if (msg.isNoteOff())
            engine.noteOff (msg.getNoteNumber());
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            engine.allNotesOff();
    }
    renderTo (numSamples);

    for (int ch = 1; ch < numCh; ++ch)
        buffer.copyFrom (ch, 0, buffer, 0, 0, numSamples);

    // for the editor: meter + playhead on the scope
    const float peak = buffer.getMagnitude (0, 0, numSamples);
    if (peak > outputPeak.load()) outputPeak.store (peak);
    const int s = engine.samplesSinceHit();
    playheadSamples.store (s < 0 ? -1 : std::max (0, s - kc::KickEngine::latency));
}

// ------------------------------------------------------------------ sample layer
bool KickProcessor::loadSampleFromPath (const juce::String& path)
{
    const juce::File file (path);
    if (! file.existsAsFile()) return false;

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0) return false;

    // up to 10 seconds, mixed down to mono
    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 10.0));
    juce::AudioBuffer<float> buf ((int) reader->numChannels, len);
    reader->read (&buf, 0, len, 0, true, true);

    auto data = std::make_shared<kc::SampleData>();
    data->sampleRate = reader->sampleRate;
    data->data.resize ((size_t) len);
    const float scale = 1.0f / (float) std::max (1, buf.getNumChannels());
    float peak = 0.0f;
    for (int i = 0; i < len; ++i)
    {
        float v = 0.0f;
        for (int ch = 0; ch < buf.getNumChannels(); ++ch) v += buf.getSample (ch, i);
        data->data[(size_t) i] = v * scale;
        peak = std::max (peak, std::abs (v * scale));
    }
    if (peak < 1.0e-5f) return false;

    // skip silence at the start (so it lines up with the synth), and level it to a 0 dB peak
    size_t first = 0;
    while (first < data->data.size() && std::abs (data->data[first]) < peak * 0.01f) ++first;
    first = first > 8 ? first - 8 : 0;
    data->data.erase (data->data.begin(), data->data.begin() + (std::ptrdiff_t) first);
    for (auto& v : data->data) v /= peak;

    kc::SamplePtr fresh = std::move (data);
    auto old = std::atomic_exchange (&sample, fresh);
    if (old != nullptr) retiredSamples.push_back (std::move (old));
    apvts.state.setProperty (samplePathProp, file.getFullPathName(), nullptr);
    return true;
}

bool KickProcessor::loadSample (const juce::File& file)
{
    return loadSampleFromPath (file.getFullPathName());
}

void KickProcessor::clearSample()
{
    auto old = std::atomic_exchange (&sample, kc::SamplePtr());
    if (old != nullptr) retiredSamples.push_back (std::move (old));
    apvts.state.setProperty (samplePathProp, juce::String(), nullptr);
}

juce::String KickProcessor::getSampleName() const
{
    const auto path = apvts.state.getProperty (samplePathProp).toString();
    return path.isEmpty() ? juce::String() : juce::File (path).getFileNameWithoutExtension();
}

bool KickProcessor::sampleMissing() const
{
    return apvts.state.getProperty (samplePathProp).toString().isNotEmpty() && getSample() == nullptr;
}

// ------------------------------------------------------------------ presets
const juce::String KickProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, kc::numFactoryPresets) ? juce::String (kc::factoryPresets[index].name) : juce::String();
}

void KickProcessor::setParamValue (const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

void KickProcessor::resetSoundToDefaults()
{
    for (int i = 0; i < kc::numSoundParams; ++i)
        if (auto* p = apvts.getParameter (kc::soundParamIds[i]))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getDefaultValue());
            p->endChangeGesture();
        }
}

juce::File KickProcessor::getUserPresetFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Kick Control").getChildFile ("Presets");
}

void KickProcessor::refreshUserPresets()
{
    userPresetFiles = getUserPresetFolder().findChildFiles (juce::File::findFiles, false, "*.kcpreset");
    userPresetFiles.sort();

    const auto name = apvts.state.getProperty (presetNameProp).toString();
    if (name.isNotEmpty())
        for (int i = 0; i < getNumPresetsTotal(); ++i)
            if (getPresetDisplayName (i) == name) { apvts.state.setProperty (presetProp, i, nullptr); break; }
}

int KickProcessor::getNumPresetsTotal() const { return kc::numFactoryPresets + userPresetFiles.size(); }

juce::String KickProcessor::getPresetDisplayName (int index) const
{
    if (juce::isPositiveAndBelow (index, kc::numFactoryPresets)) return kc::factoryPresets[index].name;
    const int u = index - kc::numFactoryPresets;
    if (juce::isPositiveAndBelow (u, userPresetFiles.size())) return userPresetFiles[u].getFileNameWithoutExtension().toUpperCase();
    return {};
}

bool KickProcessor::saveUserPreset (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim()).substring (0, 40);
    if (name.isEmpty()) return false;

    juce::XmlElement xml ("KickControlPreset");
    xml.setAttribute ("name", name);
    xml.setAttribute ("version", 1);
    xml.setAttribute ("sample", apvts.state.getProperty (samplePathProp).toString());
    for (int i = 0; i < kc::numSoundParams; ++i)
        if (auto* p = apvts.getParameter (kc::soundParamIds[i]))
        {
            auto* e = xml.createNewChildElement ("P");
            e->setAttribute ("id", kc::soundParamIds[i]);
            e->setAttribute ("v", p->convertFrom0to1 (p->getValue()));
        }

    auto folder = getUserPresetFolder();
    if (! folder.createDirectory()) return false;
    if (! xml.writeTo (folder.getChildFile (name + ".kcpreset"))) return false;

    apvts.state.setProperty (presetNameProp, name.toUpperCase(), nullptr);
    refreshUserPresets();
    return true;
}

void KickProcessor::loadPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPresetsTotal())) return;
    resetSoundToDefaults();

    if (isUserPreset (index))
    {
        if (auto xml = juce::XmlDocument::parse (userPresetFiles[index - kc::numFactoryPresets]))
        {
            for (auto* e : xml->getChildWithTagNameIterator ("P"))
                setParamValue (e->getStringAttribute ("id"), (float) e->getDoubleAttribute ("v"));
            // a user preset brings its own sample (if it had one and the file is still there)
            const auto smp = xml->getStringAttribute ("sample");
            if (smp.isNotEmpty()) loadSampleFromPath (smp);
        }
    }
    else
    {
        // factory presets keep whatever sample you have loaded (their sample level is your call)
        const auto& pr = kc::factoryPresets[index];
        for (int i = 0; i < kc::numSoundParams; ++i)
            setParamValue (kc::soundParamIds[i], pr.values[i]);
    }

    apvts.state.setProperty (presetProp, index, nullptr);
    apvts.state.setProperty (presetNameProp, getPresetDisplayName (index), nullptr);
}

int KickProcessor::getPresetIndex() const    { return (int) apvts.state.getProperty (presetProp, 0); }
int KickProcessor::getTheme() const          { return (int) apvts.state.getProperty (themeProp, 0); }
void KickProcessor::setTheme (int theme)     { apvts.state.setProperty (themeProp, theme, nullptr); }
int KickProcessor::getPage() const           { return (int) apvts.state.getProperty (pageProp, 0); }
void KickProcessor::setPage (int page)       { apvts.state.setProperty (pageProp, page, nullptr); }

// ------------------------------------------------------------------ state
void KickProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void KickProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            const auto path = apvts.state.getProperty (samplePathProp).toString();
            if (path.isNotEmpty())
            {
                if (! loadSampleFromPath (path))
                {
                    // keep the path so the interface can say the file is missing
                    auto old = std::atomic_exchange (&sample, kc::SamplePtr());
                    if (old != nullptr) retiredSamples.push_back (std::move (old));
                    apvts.state.setProperty (samplePathProp, path, nullptr);
                }
            }
            else
                clearSample();
            refreshUserPresets();
        }
}

juce::AudioProcessorEditor* KickProcessor::createEditor() { return new KickEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KickProcessor(); }
