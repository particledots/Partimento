// PartimentoCheck: runs the plugin layer without a host. The build workflow runs it on every push and fails if any
// check fails.
//
//   1. The control list is exactly what each shipped version had (ids, order, ranges, defaults, menu lists):
//      golden files layout-<version>.txt.
//   2. Projects saved by each shipped version (golden saved states, every control away from its default) load unchanged,
//      held notes included, and play.
//   3. It is a MIDI effect: no audio buses, MIDI in and out, no latency, no tail.
//   4. The MIDI path: the plugin sends exactly what the engine sends; notes played in are used and kept, everything else
//      passes on unchanged and in order.
//   5. Seed, On Play and New Progression: a saved project brings its music back; a new copy picks its own Seed; New
//      Progression acts once per press; a frozen voice's note is saved with the project.
//   6. Automation of every control, transport stop, jumps, cycle, reset, All Notes Off and bypass: no stray or stuck note.
//   7. Stuck-note fuzz through the real plugin.
//   8. The panel: title inside its ornaments at five zoom sizes (also in the drawn pixels); every text fits and none
//      touches another; no controls overlap; the stored artwork is used; the live update is much cheaper than drawing the
//      whole panel. --snapshot <folder> writes pictures of it.

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "pt010/Engine.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <set>
#include <vector>

static int checks = 0, failures = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            ++failures;                                                    \
            static int here = 0;                                           \
            if (++here <= 5) {                                             \
                std::printf ("FAIL line %d: %s   ", __LINE__, #cond);      \
                std::printf (__VA_ARGS__);                                 \
                std::printf ("\n"); }                                      \
        }                                                                  \
    } while (0)

static std::vector<juce::RangedAudioParameter*> allParams (PartimentoAudioProcessor& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base)) v.push_back (p);
    return v;
}
static int steps (juce::RangedAudioParameter* p)
{
    const auto& r = p->getNormalisableRange();
    return juce::roundToInt ((r.end - r.start) / juce::jmax (1.0f, r.interval)) + 1;
}
static void setIndex (juce::RangedAudioParameter* p, int i) { p->setValueNotifyingHost (p->convertTo0to1 (p->getNormalisableRange().start + (float) i)); }
static int getIndex (juce::RangedAudioParameter* p) { return juce::roundToInt (p->convertFrom0to1 (p->getValue()) - p->getNormalisableRange().start); }
static juce::RangedAudioParameter* get (PartimentoAudioProcessor& p, const juce::String& id) { return p.getValueTreeState().getParameter (id); }
static void set (PartimentoAudioProcessor& p, const juce::String& id, int value)
{
    auto* prm = get (p, id);
    prm->setValueNotifyingHost (prm->convertTo0to1 ((float) value));
}
static int value (PartimentoAudioProcessor& p, const juce::String& id) { return juce::roundToInt (get (p, id)->convertFrom0to1 (get (p, id)->getValue())); }

struct FakeHead final : juce::AudioPlayHead
{
    bool playing = false, looping = false;
    double ppq = 0.0, bpm = 120.0, loopStart = 0.0, loopEnd = 4.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setIsPlaying (playing);
        i.setPpqPosition (ppq);
        i.setBpm (bpm);
        i.setIsLooping (looping);
        i.setLoopPoints (LoopPoints { loopStart, loopEnd });
        return i;
    }
};

struct Out { long long at; int pos; juce::MidiMessage m; };

// A plugin in a pretend host, with the book kept on every note it sends.
struct Rig
{
    PartimentoAudioProcessor proc;
    FakeHead head;
    double sr;
    long long clock = 0;
    bool on[16][128] {};
    int problems = 0;
    std::vector<Out> notes;
    explicit Rig (double rate = 48000.0) : sr (rate)
    {
        proc.setPlayHead (&head);
        proc.setRateAndBufferSizeDetails (sr, 512);
        proc.prepareToPlay (sr, 512);
        // A new copy of the plugin picks a random Seed; the checks must be the same on every run, so each rig starts on one.
        set (proc, PtParams::seed, 4271);
    }
    void book (const juce::MidiMessage& m)
    {
        bool& s = on[m.getChannel() - 1][m.getNoteNumber()];
        if (m.isNoteOn()) { if (s) ++problems; s = true; }
        else              { if (! s) ++problems; s = false; }
    }
    std::vector<Out> run (int n, juce::MidiBuffer midi = {}, bool bypassed = false, bool keep = true)
    {
        juce::AudioBuffer<float> audio (0, n);
        if (bypassed) proc.processBlockBypassed (audio, midi);
        else          proc.processBlock (audio, midi);
        std::vector<Out> v;
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            v.push_back ({ clock + meta.samplePosition, meta.samplePosition, m });
            if (meta.samplePosition < 0 || meta.samplePosition > juce::jmax (0, n - 1)) ++problems;
            if (keep && m.isNoteOnOrOff()) { book (m); notes.push_back (v.back()); }
        }
        clock += n;
        if (head.playing) head.ppq += n * head.bpm / 60.0 / sr;
        return v;
    }
    void playTo (double ppq, int n = 512) { head.playing = true; while (head.ppq < ppq - 1e-9) run (n); }
    void stop() { head.playing = false; run (256); run (256); }
    int sounding() const { int c = 0; for (auto& ch : on) for (bool v : ch) c += v; return c; }
};

static std::vector<int> music (const std::vector<Out>& v, size_t from = 0)
{
    std::vector<int> r;
    for (size_t i = from; i < v.size(); ++i)
        if (v[i].m.isNoteOn()) { r.push_back (v[i].m.getChannel()); r.push_back (v[i].m.getNoteNumber()); r.push_back (v[i].m.getVelocity()); }
    return r;
}

static juce::MidiBuffer key (bool down, int note, int channel = 1, int at = 0, int velocity = 7)
{
    juce::MidiBuffer m;
    m.addEvent (down ? juce::MidiMessage::noteOn (channel, note, (juce::uint8) velocity) : juce::MidiMessage::noteOff (channel, note, (juce::uint8) 5), at);
    return m;
}

static juce::MemoryBlock save (PartimentoAudioProcessor& p) { juce::MemoryBlock mb; p.getStateInformation (mb); return mb; }
static std::unique_ptr<juce::XmlElement> savedXml (PartimentoAudioProcessor& p)
{
    const auto mb = save (p);
    return juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
}
static void load (PartimentoAudioProcessor& p, const juce::XmlElement& xml)
{
    juce::MemoryBlock mb;
    juce::AudioProcessor::copyXmlToBinary (xml, mb);
    p.setStateInformation (mb.getData(), (int) mb.getSize());
}

// ------------------------------------------------------------------------------------------------ 1 and 2: controls, projects

static juce::StringArray dumpLayout (PartimentoAudioProcessor& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 4) << ".." << juce::String (r.end, 4) << " step " << juce::String (r.interval, 4)
             << " | default " << juce::String (p->convertFrom0to1 (p->getDefaultValue()), 4);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) line << " | switch";
        lines.add (line);
    }
    return lines;
}

static const char* const kVersions[] = { "0.1.0", "0.2.0" };      // every version that shipped a golden list and state

static int goldenIndex (juce::RangedAudioParameter* p, int i)
{
    if (p->paramID == PtParams::newProgression) return 0;         // a button: never saved as pressed
    const int n = steps (p), def = juce::roundToInt (p->convertFrom0to1 (p->getDefaultValue()) - p->getNormalisableRange().start);
    int v = (i * 7 + 3) % n;
    if (v == def) v = (v + 1) % n;
    return v;
}

static void writeGoldenFiles (const juce::File& dir)
{   // writes the golden files of THIS version only, and never overwrites a version that already shipped
    Rig rig;
    auto& proc = rig.proc;
    const juce::String version (JucePlugin_VersionString);
    const auto layout = dir.getChildFile ("layout-" + version + ".txt"), state = dir.getChildFile ("state-" + version + ".xml");
    if (layout.existsAsFile() || state.existsAsFile()) { std::printf ("golden files for %s already exist: not touched\n", version.toRawUTF8()); return; }
    layout.replaceWithText (dumpLayout (proc).joinIntoString ("\n") + "\n", false, false, "\n");
    auto params = allParams (proc);
    for (int i = 0; i < (int) params.size(); ++i) setIndex (params[(size_t) i], goldenIndex (params[(size_t) i], i));
    // the saved project also holds the frozen voices' notes: play with the voices on, then set them as above
    for (int v = 0; v < pt::kVoices; ++v) set (proc, PtParams::voice[v].enabled, 1);
    rig.playTo (16.0);
    rig.stop();
    for (int i = 0; i < (int) params.size(); ++i) setIndex (params[(size_t) i], goldenIndex (params[(size_t) i], i));
    proc.setZoom (3);
    state.replaceWithText (savedXml (proc)->toString(), false, false, "\n");
    std::printf ("wrote %s and %s\n", layout.getFullPathName().toRawUTF8(), state.getFullPathName().toRawUTF8());
}

