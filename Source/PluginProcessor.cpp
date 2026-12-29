#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

static const juce::Identifier presetProp     { "preset" };
static const juce::Identifier presetNameProp { "presetName" };
static const juce::Identifier themeProp      { "theme" };
static const juce::Identifier pageProp       { "page" };
static const juce::Identifier locksProp      { "locks" };

static juce::String valueToText (const kc::ParamDef& d, float v)
{
    using juce::String;
    switch (d.unit)
    {
        case kc::Unit::pct:      return String (juce::roundToInt (v / std::max (0.0001f, d.max) * 100.0f)) + "%";
        case kc::Unit::ms:       return v < 0.05f ? String ("0 ms") : String (v, v < 10.0f ? 1 : 0) + " ms";
        case kc::Unit::hz:       return v >= 1000.0f ? String (v / 1000.0f, 2) + " kHz" : String (juce::roundToInt (v)) + " Hz";
        case kc::Unit::db:       return v <= d.min + 0.05f ? String ("OFF") : (v > 0.05f ? "+" : "") + String (v, 1) + " dB";
        case kc::Unit::choice:   return String (d.choices[(size_t) juce::jlimit (0, (int) d.choices.size() - 1, juce::roundToInt (v))]);
        case kc::Unit::toggle:   return v > 0.5f ? "ON" : "OFF";
        case kc::Unit::spaceSec: return String (0.3f * std::pow (20.0f, v), 1) + " s";
        case kc::Unit::swell:    return String (juce::roundToInt ((0.05f + 0.95f * v) * 100.0f)) + "%";
        case kc::Unit::length:   return v >= 0.995f ? String ("RING") : String (juce::roundToInt (v * 100.0f)) + "% beat";
        case kc::Unit::order:    return String (juce::roundToInt (v));
        case kc::Unit::raw:      return String (v, 2);
    }
    return String (v, 2);
}

APVTS::ParameterLayout KickProcessor::createLayout()
{
    using namespace juce;
    APVTS::ParameterLayout layout;
    for (const auto& d : kc::paramDefs())
    {
        const ParameterID id { d.id, 3 };
        if (d.unit == kc::Unit::toggle)
            layout.add (std::make_unique<AudioParameterBool> (id, d.name, d.def > 0.5f));
        else if (d.unit == kc::Unit::choice)
        {
            StringArray c;
            for (auto& s : d.choices) c.add (s);
            layout.add (std::make_unique<AudioParameterChoice> (id, d.name, c, (int) d.def));
        }
        else
        {
            NormalisableRange<float> range (d.min, d.max, d.step, d.skew);
            auto def = d;
            layout.add (std::make_unique<AudioParameterFloat> (id, d.name, range, d.def,
                            AudioParameterFloatAttributes().withStringFromValueFunction ([def] (float v, int) { return valueToText (def, v); })));
        }
    }
    return layout;
}

KickProcessor::KickProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (const auto& d : kc::paramDefs())
    {
        raw.push_back (apvts.getRawParameterValue (d.id));
        jassert (raw.back() != nullptr);
    }
    audioValues.resize (raw.size());
    refreshUserPresets();
}

bool KickProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void KickProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate.store (sampleRate);
    engine.prepare (sampleRate);
    setLatencySamples (kc::RumbleEngine::latency);
}

std::vector<float> KickProcessor::getValues() const
{
    std::vector<float> v (raw.size());
    for (size_t i = 0; i < raw.size(); ++i) v[i] = raw[i]->load();
    return v;
}

void KickProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch) buffer.clear (ch, 0, n);

    double bpm = 0.0, ppq = 0.0;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) ppq = *q;
            playing = pos->getIsPlaying();
        }
    hostTempo.store ((float) bpm);
    engine.setTempo (bpm > 0.0 ? bpm : 130.0);
    engine.setTransport (playing, ppq);
    for (size_t i = 0; i < raw.size(); ++i) audioValues[i] = raw[i]->load();
    engine.setParams (kc::paramsFromValues (audioValues));

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    engine.process (l, r, n);

    const float peak = buffer.getMagnitude (0, n);
    if (peak > outputPeak.load()) outputPeak.store (peak);
}

// ------------------------------------------------------------------ parameters <-> value lists
void KickProcessor::setValues (const std::vector<float>& values, bool presetOnly)
{
    const auto& defs = kc::paramDefs();
    for (size_t i = 0; i < defs.size() && i < values.size(); ++i)
    {
        if (presetOnly && ! defs[i].inPreset) continue;
        if (auto* p = apvts.getParameter (defs[i].id))
        {
            const float v01 = p->convertTo0to1 (values[i]);
            if (std::abs (v01 - p->getValue()) < 1.0e-6f) continue;
            p->beginChangeGesture();
            p->setValueNotifyingHost (v01);
            p->endChangeGesture();
        }
    }
}

// ------------------------------------------------------------------ generator
std::vector<float> KickProcessor::kickForAnalysis() const
{
    // your last kick (one beat from the hit), or the reference kick if none came in yet
    if (haveYourKick && liveFrame.length > 100) return liveFrame.input;
    const double sr = currentSampleRate.load();
    return kc::makeReferenceKick (sr, (int) sr);
}

void KickProcessor::pushHistory()
{
    history.push_back (getValues());
    if (history.size() > 30) history.erase (history.begin());
}

bool KickProcessor::isLocked (int chain) const
{
    const auto s = apvts.state.getProperty (locksProp, "000").toString();
    return chain >= 0 && chain < s.length() && s[chain] == '1';
}

