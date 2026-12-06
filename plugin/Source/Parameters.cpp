#include "Parameters.h"

namespace PtParams
{
namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    void addChoice (Layout& l, const char* id, const juce::String& name, const juce::StringArray& items, int def)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    }
    void addBool (Layout& l, const char* id, const juce::String& name, bool def)
    {
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    }
    void addInt (Layout& l, const char* id, const juce::String& name, int lo, int hi, int def, const char* unit = "", bool sign = false)
    {
        const juce::String u (unit);
        l.add (std::make_unique<juce::AudioParameterInt> (
            juce::ParameterID { id, 1 }, name, lo, hi, def,
            juce::AudioParameterIntAttributes()
                .withStringFromValueFunction ([u, sign] (int v, int) { return (sign && v > 0 ? "+" : "") + juce::String (v) + u; })
                .withValueFromStringFunction ([] (const juce::String& s) { return s.getIntValue(); })));
    }
    juce::StringArray fromArray (const char* const* names, int n)
    {
        juce::StringArray a;
        for (int i = 0; i < n; ++i) a.add (names[i]);
        return a;
    }
}

Layout createLayout()
{
    Layout l;
    const pt::Params d;
    addBool   (l, newProgression, "New Progression", false);
    addChoice (l, keyRoot,        "Key Root", fromArray (pt::kRootNames, 12), d.root);
    addChoice (l, scale,          "Scale", fromArray (pt::kScaleNames, pt::kNumScales), d.scale);
    addChoice (l, harmonicRhythm, "Harmonic Rhythm", fromArray (pt::kRhythmNames, pt::kNumRhythms), d.rhythm);
    addInt    (l, cadence,        "Cadence Strength", 0, 100, d.cadence);
    addChoice (l, rate,           "Figuration Rate", fromArray (pt::kRateNames, pt::kNumRates), d.rate);
    addInt    (l, activity,       "Voice Activity", 0, 100, d.activity);
    addInt    (l, ornament,       "Ornamentation Amount", 0, 100, d.ornament);
    addInt    (l, spread,         "Register Spread", 0, 100, d.spread);
    addChoice (l, outputMode,     "Output Mode", { "Single Channel (Merged)", "4 Channels (S=1 A=2 T=3 B=4)" }, d.outputMode);
    addChoice (l, target,         "MIDI Override Target", { "None", "Soprano", "Alto", "Tenor", "Bass" }, d.target);
    for (int v = 0; v < pt::kVoices; ++v)
    {
        const juce::String name (pt::kVoiceNames[v]);
        addBool (l, voice[v].enabled,  name + " Enabled", d.voice[v].enabled);
        addBool (l, voice[v].freeze,   name + " Freeze", d.voice[v].freeze);
        addInt  (l, voice[v].velocity, name + " Velocity Base", 1, 127, d.voice[v].velocity);
        addInt  (l, voice[v].variance, name + " Velocity Variance", 0, 30, d.voice[v].variance);
        addInt  (l, voice[v].gate,     name + " Gate %", 10, 100, d.voice[v].gate, "%");
    }
    addInt    (l, seed,           "Seed", 1, kMaxSeed, 1);
    addChoice (l, onPlay,         "On Play", { "From Seed", "Carry On" }, 0);
    // reserved for milestone 2
    addChoice (l, cyclePasses,    "Cycle Passes", { "Evolve", "Repeat" }, 0);
    addChoice (l, phraseCadence,  "Phrase Cadence", { "Off", "Every 4 Chords", "Every 8 Chords", "Every 16 Chords" }, 0);
    addChoice (l, loopChords,     "Loop Chords", { "Off", "2 Chords", "4 Chords", "8 Chords", "16 Chords" }, 0);
    addInt    (l, swing,          "Swing", 0, 75, 0, "%");
    for (int v = 0; v < pt::kVoices; ++v)
        addInt (l, octave[v], juce::String (pt::kVoiceNames[v]) + " Octave", -2, 2, 0, "", true);
    return l;
}

juce::StringArray allIds()
{
    juce::StringArray a { newProgression, keyRoot, scale, harmonicRhythm, cadence, rate, activity, ornament, spread, outputMode, target };
    for (const auto& v : voice) a.addArray (juce::StringArray { v.enabled, v.freeze, v.velocity, v.variance, v.gate });
    a.addArray (juce::StringArray { seed, onPlay, cyclePasses, phraseCadence, loopChords, swing });
    for (auto* o : octave) a.add (o);
    return a;
}

Reader::Reader (juce::AudioProcessorValueTreeState& s)
{
    const auto ids = allIds();
    jassert (ids.size() == kNumControls);
    for (int i = 0; i < kNumControls; ++i) { v[i] = s.getRawParameterValue (ids[i]); jassert (v[i] != nullptr); }
}

pt::Params Reader::read() const
{
    auto n = [this] (int i) { return juce::roundToInt (v[i]->load()); };
    pt::Params p;
    p.root = n (1); p.scale = n (2); p.rhythm = n (3); p.cadence = n (4); p.rate = n (5); p.activity = n (6);
    p.ornament = n (7); p.spread = n (8); p.outputMode = n (9); p.target = n (10);
    for (int voiceIndex = 0; voiceIndex < pt::kVoices; ++voiceIndex)
    {
        const int at = 11 + voiceIndex * 5;
        auto& c = p.voice[voiceIndex];
        c.enabled = n (at) != 0; c.freeze = n (at + 1) != 0; c.velocity = n (at + 2); c.variance = n (at + 3); c.gate = n (at + 4);
    }
    p.seed = (uint32_t) n (31);
    p.fromSeed = n (32) == 0;
    p.cyclePasses = n (33); p.phrase = n (34); p.loop = n (35); p.swing = n (36);
    for (int voiceIndex = 0; voiceIndex < pt::kVoices; ++voiceIndex) p.voice[voiceIndex].octave = n (37 + voiceIndex);
    return p;
}
}