static void testControlsAndProjects (const juce::File& dir)
{
    {
        PartimentoAudioProcessor p;
        const auto ids = PtParams::allIds();
        const auto params = allParams (p);
        CHECK (ids.size() == PtParams::kNumControls && (int) params.size() == PtParams::kNumControls, "%d ids, %d controls", ids.size(), (int) params.size());
        std::set<juce::String> unique;
        for (int i = 0; i < ids.size() && i < (int) params.size(); ++i)
        {
            CHECK (ids[i] == params[(size_t) i]->paramID, "id %d: %s", i, ids[i].toRawUTF8());
            CHECK (ids[i].containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"), "plain id %s", ids[i].toRawUTF8());
            unique.insert (ids[i]);
        }
        CHECK ((int) unique.size() == ids.size(), "ids all different");
    }
    for (const char* version : kVersions)
    {
        PartimentoAudioProcessor fresh;
        const auto now = dumpLayout (fresh);
        juce::StringArray old;
        old.addLines (dir.getChildFile (juce::String ("layout-") + version + ".txt").loadFileAsString());
        old.removeEmptyStrings();
        CHECK (old.size() == PtParams::kNumControls, "reference list %s has %d controls", version, old.size());
        int same = 0;
        for (int i = 0; i < old.size() && i < now.size(); ++i)
        {
            if (old[i] == now[i]) ++same;
            else std::printf ("control %d differs from %s:\n   shipped: %s\n   now:     %s\n", i, version, old[i].toRawUTF8(), now[i].toRawUTF8());
        }
        CHECK (same == old.size() && now.size() >= old.size(), "%d of %d controls identical to %s", same, old.size(), version);
        std::printf ("control list: %d controls, %d identical to %s\n", now.size(), same, version);

        const auto xml = juce::parseXML (dir.getChildFile (juce::String ("state-") + version + ".xml"));
        CHECK (xml != nullptr && xml->getStringAttribute ("pluginVersion") == version, "golden project of %s readable", version);
        if (xml == nullptr) continue;
        Rig rig;
        load (rig.proc, *xml);
        auto params = allParams (rig.proc);
        int restored = 0;
        for (int i = 0; i < (int) params.size(); ++i) restored += getIndex (params[(size_t) i]) == goldenIndex (params[(size_t) i], i) ? 1 : 0;
        CHECK (restored == (int) params.size(), "%d of %d controls restored from the %s project", restored, (int) params.size(), version);
        CHECK (rig.proc.getZoom() == 3, "window size restored");
        const auto held = xml->getStringAttribute ("heldNotes"), loop = xml->getStringAttribute ("keptLoop");
        CHECK (held.isNotEmpty(), "%s: held notes in the golden project", version);
        CHECK (juce::String (version) == "0.1.0" ? loop.isEmpty() : loop.isNotEmpty(), "%s: kept loop in the golden project", version);
        auto kept = [&] (const char* when)
        {
            const auto again = savedXml (rig.proc);
            CHECK (again->getStringAttribute ("heldNotes") == held, "%s: held notes kept %s", version, when);
            CHECK (again->getStringAttribute ("keptLoop") == loop, "%s: loop kept %s (%s)", version, when, again->getStringAttribute ("keptLoop").toRawUTF8());
        };
        kept ("when saved again at once");
        rig.playTo (4.0);
        CHECK (rig.notes.empty(), "the golden project has every voice switched off: silent");
        kept ("after playing");
        rig.stop();
        // its four frozen voices sound their held notes: moved by their Octave controls, and with those at 0 exactly as saved
        const auto notes = juce::StringArray::fromTokens (held, ",", "");
        for (const bool plain : { false, true })
        {
            Rig r;
            load (r.proc, *xml);
            for (int v = 0; v < pt::kVoices; ++v)
            {
                set (r.proc, PtParams::voice[v].enabled, 1);
                if (plain) set (r.proc, PtParams::octave[v], 2);       // (index 2: no shift)
            }
            if (plain) for (auto* id : { PtParams::cyclePasses, PtParams::phraseCadence, PtParams::loopChords, PtParams::swing }) set (r.proc, id, 0);
            set (r.proc, PtParams::outputMode, 1);
            r.playTo (32.0);
            int voiced = 0;
            for (int v = 0; v < pt::kVoices; ++v)
            {
                if (v >= notes.size() || notes[v].getIntValue() < 0) continue;
                const int want = pt::shifted (notes[v].getIntValue(), getIndex (get (r.proc, PtParams::octave[v])) - 2);
                int count = 0, other = 0;
                for (const auto& o : r.notes)
                    if (o.m.isNoteOn() && o.m.getChannel() == v + 1) { ++count; other += o.m.getNoteNumber() != want; }
                CHECK (count > 0 && other == 0, "%s: voice %d plays its held note as %d (%d notes, %d others)", version, v, want, count, other);
                ++voiced;
            }
            CHECK (voiced == 4, "four held notes (%d)", voiced);
            r.stop();
            CHECK (r.sounding() == 0 && r.problems == 0, "and stops cleanly (%d)", r.problems);
        }
        std::printf ("project saved by %s: %d of %d controls restored, held notes%s restored and played\n", version, restored, (int) params.size(),
                     loop.isEmpty() ? "" : " and kept loop");
    }
}

// ------------------------------------------------------------------------------------------------ 3 and 4: flags, MIDI

struct EngineLog final : pt::Sink
{
    long long clock = 0;
    std::vector<std::array<long long, 4>> v;
    void note (int offset, double, bool on, int channel, int pitch, int velocity) override { v.push_back ({ clock + offset, on ? velocity : 0, channel, pitch }); }
};

static void testMidi()
{
    {
        PartimentoAudioProcessor proc;
        CHECK (proc.isMidiEffect() && proc.acceptsMidi() && proc.producesMidi(), "MIDI effect, MIDI in and out");
        CHECK (proc.getBusCount (true) == 0 && proc.getBusCount (false) == 0, "no audio buses");
        CHECK (proc.getLatencySamples() == 0 && proc.getTailLengthSeconds() <= 0.0, "no latency, no tail");
        CHECK (proc.getName() == "Partimento", "name");
    }
    // The plugin sends exactly what the engine sends: same samples, same notes, keys included, extras and cycles too.
    // With the extras at their defaults, it also sends exactly what the 0.1.0 engine would.
    std::mt19937 g (5);
    long long compared = 0, asBefore = 0;
    for (const double sr : { 44100.0, 48000.0, 96000.0 })
        for (int run = 0; run < 40; ++run)
        {
            const bool extras = run >= 20;
            Rig rig (sr);
            auto engine = std::make_unique<pt::Engine>();
            EngineLog log;
            rig.head.playing = true;
            rig.head.bpm = 60 + (int) (g() % 150);
            set (rig.proc, PtParams::seed, 1 + (int) (g() % 9999));
            set (rig.proc, PtParams::rate, (int) (g() % 7));
            set (rig.proc, PtParams::scale, (int) (g() % 28));
            set (rig.proc, PtParams::target, (int) (g() % 5));
            set (rig.proc, PtParams::outputMode, (int) (g() % 2));
            auto shuffleExtras = [&]
            {
                if (! extras) return;
                set (rig.proc, PtParams::cyclePasses, (int) (g() % 2));
                set (rig.proc, PtParams::phraseCadence, (int) (g() % 4));
                set (rig.proc, PtParams::loopChords, (int) (g() % 5));
                set (rig.proc, PtParams::swing, (int) (g() % 76));
                for (auto* id : PtParams::octave) set (rig.proc, id, (int) (g() % 5));
            };
            shuffleExtras();
            if (run % 2) { rig.head.looping = true; rig.head.loopStart = (double) (g() % 8); rig.head.loopEnd = rig.head.loopStart + 4.0 + (double) (g() % 20); }
            PtParams::Reader reader (rig.proc.getValueTreeState());
            auto old = std::make_unique<pt010::Engine>();
            struct OldLog final : pt010::Sink
            {
                long long clock = 0;
                std::vector<std::array<long long, 4>> v;
                void note (int offset, double, bool on, int channel, int pitch, int velocity) override { v.push_back ({ clock + offset, on ? velocity : 0, channel, pitch }); }
            } oldLog;
            static constexpr int sizes[6] = { 1, 16, 64, 512, 1024, 4096 };
            const int fixed = run % 20 < 6 ? sizes[run % 20] : 0;
            std::vector<int> down;
            for (int i = 0; i < 900; ++i)
            {
                const int n = fixed > 0 ? fixed : 1 + (int) (g() % 2048);
                if (g() % 200 == 0) rig.head.playing = ! rig.head.playing;
                if (g() % 60 == 0) shuffleExtras();
                juce::MidiBuffer in;
                std::vector<pt::Command> commands;
                if (g() % 20 == 0)
                {
                    const int at = (int) (g() % (unsigned) n);
                    if (! down.empty() && g() % 2)
                    {
                        in.addEvent (juce::MidiMessage::noteOff (1, down.back()), at);
                        commands.push_back ({ pt::Command::Type::KeyUp, at, 0, down.back(), 0 });
                        down.pop_back();
                    }
                    else
                    {
                        const int k = 36 + (int) (g() % 48);
                        down.push_back (k);
                        in.addEvent (juce::MidiMessage::noteOn (1, k, (juce::uint8) 90), at);
                        commands.push_back ({ pt::Command::Type::KeyDown, at, 0, k, 90 });
                    }
                }
                pt::Block b;
                b.playing = rig.head.playing; b.havePosition = true; b.ppq = rig.head.ppq; b.bpm = rig.head.bpm; b.sampleRate = sr; b.numSamples = n;
                b.looping = rig.head.looping; b.loopStart = rig.head.loopStart; b.loopEnd = rig.head.loopEnd;
                log.clock = rig.clock;
                const pt::Params p = reader.read();
                engine->process (p, b, commands.data(), (int) commands.size(), log);
                if (! extras)
                {
                    pt010::Params q;
                    q.root = p.root; q.scale = p.scale; q.rhythm = p.rhythm; q.cadence = p.cadence; q.rate = p.rate; q.activity = p.activity;
                    q.ornament = p.ornament; q.spread = p.spread; q.outputMode = p.outputMode; q.target = p.target; q.seed = p.seed; q.fromSeed = p.fromSeed;
                    for (int v = 0; v < 4; ++v) q.voice[v] = { p.voice[v].enabled, p.voice[v].freeze, p.voice[v].velocity, p.voice[v].variance, p.voice[v].gate };
                    pt010::Block c;
                    c.playing = b.playing; c.havePosition = true; c.ppq = b.ppq; c.bpm = b.bpm; c.sampleRate = sr; c.numSamples = n;
                    c.looping = b.looping; c.loopStart = b.loopStart; c.loopEnd = b.loopEnd;
                    std::vector<pt010::Command> theirs;
                    for (const auto& m : commands) theirs.push_back ({ (pt010::Command::Type) (int) m.type, m.offset, m.channel, m.key, m.velocity });
                    oldLog.clock = rig.clock;
                    old->process (q, c, theirs.data(), (int) theirs.size(), oldLog);
                }
                rig.run (n, in);
                if (rig.head.looping && rig.head.ppq >= rig.head.loopEnd && rig.head.ppq < rig.head.loopEnd + 2.0)
                    rig.head.ppq = rig.head.loopStart + (i % 2 ? rig.head.ppq - rig.head.loopEnd : 0.0);
            }
            if (! extras)
            {
                CHECK (oldLog.v == log.v && log.v.size() == rig.notes.size(), "extras at their defaults: as 0.1.0 (%d notes, then %d)", (int) rig.notes.size(), (int) oldLog.v.size());
                asBefore += (long long) oldLog.v.size();
            }
            CHECK (log.v.size() == rig.notes.size(), "plugin %d events, engine %d", (int) rig.notes.size(), (int) log.v.size());
            for (size_t i = 0; i < std::min (log.v.size(), rig.notes.size()); ++i)
            {
                const auto& o = rig.notes[i];
                CHECK (o.at == log.v[i][0] && (o.m.isNoteOn() ? o.m.getVelocity() : 0) == log.v[i][1] && o.m.getChannel() == log.v[i][2]
                           && o.m.getNoteNumber() == log.v[i][3], "event %d differs", (int) i);
                ++compared;
            }
        }
    std::printf ("plugin = engine: %lld notes on and off at the same samples, same channels (half of the runs with the extras)\n", compared);
    std::printf ("plugin with the extras at their defaults = 0.1.0 engine: %lld notes, none different\n", asBefore);
    CHECK (compared > 5000 && asBefore > 2000, "enough compared");

    // Other MIDI passes through unchanged and in order, playing or stopped; notes played in are used and kept
    for (bool playing : { true, false })
    {
        Rig a;
        if (playing) a.playTo (4.0);
        juce::MidiBuffer in;
        const juce::uint8 sysex[] = { 0x7d, 1, 2, 3 };
        const std::vector<juce::MidiMessage> other = {
            juce::MidiMessage::controllerEvent (3, 1, 64), juce::MidiMessage::pitchWheel (3, 9000), juce::MidiMessage::channelPressureChange (3, 50),
            juce::MidiMessage::programChange (3, 7), juce::MidiMessage::aftertouchChange (3, 60, 9), juce::MidiMessage::controllerEvent (3, 64, 127),
            juce::MidiMessage::controllerEvent (16, 64, 0), juce::MidiMessage::createSysExMessage (sysex, 4) };
        for (size_t i = 0; i < other.size(); ++i) in.addEvent (other[i], 10 * (int) (i + 1));
        size_t passed = 0;
        for (auto& o : a.run (512, in))
            if (! o.m.isNoteOnOrOff())
            {
                CHECK (passed < other.size() && o.pos == 10 * (int) (passed + 1) && o.m.getRawDataSize() == other[passed].getRawDataSize()
                           && std::equal (o.m.getRawData(), o.m.getRawData() + o.m.getRawDataSize(), other[passed].getRawData()), "message %d unchanged, in order", (int) passed);
                ++passed;
            }
        CHECK (passed == other.size(), "%d of %d other messages passed on", (int) passed, (int) other.size());
    }
    for (int target = 0; target <= 4; ++target)
    {
        Rig c;
        set (c.proc, PtParams::target, target);
        set (c.proc, PtParams::outputMode, 1);
        c.playTo (4.1);
        const auto on = c.run (512, key (true, 23, 5, 3, 101), false, false);
        int own = 0, passed = 0;
        for (auto& o : on)
            if (o.m.isNoteOnOrOff())
            {
                passed += o.m.getChannel() == 5 ? 1 : 0;
                c.book (o.m);
                if (target > 0 && o.m.isNoteOn() && o.m.getNoteNumber() == 23) own += o.m.getChannel() == target && o.m.getVelocity() == 101 && o.pos == 3 ? 1 : 0;
            }
        CHECK (passed == 0, "the note played in is not passed on");
        if (target > 0) CHECK (own == 1, "target %d: the voice plays it, at its moment, with its velocity", target);
        for (auto& o : c.run (512, key (false, 23, 5), false, false))
            if (o.m.isNoteOnOrOff()) { CHECK (o.m.getChannel() != 5, "nor its release"); c.book (o.m); }
        c.stop();
        CHECK (c.sounding() == 0 && c.problems == 0, "target %d: clean (%d)", target, c.problems);
    }
    {   // stopped, with a voice chosen: the note sounds while the key is held
        Rig r;
        set (r.proc, PtParams::target, 3);
        r.run (64, key (true, 52, 1, 9, 77));
        CHECK (r.sounding() == 1 && r.notes.size() == 1 && r.notes[0].m.getNoteNumber() == 52 && r.notes[0].m.getVelocity() == 77, "stopped: sounds");
        for (int i = 0; i < 100; ++i) r.run (512);
        CHECK (r.sounding() == 1, "while held");
        r.run (64, key (false, 52));
        CHECK (r.sounding() == 0 && r.problems == 0, "and no longer");
    }
    {   // a new progression from a played key
        Rig a, b;
        a.playTo (4.1); b.playTo (4.1);
        a.run (512, key (true, 60)); b.run (512);
        a.run (512, key (false, 60)); b.run (512);
        a.playTo (40.0); b.playTo (40.0);
        CHECK (music (a.notes) != music (b.notes), "with no voice chosen, a key starts a new progression");
    }
    Rig d;
    juce::MidiBuffer stray;
    stray.addEvent (juce::MidiMessage::noteOff (7, 40), 3);
    int through = 0;
    for (auto& o : d.run (64, stray, false, false)) through += o.m.isNoteOff() && o.m.getChannel() == 7 ? 1 : 0;
    CHECK (through == 1, "a release whose press the plugin never saw passes on");
}

// ------------------------------------------------------------------------------------------------ 5: Seed, On Play, buttons

static std::vector<int> fromTop (Rig& r, double to = 32.0)
{
    const size_t first = r.notes.size();
    r.head.ppq = 0.0;
    r.playTo (to);
    auto m = music (r.notes, first);
    r.stop();
    return m;
}

static void testSeed()
{
    Rig a;
    const auto tune = fromTop (a);
    CHECK (tune.size() > 150, "plays on its defaults (%d)", (int) tune.size() / 3);
    std::set<int> voicesAt0;
    for (const auto& o : a.notes) if (o.m.isNoteOn() && o.at == a.notes[0].at) voicesAt0.insert (o.m.getNoteNumber());
    CHECK (voicesAt0.size() >= 3, "the first chord at once");
    CHECK (fromTop (a) == tune, "From Seed: the same music on the next Play");
    const auto saved = save (a.proc);
    Rig b;
    b.proc.setStateInformation (saved.getData(), (int) saved.getSize());
    CHECK (value (b.proc, PtParams::seed) == 4271, "Seed saved with the project");
    CHECK (fromTop (b) == tune, "a reopened project plays the same music");
    set (a.proc, PtParams::onPlay, 1);
    CHECK (fromTop (a) != tune, "Carry On moves on");

    int distinct = 0, previous = -1;
    for (int i = 0; i < 12; ++i) { PartimentoAudioProcessor p; const int s = value (p, PtParams::seed); distinct += s != previous ? 1 : 0; previous = s; }
    CHECK (distinct >= 8, "new copies pick their own Seed (%d changes in 12)", distinct);
    const int before = value (a.proc, PtParams::seed);
    a.proc.newSeed();
    CHECK (value (a.proc, PtParams::seed) != before, "NEW SEED picks another");

    // New Progression: once per switch-on, never from loading a project
    auto pressed = [] (std::function<void (Rig&)> what)
    {
        Rig r;
        r.playTo (4.1);
        what (r);
        r.playTo (24.0);
        return music (r.notes);
    };
    const auto none = pressed ([] (Rig&) {});
    const auto once = pressed ([] (Rig& r) { set (r.proc, PtParams::newProgression, 1); r.run (512); set (r.proc, PtParams::newProgression, 0); });
    const auto held = pressed ([] (Rig& r) { set (r.proc, PtParams::newProgression, 1); r.run (512); set (r.proc, PtParams::newProgression, 1); });
    const auto quick = pressed ([] (Rig& r) { set (r.proc, PtParams::newProgression, 1); set (r.proc, PtParams::newProgression, 0); r.run (512); });
    CHECK (once != none, "New Progression acts");
    CHECK (quick == once, "also a press shorter than a block");
    CHECK (held == once, "once, however long it stays down");
    const auto loaded = pressed ([] (Rig& r) {
        auto xml = savedXml (r.proc);
        for (auto* e : xml->getChildIterator()) if (e->getStringAttribute ("id") == PtParams::newProgression) e->setAttribute ("value", 1.0);
        load (r.proc, *xml); });
    CHECK (loaded == none, "opening a project saved with the button down does not press it");

    // the Loop Chords loop is saved with the project and comes back
    for (int which = 1; which <= 4; ++which)
    {
        Rig r;
        set (r.proc, PtParams::loopChords, which);
        set (r.proc, PtParams::harmonicRhythm, 1);
        CHECK (savedXml (r.proc)->getStringAttribute ("keptLoop").isEmpty(), "nothing heard: no loop saved");
        r.playTo (50.0); r.stop();
        const auto loop = savedXml (r.proc)->getStringAttribute ("keptLoop");
        CHECK (juce::StringArray::fromTokens (loop, ",", "").size() == pt::kLoopChords[which] + 1, "loop of %d saved (%s)", pt::kLoopChords[which], loop.toRawUTF8());
        const auto mb = save (r.proc);
        const auto again = fromTop (r, 64.0);
        Rig n;
        n.proc.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (savedXml (n.proc)->getStringAttribute ("keptLoop") == loop, "saved again before it has run");
        CHECK (fromTop (n, 64.0) == again, "loop of %d: a reopened project plays the same music", pt::kLoopChords[which]);
        Rig m;                                            // loaded into a plugin that has been playing something else
        set (m.proc, PtParams::seed, 99); set (m.proc, PtParams::loopChords, 2);
        m.playTo (40.0); m.stop();
        m.proc.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (fromTop (m, 64.0) == again, "loop of %d: also over an earlier one", pt::kLoopChords[which]);
        Rig other;
        other.proc.setStateInformation (mb.getData(), (int) mb.getSize());
        set (other.proc, PtParams::loopChords, 0);
        CHECK (savedXml (other.proc)->getStringAttribute ("keptLoop").isEmpty(), "Loop Chords Off: no loop saved");
        set (r.proc, PtParams::newProgression, 1); r.run (512); set (r.proc, PtParams::newProgression, 0);
        CHECK (savedXml (r.proc)->getStringAttribute ("keptLoop").isEmpty(), "New Progression drops it");
    }

    // a frozen voice's note is saved with the project and comes back
    for (int v = 0; v < 4; ++v)
    {
        Rig r;
        set (r.proc, PtParams::outputMode, 1);
        CHECK (savedXml (r.proc)->getStringAttribute ("heldNotes").isEmpty(), "nothing frozen: nothing saved");
        r.playTo (9.0);
        set (r.proc, PtParams::voice[v].freeze, 1);
        r.playTo (20.0); r.stop();
        int note = -1;
        for (const auto& o : r.notes) if (o.m.isNoteOn() && o.m.getChannel() == v + 1) note = o.m.getNoteNumber();
        const auto held4 = juce::StringArray::fromTokens (savedXml (r.proc)->getStringAttribute ("heldNotes"), ",", "");
        CHECK (held4.size() == 4 && held4[v].getIntValue() == note, "voice %d: its note %d is saved (%s)", v, note, held4.joinIntoString (",").toRawUTF8());
        for (int other = 0; other < 4; ++other) if (other != v) CHECK (held4[other].getIntValue() == -1, "only frozen voices");
        const auto mb = save (r.proc);
        Rig n;
        n.proc.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (savedXml (n.proc)->getStringAttribute ("heldNotes") == held4.joinIntoString (","), "saved again before it has run");
        n.playTo (24.0); n.stop();
        int count = 0, other = 0;
        for (const auto& o : n.notes) if (o.m.isNoteOn() && o.m.getChannel() == v + 1) { ++count; other += o.m.getNoteNumber() != note; }
        CHECK (count > 2 && other == 0, "voice %d: a reopened project holds it (%d notes, %d others)", v, count, other);
        // loaded into a plugin that has already been playing something else
        Rig m;
        set (m.proc, PtParams::seed, 99); set (m.proc, PtParams::keyRoot, 6);
        m.playTo (8.0); m.stop();
        const size_t from = m.notes.size();
        m.proc.setStateInformation (mb.getData(), (int) mb.getSize());
        m.head.ppq = 0.0; m.playTo (24.0); m.stop();
        other = 0;
        for (size_t i = from; i < m.notes.size(); ++i) if (m.notes[i].m.isNoteOn() && m.notes[i].m.getChannel() == v + 1) other += m.notes[i].m.getNoteNumber() != note;
        CHECK (other == 0, "voice %d: also over an earlier tune", v);
    }
}

// ------------------------------------------------------------------------------------------------ 6 and 7: nothing stuck

static void testStops()
{
    auto sustained = [] (Rig& r) { for (auto& v : PtParams::voice) set (r.proc, v.gate, 100); set (r.proc, PtParams::activity, 0); r.playTo (5.1, 128);
                                   CHECK (r.sounding() > 0, "notes sounding"); };
    { Rig r; sustained (r); r.stop(); CHECK (r.sounding() == 0 && r.problems == 0, "stop"); }
    { Rig r; sustained (r); r.proc.reset(); r.head.playing = false; r.run (64); CHECK (r.sounding() == 0, "reset"); }
    { Rig r; sustained (r); r.proc.releaseResources(); r.proc.prepareToPlay (48000.0, 512); r.head.playing = false; r.run (64); CHECK (r.sounding() == 0, "released and prepared again"); }
    { Rig r; sustained (r); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::allNotesOff (1), 0); r.head.playing = false; r.run (64, m); CHECK (r.sounding() == 0, "All Notes Off"); }
    { Rig r; sustained (r); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::allSoundOff (4), 0); r.run (64, m); CHECK (r.problems == 0, "All Sound Off"); r.stop(); CHECK (r.sounding() == 0, "clean"); }
    { Rig r; sustained (r); r.run (128, {}, true); CHECK (r.sounding() == 0, "bypass"); r.playTo (12.0); r.stop(); CHECK (r.sounding() == 0 && r.problems == 0, "and back"); }
    { Rig r; sustained (r); r.head.ppq = 40.0; r.playTo (41.0, 128); r.stop(); CHECK (r.sounding() == 0 && r.problems == 0, "jump"); }
    { Rig r; r.head.looping = true; r.head.playing = true;
      for (int i = 0; i < 3000; ++i) { r.run (480); if (r.head.ppq >= r.head.loopEnd - 1e-9) r.head.ppq = r.head.loopStart; }
      r.stop(); CHECK (r.sounding() == 0 && r.problems == 0 && r.notes.size() > 200, "cycle"); }
    { Rig r; r.head.playing = false; for (int i = 0; i < 200; ++i) r.run (512); CHECK (r.notes.empty(), "silent while stopped"); }
    { Rig r; set (r.proc, PtParams::swing, 75); set (r.proc, PtParams::rate, 1); for (auto* id : PtParams::octave) set (r.proc, id, 4); sustained (r);
      for (auto* id : PtParams::octave) set (r.proc, id, 0);
      r.run (128); r.stop(); CHECK (r.sounding() == 0 && r.problems == 0, "swing and Octave changed, then stop"); }
    { Rig r; r.head.looping = true; r.head.playing = true; set (r.proc, PtParams::cyclePasses, 1); set (r.proc, PtParams::swing, 75); set (r.proc, PtParams::loopChords, 2);
      for (auto& v : PtParams::voice) set (r.proc, v.gate, 100);
      for (int i = 0; i < 3000; ++i) { r.run (480); if (r.head.ppq >= r.head.loopEnd - 1e-9) r.head.ppq = r.head.loopStart; }
      r.stop(); CHECK (r.sounding() == 0 && r.problems == 0 && r.notes.size() > 200, "a repeating cycle with swing and a loop"); }
    { Rig r; sustained (r); const auto mb = save (r.proc); r.proc.setStateInformation (mb.getData(), (int) mb.getSize()); r.playTo (12.0); r.stop();
      CHECK (r.sounding() == 0 && r.problems == 0, "a project reloaded while playing"); }
}