void KickProcessor::setLocked (int chain, bool locked)
{
    const juce::String s = apvts.state.getProperty (locksProp, "000").toString().paddedRight ('0', 3);
    juce::String out;
    for (int i = 0; i < 3; ++i) out += (i == chain ? juce::String (locked ? "1" : "0") : juce::String::charToString (s[i]));
    apvts.state.setProperty (locksProp, out, nullptr);
}

void KickProcessor::generate()
{
    pushHistory();
    auto v = getValues();
    const auto kick = kickForAnalysis();
    const int style = juce::roundToInt (v[kc::gStyle]);
    kc::generate (v, style, (juce::uint32) juce::Random::getSystemRandom().nextInt() | 1u,
                  { isLocked (0), isLocked (1), isLocked (2) }, kick, currentSampleRate.load(), getTempo());
    setValues (v, true);
}

bool KickProcessor::randomizeChain (int chain)
{
    if (isLocked (chain)) return false;
    pushHistory();
    auto v = getValues();
    kc::randomizeChain (v, chain, (juce::uint32) juce::Random::getSystemRandom().nextInt() | 1u, kickForAnalysis(), currentSampleRate.load(), getTempo());
    setValues (v, true);
    return true;
}

bool KickProcessor::undo()
{
    if (history.empty()) return false;
    const auto v = history.back();
    history.pop_back();
    setValues (v, true);
    return true;
}

// ------------------------------------------------------------------ scope: live frames when audio plays, previews otherwise
void KickProcessor::pollScope()
{
    const auto now = juce::Time::getMillisecondCounter();
    if (engine.copyLatestFrame (liveFrame, liveFrame.serial))
    {
        lastLiveMs = now;
        haveYourKick = true;
        shownFrame = liveFrame;
        shownSource = ScopeSource::live;
        return;
    }
    if (shownSource == ScopeSource::live && now - lastLiveMs < 1500) return;

    // not playing: show what the current settings do to your last kick (or the reference kick)
    const auto values = getValues();
    if ((values != lastPreviewValues || shownSource == ScopeSource::none || shownSource == ScopeSource::live) && now - lastPreviewRequestMs > 120)
    {
        lastPreviewValues = values;
        lastPreviewRequestMs = now;
        preview.request (values, kickForAnalysis(), currentSampleRate.load(), getTempo());
    }
    kc::ScopeFrame f;
    if (preview.fetch (f))
    {
        shownFrame = std::move (f);
        shownSource = haveYourKick ? ScopeSource::previewYourKick : ScopeSource::previewReference;
    }
}

// ------------------------------------------------------------------ presets
juce::File KickProcessor::getUserPresetFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Kick Control").getChildFile ("Rumble Presets");
}

void KickProcessor::refreshUserPresets()
{
    userPresetFiles = getUserPresetFolder().findChildFiles (juce::File::findFiles, false, "*.kcrumble");
    userPresetFiles.sort();
    const auto name = apvts.state.getProperty (presetNameProp).toString();
    if (name.isNotEmpty())
        for (int i = 0; i < getNumPresetsTotal(); ++i)
            if (getPresetDisplayName (i) == name) { apvts.state.setProperty (presetProp, i, nullptr); break; }
}

juce::String KickProcessor::getPresetDisplayName (int index) const
{
    if (juce::isPositiveAndBelow (index, kc::numFactoryPresets)) return kc::factoryPresetName (index);
    const int u = index - kc::numFactoryPresets;
    if (juce::isPositiveAndBelow (u, userPresetFiles.size())) return userPresetFiles[u].getFileNameWithoutExtension().toUpperCase();
    return {};
}

bool KickProcessor::saveUserPreset (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim()).substring (0, 40);
    if (name.isEmpty()) return false;
    juce::XmlElement xml ("KickControlRumble");
    xml.setAttribute ("name", name);
    xml.setAttribute ("version", 3);
    const auto& defs = kc::paramDefs();
    const auto v = getValues();
    for (size_t i = 0; i < defs.size(); ++i)
        if (defs[i].inPreset)
        {
            auto* e = xml.createNewChildElement ("P");
            e->setAttribute ("id", juce::String (defs[i].id));
            e->setAttribute ("v", v[i]);
        }
    auto folder = getUserPresetFolder();
    if (! folder.createDirectory()) return false;
    if (! xml.writeTo (folder.getChildFile (name + ".kcrumble"))) return false;
    apvts.state.setProperty (presetNameProp, name.toUpperCase(), nullptr);
    refreshUserPresets();
    return true;
}

void KickProcessor::loadPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPresetsTotal())) return;
    pushHistory();
    std::vector<float> v = kc::defaultValues();
    if (index < kc::numFactoryPresets)
    {
        // factory presets are levelled against your own kick (or the test kick) at the project tempo
        v = kc::factoryPreset (index);
        const auto kick = kickForAnalysis();
        const double sr = currentSampleRate.load();
        for (int c = 0; c < kc::numChains; ++c)
            if (v[(size_t) kc::chainParamIndex (c, kc::cOn)] > 0.5f) kc::autoLevel (v, c, kick, sr, getTempo());
        kc::limitRumbleBus (v, kick, sr, getTempo());
    }
    else if (auto xml = juce::XmlDocument::parse (userPresetFiles[index - kc::numFactoryPresets]))
    {
        const auto& defs = kc::paramDefs();
        for (auto* e : xml->getChildWithTagNameIterator ("P"))
        {
            const auto id = e->getStringAttribute ("id").toStdString();
            for (size_t i = 0; i < defs.size(); ++i)
                if (defs[i].id == id) { v[i] = (float) e->getDoubleAttribute ("v"); break; }
        }
    }
    setValues (v, true);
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
            refreshUserPresets();
        }
}

juce::AudioProcessorEditor* KickProcessor::createEditor() { return new KickEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KickProcessor(); }