static void testAutomation()
{
    Rig r;
    auto params = allParams (r.proc);
    for (auto* p : params) for (int i = 0; i < juce::jmin (steps (p), 150); ++i) { setIndex (p, i); r.run (64); }
    CHECK (r.notes.empty(), "stopped: moving every control sends no notes (%d)", (int) r.notes.size());
    for (auto* p : params) p->setValueNotifyingHost (p->getDefaultValue());
    r.head.playing = true;
    for (int pass = 0; pass < 2; ++pass)
        for (auto* p : params)
        {
            for (int i = 0; i < steps (p); i += juce::jmax (1, steps (p) / 120)) { setIndex (p, i); r.run (pass == 0 ? 512 : 4096); }
            p->setValueNotifyingHost (p->getDefaultValue());
        }
    r.stop();
    CHECK (r.sounding() == 0 && r.problems == 0, "playing: automating every control leaves nothing stuck (%d sounding, %d problems)", r.sounding(), r.problems);
    CHECK (r.notes.size() > 1000, "and it played (%d)", (int) r.notes.size());
    std::printf ("automation of all %d controls: nothing stuck\n", (int) params.size());
}

static void fuzz (bool withBypass, unsigned seed)
{
    std::mt19937 g (seed);
    auto roll = [&] (int n) { return (int) (g() % (unsigned) n); };
    Rig r;
    auto params = allParams (r.proc);
    long long blocks = 0;
    for (int i = 0; i < 40000; ++i, ++blocks)
    {
        if (roll (8) == 0) { auto* p = params[(size_t) roll ((int) params.size())]; setIndex (p, roll (steps (p))); }
        if (roll (50) == 0) for (auto& v : PtParams::voice) set (r.proc, v.enabled, roll (4) != 0);
        if (roll (40) == 0) r.head.playing = ! r.head.playing;
        if (roll (60) == 0) r.head.ppq = roll (200) * 0.25 + (roll (2) ? 0.0 : roll (1000) / 1000.0);
        if (roll (100) == 0) { r.head.looping = ! r.head.looping; r.head.loopStart = roll (8); r.head.loopEnd = r.head.loopStart + 1 + roll (8); }
        if (roll (90) == 0) r.proc.reset();
        if (roll (700) == 0) { const auto mb = save (r.proc); r.proc.setStateInformation (mb.getData(), (int) mb.getSize()); }
        const int n = roll (30) == 0 ? roll (2) : 2 + roll (2048);
        juce::MidiBuffer in;
        if (roll (12) == 0)
        {
            const int at = roll (juce::jmax (1, n));
            switch (roll (6))
            {
                case 0: case 1: in.addEvent (juce::MidiMessage::noteOn (1 + roll (3), 40 + roll (12) * 3, (juce::uint8) (1 + roll (127))), at); break;
                case 2: case 3: in.addEvent (juce::MidiMessage::noteOff (1 + roll (3), 40 + roll (12) * 3, (juce::uint8) 5), at); break;    // (the plugin's own releases have velocity 0)
                case 4: in.addEvent (juce::MidiMessage::allNotesOff (1), at); break;
                default: in.addEvent (juce::MidiMessage::controllerEvent (1, 64, roll (128)), at); break;
            }
        }
        const bool bypassed = withBypass && roll (30) == 0;
        // notes played in and passed through (bypass, unknown releases) are not the plugin's: keep them off the book
        auto out = r.run (n, in, bypassed, false);
        std::vector<bool> used (out.size(), false);
        for (const auto meta : in)
        {
            const auto m = meta.getMessage();
            if (! m.isNoteOnOrOff()) continue;
            for (size_t k = 0; k < out.size(); ++k)
                if (! used[k] && out[k].pos == meta.samplePosition && (bypassed || m.isNoteOff())
                    && out[k].m.getRawDataSize() == 3 && std::equal (m.getRawData(), m.getRawData() + 3, out[k].m.getRawData())) { used[k] = true; break; }
        }
        for (size_t k = 0; k < out.size(); ++k)
            if (! used[k] && out[k].m.isNoteOnOrOff()) r.book (out[k].m);
        CHECK (r.sounding() == r.proc.soundingCount(), "block %d: %d sounding, the plugin thinks %d", i, r.sounding(), r.proc.soundingCount());
        if (r.head.looping && r.head.ppq >= r.head.loopEnd && r.head.ppq < r.head.loopEnd + 1.0) r.head.ppq = r.head.loopStart;
    }
    r.stop();
    CHECK (r.sounding() == 0 && r.problems == 0, "fuzz: %d sounding, %d problems", r.sounding(), r.problems);
    std::printf ("stuck-note fuzz through the plugin%s: %lld blocks, nothing left sounding\n", withBypass ? " with bypass" : "", blocks);
}

// ------------------------------------------------------------------------------------------------ 8: the panel

// The texts a component (and what is inside it) draws, in panel coordinates.
static std::vector<TextLog::Entry> textsOf (PartimentoPanel& panel, juce::Component& c)
{
    std::vector<TextLog::Entry> log;
    panel.setStored (false);
    TextLog::open() = &log;
    c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    TextLog::open() = nullptr;
    panel.setStored (true);
    for (auto& e : log)
        if (e.owner != &panel) e.box = e.box + panel.getLocalPoint (e.owner, juce::Point<float>());
    // the lit chord covers the unlit one in the stored row: only what can be seen counts
    auto& light = panel.getChordNow().getLight();
    if (light.isVisible())
    {
        const auto covered = panel.getLocalArea (&light, light.getLocalBounds()).toFloat();
        log.erase (std::remove_if (log.begin(), log.end(), [&] (const TextLog::Entry& t)
                       { return t.owner == &panel.getChordNow().getRow() && covered.contains (t.box.getCentre()); }), log.end());
    }
    return log;
}

static void checkLog (PartimentoPanel& panel, const std::vector<TextLog::Entry>& log, const char* what)
{
    const juce::Rectangle<float> whole (0, 0, PartimentoPanel::W, PartimentoPanel::H);
    for (size_t i = 0; i < log.size(); ++i)
    {
        const auto& a = log[i];
        CHECK (whole.reduced (4.0f).contains (a.box), "%s: '%s' inside the panel", what, a.text.toRawUTF8());
        if (a.owner != &panel.getBackdrop())    // a text inside a control or view fits inside it
        {
            const auto room = panel.getLocalArea (a.owner, a.owner->getLocalBounds()).toFloat();
            CHECK (a.box.getX() >= room.getX() - 0.5f && a.box.getRight() <= room.getRight() + 0.5f
                       && a.box.getY() >= room.getY() - 1.0f && a.box.getBottom() <= room.getBottom() + 1.0f,
                   "%s: '%s' (%.0f to %.0f, %.0f to %.0f) fits its place (%.0f to %.0f, %.0f to %.0f)", what, a.text.toRawUTF8(),
                   a.box.getX(), a.box.getRight(), a.box.getY(), a.box.getBottom(), room.getX(), room.getRight(), room.getY(), room.getBottom());
            if (auto* box = dynamic_cast<const juce::ComboBox*> (a.owner))
                CHECK (a.box.getWidth() <= PtLookAndFeel::comboRoom (box->getWidth()), "%s: menu text '%s' %.0f clear of the arrow", what, a.text.toRawUTF8(), a.box.getWidth());
        }
        for (size_t j = i + 1; j < log.size(); ++j)
            CHECK (! a.box.reduced (0.3f).intersects (log[j].box.reduced (0.3f)), "%s: '%s' touches '%s'", what, a.text.toRawUTF8(), log[j].text.toRawUTF8());
        // nothing sits on a section frame's line
        for (const juce::Rectangle<float> f : { juce::Rectangle<float> (14, 60, 230, 146), { 260, 60, 464, 146 }, { 740, 60, 206, 278 }, { 14, 222, 230, 116 },
                                                { 260, 222, 464, 116 }, { 14, 360, 932, 266 }, { 14, 648, 318, 94 }, { 348, 648, 598, 94 } })
            if (a.box.getCentreY() > f.getY() + 8.0f)
                CHECK (! f.intersects (a.box) || f.reduced (1.0f).contains (a.box), "%s: '%s' crosses a frame", what, a.text.toRawUTF8());
    }
}

static int checkTexts (PartimentoAudioProcessorEditor& ed, const char* what)
{
    auto& panel = ed.getPanel();
    panel.refresh();
    const auto log = textsOf (panel, ed);
    CHECK (log.size() > 80, "%s: %d texts drawn", what, (int) log.size());
    checkLog (panel, log, what);
    return (int) log.size();
}

static juce::String dimmed (PartimentoPanel& panel)
{
    juce::StringArray a;
    for (auto* c : panel.controls()) if (isDim (*c)) a.add (c->getComponentID());
    a.sort (false);
    return a.joinIntoString (" ");
}

static void testPanel()
{
    using namespace PtStyle;
    const float tw = titleWidth();
    CHECK (tw > 150.0f && tw <= titleRight - titleLeft, "title width %.1f fits %.0f", tw, titleRight - titleLeft);
    std::printf ("title \"PARTIMENTO\": %.1f of %.0f panel units\n", tw, titleRight - titleLeft);

    for (int z : { 0, 1, 2, 3, 5 })
    {
        Rig r;
        r.proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> e (r.proc.createEditorAndMakeActive());
        const float s = (float) PartimentoAudioProcessor::kZoomPercent[z] / 100.0f;
        CHECK (e->getWidth() == juce::roundToInt (960 * s) && e->getHeight() == juce::roundToInt (756 * s), "zoom %d: %dx%d", z, e->getWidth(), e->getHeight());
        const auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        int inside = 0, spill = 0, first = 100000, last = 0;
        for (int y = (int) (8 * s); y < (int) (44 * s); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * s); x < (int) (titleRight * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) { ++inside; first = std::min (first, x); last = std::max (last, x); }
            for (int x = (int) std::ceil ((ornamentLeftEnd + 1.0f) * s); x < (int) ((titleLeft - 0.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * s); x < (int) ((ornamentRightStart - 1.0f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
        }
        const float centre = (float) (first + last) * 0.5f / s;
        CHECK (inside > 100 && spill == 0, "zoom %.0f%%: title drawn between its ornaments (%d lit pixels inside, %d outside)", s * 100, inside, spill);
        CHECK (std::abs (centre - 480.0f) < 3.0f, "zoom %.0f%%: title in the middle (%.1f)", s * 100, centre);
        std::printf ("title at %.0f%%: drawn from %.1f to %.1f panel units, ornaments end at %.0f and start at %.0f\n", s * 100, first / s, last / s, ornamentLeftEnd, ornamentRightStart);
        r.proc.editorBeingDeleted (e.get());
    }

    Rig r;
    std::unique_ptr<juce::AudioProcessorEditor> e (r.proc.createEditorAndMakeActive());
    auto* ed = dynamic_cast<PartimentoAudioProcessorEditor*> (e.get());
    auto& panel = ed->getPanel();
    CHECK (panel.getBackdrop().getCachedComponentImage() != nullptr, "the fixed artwork is a stored picture");
    CHECK (panel.getChordNow().getRow().getCachedComponentImage() != nullptr, "the row of chords is a stored picture");

    // controls: inside the panel, none on top of another, every parameter has one
    const auto controls = panel.controls();
    for (size_t i = 0; i < controls.size(); ++i)
    {
        CHECK (panel.getLocalBounds().contains (controls[i]->getBounds()), "%s inside the panel", controls[i]->getComponentID().toRawUTF8());
        for (size_t j = i + 1; j < controls.size(); ++j)
            CHECK (! controls[i]->getBounds().intersects (controls[j]->getBounds()), "%s overlaps %s", controls[i]->getComponentID().toRawUTF8(), controls[j]->getComponentID().toRawUTF8());
    }
    for (const auto& id : PtParams::allIds()) CHECK (panel.control (id) != nullptr, "a control for %s", id.toRawUTF8());
    for (const auto& area : panel.liveAreas())
        for (auto* c : controls) CHECK (! area.intersects (c->getBounds()), "live area over %s", c->getComponentID().toRawUTF8());

    // what the panel shows while it plays
    r.run (64);
    int seen = checkTexts (*ed, "first load");
    CHECK (panel.getChordNow().litDegree() < 0 && ! panel.getVoiceNow (0).isSounding(), "first load: nothing lit");
    set (r.proc, PtParams::outputMode, 1);
    for (int beat = 1; beat <= 40; ++beat)
    {
        r.playTo (beat * 0.9, 128);
        panel.refresh();
        PartimentoDisplay::Snapshot s;
        CHECK (r.proc.getDisplay().read (s), "readable");
        CHECK (panel.getChordNow().litDegree() == s.degree, "the chord is lit (%d, %d)", panel.getChordNow().litDegree(), s.degree);
        for (int v = 0; v < 4; ++v)
        {
            int pitch = -1;
            for (int p = 0; p < 128; ++p) if (r.on[v][p]) pitch = p;
            CHECK (panel.getVoiceNow (v).isSounding() == (pitch >= 0), "voice %d lamp", v);
            if (pitch >= 0) CHECK (panel.getVoiceNow (v).shownNote() == PtVoiceNow::noteName (pitch), "voice %d shows %s", v, panel.getVoiceNow (v).shownNote().toRawUTF8());
        }
    }
    CHECK (PtVoiceNow::noteName (60) == "C3" && PtVoiceNow::noteName (0) == "C-2" && PtVoiceNow::noteName (127) == "G8", "notes named as Logic names them");
    CHECK (PtChordNow::chordName (0, 4, 0) == "G" && PtChordNow::chordName (0, 1, 0) == "Dm" && PtChordNow::chordName (0, 6, 0) == "Bdim"
               && PtChordNow::chordName (7, 2, 9) == "Caug" && PtChordNow::chordName (16, 0, 0).isEmpty(), "chord names");
    r.stop(); panel.refresh();
    CHECK (! panel.getVoiceNow (0).isSounding(), "dark after stop");

    // texts: every scale, in every key, playing
    for (int sc = 0; sc < 28; ++sc)
        for (int root = 0; root < 12; ++root)
        {
            set (r.proc, PtParams::scale, sc); set (r.proc, PtParams::keyRoot, root);
            r.head.playing = true; r.run (512);
            if (root < 2 || sc % 9 == root % 9) seen += checkTexts (*ed, pt::kScaleNames[sc]);
        }
    // the chord display for every chord there is
    {
        int chords = 0;
        panel.refresh();
        const auto back = textsOf (panel, panel.getBackdrop());
        for (int sc = 0; sc < 28; ++sc)
            for (int root = 0; root < 12; ++root)
                for (int degree = 0; degree < pt::kScales[sc].size; ++degree)
                {
                    PtChordNow::State st;
                    st.have = st.running = true; st.degree = degree; st.chordRoot = st.root = root; st.chordScale = st.scale = sc;
                    panel.getChordNow().show (st);
                    auto log = textsOf (panel, panel.getChordNow());
                    for (const auto& t : log)
                        CHECK (t.box.getCentreX() < 386.0f ? t.box.getRight() < 385.0f : t.box.getX() > 387.5f, "%s: '%s' clear of the divider", pt::kScaleNames[sc], t.text.toRawUTF8());
                    log.insert (log.end(), back.begin(), back.end());
                    checkLog (panel, log, pt::kScaleNames[sc]);
                    ++chords;
                }
        std::printf ("chord display: %d chords checked\n", chords);
    }
    // each voice's note, at its widest; targets and the rhythm note
    for (int p = 0; p < 128; ++p)
    {
        for (int v = 0; v < 4; ++v) panel.getVoiceNow (v).show (p % 2 ? p : -1, p, true);
        for (int v = 0; v < 4; ++v) checkLog (panel, textsOf (panel, panel.getVoiceNow (v)), "a voice's note");
    }
    for (int top = 0; top < 2; ++top)
    {
        for (auto* p : allParams (r.proc)) setIndex (p, top ? steps (p) - 1 : 0);
        r.head.playing = true; r.run (512);
        seen += checkTexts (*ed, top ? "all controls at maximum" : "all controls at minimum");
    }
    for (auto* p : allParams (r.proc)) p->setValueNotifyingHost (p->getDefaultValue());
    for (int target = 0; target <= 4; ++target)
        for (int on = 0; on < 2; ++on)
        {
            set (r.proc, PtParams::target, target);
            for (auto& v : PtParams::voice) { set (r.proc, v.enabled, on); set (r.proc, v.freeze, 1); }
            r.head.playing = true; r.run (512);
            seen += checkTexts (*ed, "targets");
            CHECK (panel.getRoute().shownTarget() == target, "the flow line goes to the target");
            for (int v = 0; v < 4; ++v) CHECK (panel.getTakes (v).isShown() == (target == v + 1), "the mark under the target");
        }
    for (auto* p : allParams (r.proc)) p->setValueNotifyingHost (p->getDefaultValue());
    set (r.proc, PtParams::harmonicRhythm, 0); set (r.proc, PtParams::rate, 0);
    r.head.playing = true; r.run (512);
    seen += checkTexts (*ed, "1 beat with 1/2");
    CHECK (panel.getRhythmNote().isShown(), "the note about 1 beat with 1/2");
    set (r.proc, PtParams::rate, 1); panel.refresh();
    CHECK (! panel.getRhythmNote().isShown(), "only then");

    // every menu entry, in its closed menu
    for (auto* m : panel.menus())
        for (int i = 0; i < m->getNumItems(); ++i)
        {
            const auto prefix = m->getComponentID() == "zoom" ? juce::String ("ZOOM ") : juce::String();
            const auto shown = PtLookAndFeel::shownName (m->getItemText (i), m->getWidth(), prefix);
            CHECK (PtStyle::widthOf (shown, PtLookAndFeel::comboFont()) <= PtLookAndFeel::comboRoom (m->getWidth()), "menu entry '%s' fits", shown.toRawUTF8());
        }

    // what is dimmed
    for (auto* p : allParams (r.proc)) p->setValueNotifyingHost (p->getDefaultValue());
    r.head.looping = false; r.head.playing = false; r.run (512);
    panel.refresh();
    CHECK (dimmed (panel) == "cyclePasses", "dimmed (Logic's Cycle off): %s", dimmed (panel).toRawUTF8());
    set (r.proc, PtParams::voice[2].enabled, 0); panel.refresh();
    CHECK (dimmed (panel) == "cyclePasses tenorFreeze tenorGate tenorOctave tenorVariance tenorVelocity", "tenor off: %s", dimmed (panel).toRawUTF8());
    set (r.proc, PtParams::voice[2].enabled, 1);
    for (int rate = 0; rate < 8; ++rate)
    {
        set (r.proc, PtParams::rate, rate); panel.refresh();
        CHECK (isDim (*panel.control (PtParams::swing)) == (rate == 3 || rate == 5), "Swing dimmed at the triplet rates only (%d)", rate);
    }
    set (r.proc, PtParams::rate, 2);
    juce::StringArray off;
    for (auto* c : panel.controls()) if (! c->isEnabled()) off.add (c->getComponentID());
    CHECK (off.isEmpty(), "every control works: %s", off.joinIntoString (" ").toRawUTF8());

    // the lines under the extras, and what they dim
    {
        auto line = [&] (int i) { return panel.getExtraLine (i).shownText(); };
        r.run (512); panel.refresh();
        CHECK (line (0) == "Logic's Cycle is off" && line (1).isEmpty() && line (2).isEmpty(), "at rest: %s | %s | %s", line (0).toRawUTF8(), line (1).toRawUTF8(), line (2).toRawUTF8());
        r.head.looping = true; r.head.loopStart = 0.0; r.head.loopEnd = 64.0; r.head.ppq = 0.0; r.run (512); panel.refresh();
        CHECK (line (0).isEmpty() && ! isDim (*panel.control (PtParams::cyclePasses)), "Cycle on, Evolve: nothing to say");
        set (r.proc, PtParams::cyclePasses, 1); r.run (512); panel.refresh();
        CHECK (line (0) == "Passes will play the same", "stopped: %s", line (0).toRawUTF8());
        r.head.ppq = 30.0; r.playTo (31.0); panel.refresh();
        CHECK (line (0) == "Same from the next pass", "Play inside the cycle: %s", line (0).toRawUTF8());
        r.stop(); r.head.ppq = 0.0; r.playTo (1.0); panel.refresh();
        CHECK (line (0) == "Passes play the same" && panel.getExtraLine (0).isLit(), "from the cycle start: %s", line (0).toRawUTF8());
        seen += checkTexts (*ed, "Repeat");
        r.stop(); r.head.ppq = 0.0;
        set (r.proc, PtParams::phraseCadence, 1); set (r.proc, PtParams::loopChords, 2);       // every 4 chords; the last 4
        r.playTo (1.0); panel.refresh();
        CHECK (line (1) == "Chord 1 of 4" && line (2) == "Collecting: 1 of 4", "%s | %s", line (1).toRawUTF8(), line (2).toRawUTF8());
        CHECK (! isDim (*panel.control (PtParams::cadence)), "Cadence Strength still works while collecting");
        r.playTo (25.6); panel.refresh();
        CHECK (line (1) == "Chord 3 of 4: dominant" && line (2) == "Going round: 3 of 4", "%s | %s", line (1).toRawUTF8(), line (2).toRawUTF8());
        CHECK (isDim (*panel.control (PtParams::cadence)), "Cadence Strength dimmed while chords go round");
        CHECK (dimmed (panel) == "cadenceStrength", "and nothing else: %s", dimmed (panel).toRawUTF8());
        seen += checkTexts (*ed, "extras on");
        r.playTo (29.0); panel.refresh();
        CHECK (line (1) == "Chord 4 of 4: tonic", "%s", line (1).toRawUTF8());
        set (r.proc, PtParams::loopChords, 0); r.run (512); panel.refresh();
        CHECK (line (2).isEmpty() && ! isDim (*panel.control (PtParams::cadence)), "loop off");
        r.stop();
    }
    // every wording of those lines, at its widest
    {
        int wordings = 0;
        const auto back = textsOf (panel, panel.getBackdrop());
        PartimentoDisplay::Snapshot s;
        for (int on = 0; on < 2; ++on) for (int running = 0; running < 2; ++running) for (int have = 0; have < 2; ++have)
            for (int kept = 0; kept < 2; ++kept) for (int cadence = 0; cadence < 3; ++cadence) for (int collecting = 0; collecting < 2; ++collecting)
            {
                s.cycleOn = on; s.running = running; s.haveChord = have; s.passKept = kept; s.cadence = cadence;
                s.phraseSize = s.loopSize = 16; s.phrasePlace = 15; s.loopPlace = 16; s.loopHave = collecting ? 15 : 16;
                bool lit = false;
                auto text = PtExtraLine::cycleLine (s, true, lit);   panel.getExtraLine (0).show (text, lit);
                text = PtExtraLine::phraseLine (s, 16, lit);         panel.getExtraLine (1).show (text, lit);
                text = PtExtraLine::loopLine (s, 16, lit);           panel.getExtraLine (2).show (text, lit);
                auto log = back;
                for (int i = 0; i < 3; ++i) { const auto t = textsOf (panel, panel.getExtraLine (i)); log.insert (log.end(), t.begin(), t.end()); }
                checkLog (panel, log, "the lines under the extras");
                ++wordings;
            }
        std::printf ("lines under the extras: %d states checked for room and overlap\n", wordings);
    }
    std::printf ("panel texts: %d drawn on the whole panel and checked for room and overlap\n", seen);

    // the panel's buttons and Seed box
    panel.getSeedBox().type ("123");
    CHECK (value (r.proc, PtParams::seed) == 123, "typing a Seed");
    panel.getSeedBox().type ("99999");
    CHECK (value (r.proc, PtParams::seed) == 9999, "kept in range");
    r.proc.editorBeingDeleted (e.get());
    e.reset();

    // drawing cost
    for (float s : { 1.0f, 2.0f })
    {
        Rig p;
        p.proc.setZoom (s > 1.5f ? 5 : 1);
        p.playTo (6.0);
        std::unique_ptr<juce::AudioProcessorEditor> w (p.proc.createEditorAndMakeActive());
        auto* editor = dynamic_cast<PartimentoAudioProcessorEditor*> (w.get());
        juce::Image img (juce::Image::ARGB, w->getWidth(), w->getHeight(), true);
        // What is redrawn when the quartet moves: the big chord, the lit chord of the row and the four notes. (The value texts redraw only
        // when a value changes.)
        juce::RectangleList<int> live;
        editor->getPanel().refresh();
        auto areas = editor->getPanel().liveAreas();
        areas.removeRange (PartimentoPanel::kFirstValueArea, areas.size());
        CHECK (areas.size() == 6, "the big chord, the lit chord and four notes (%d)", areas.size());
        for (const auto& a : areas)
            live.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i)
            {
                juce::Graphics g (img);
                if (liveOnly) g.reduceClipRegion (live);
                w->paintEntireComponent (g, true);
            }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        editor->getPanel().setStored (false);
        timeIt (false, 3);
        const double whole = timeIt (false, 30);
        editor->getPanel().setStored (true);
        timeIt (true, 3);
        const double tick = timeIt (true, 90);
        std::printf ("drawing at %.0f%%: live update %.2f ms, whole panel %.2f ms\n", s * 100.0f, tick, whole);
        CHECK (tick < 0.6 * whole, "live update much cheaper than the whole panel (%.2f of %.2f ms)", tick, whole);
        CHECK (tick < (s > 1.5f ? 24.0 : 8.0), "live update %.2f ms (30 a second)", tick);
        p.proc.editorBeingDeleted (w.get());
    }
}

static void snapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto shoot = [&] (const char* name, std::function<void (Rig&)> setup, int zoom = 1)
    {
        Rig r;
        r.proc.setZoom (zoom);
        setup (r);
        std::unique_ptr<juce::AudioProcessorEditor> e (r.proc.createEditorAndMakeActive());
        const auto image = e->createComponentSnapshot (e->getLocalBounds(), true, zoom == 1 ? 2.0f : 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream os (dir.getChildFile (name));
        os.setPosition (0); os.truncate();
        png.writeImageToStream (image, os);
        r.proc.editorBeingDeleted (e.get());
        std::printf ("wrote %s\n", dir.getChildFile (name).getFullPathName().toRawUTF8());
    };
    auto playing = [] (Rig& r) { r.playTo (9.55, 128); };
    auto draft = [] (Rig& r)      // as in the approved draft: Alto takes the note, Tenor frozen
    {
        set (r.proc, PtParams::seed, 4127);
        set (r.proc, PtParams::target, 2);
        r.playTo (6.0, 128);
        set (r.proc, PtParams::voice[2].freeze, 1);
        r.playTo (17.6, 128);
    };
    shoot ("panel-1-first-load.png", [] (Rig& r) { r.run (64); });
    shoot ("panel-2-playing.png", draft);
    shoot ("panel-3-no-voice-chosen.png", [&] (Rig& r) { set (r.proc, PtParams::harmonicRhythm, 0); set (r.proc, PtParams::rate, 0); playing (r); });
    shoot ("panel-4-chromatic.png", [&] (Rig& r) { set (r.proc, PtParams::scale, 27); set (r.proc, PtParams::keyRoot, 1); set (r.proc, PtParams::target, 4);
                                                   set (r.proc, PtParams::voice[0].enabled, 0); playing (r); });
    shoot ("panel-5-unnamed-chords.png", [&] (Rig& r) { set (r.proc, PtParams::scale, 12); set (r.proc, PtParams::keyRoot, 1); set (r.proc, PtParams::target, 1); playing (r); });
    shoot ("panel-6-pentatonic.png", [&] (Rig& r) { set (r.proc, PtParams::scale, 20); set (r.proc, PtParams::keyRoot, 6); set (r.proc, PtParams::outputMode, 1);
                                                    for (auto& v : PtParams::voice) { set (r.proc, v.freeze, 1); }
                                                    playing (r); r.stop(); });
    auto extras = [] (Rig& r)     // as in the approved draft of 0.2.0: every extra on
    {
        set (r.proc, PtParams::seed, 4127);
        set (r.proc, PtParams::target, 2);
        r.head.looping = true; r.head.loopStart = 0.0; r.head.loopEnd = 64.0;
        set (r.proc, PtParams::cyclePasses, 1);
        set (r.proc, PtParams::phraseCadence, 1);
        set (r.proc, PtParams::loopChords, 2);
        set (r.proc, PtParams::swing, 33);
        set (r.proc, PtParams::octave[0], 3); set (r.proc, PtParams::octave[3], 1);
        r.playTo (6.0, 128);
        set (r.proc, PtParams::voice[2].freeze, 1);
        r.playTo (25.6, 128);
    };
    shoot ("panel-7-zoom-75.png", extras, 0);
    shoot ("panel-8-zoom-200.png", extras, 5);
    shoot ("panel-9-extras.png", extras);
    shoot ("panel-10-extras-waiting.png", [&] (Rig& r) { set (r.proc, PtParams::cyclePasses, 1); set (r.proc, PtParams::rate, 3); set (r.proc, PtParams::swing, 50);
                                                       set (r.proc, PtParams::loopChords, 4); set (r.proc, PtParams::phraseCadence, 3); playing (r); });
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File golden (PARTIMENTO_GOLDEN_DIR);
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String (argv[i]) == "--write-golden") { writeGoldenFiles (golden); return 0; }
        if (juce::String (argv[i]) == "--snapshot" && i + 1 < argc) { snapshots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[i + 1])); return 0; }
    }
    testControlsAndProjects (golden);
    testMidi();
    testSeed();
    testStops();
    testAutomation();
    fuzz (false, 777);
    fuzz (true, 4242);
    testPanel();
    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
