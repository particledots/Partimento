// The engine's own tests: each approved fix, the transport, On Play and the Seed, keys at their exact moment, and a
// stuck-note fuzz. (The note-for-note comparison with the script is tools/parity/compare.js.)
#include "pt/Engine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <set>
#include <vector>

namespace
{
long long checks = 0, failures = 0;
#define CHECK(c, ...) do { ++checks; if (! (c)) { if (++failures <= 25) { std::printf ("FAIL line %d: %s  ", __LINE__, #c); std::printf (__VA_ARGS__); std::printf ("\n"); } } } while (0)

struct Ev { long long sample; int offset; double beat; bool on; int channel, pitch, velocity; };

using C = pt::Command;
C key (int pitch, int offset = 0, int velocity = 99, int channel = 0) { return { C::Type::KeyDown, offset, channel, pitch, velocity }; }
C release (int pitch, int offset = 0, int channel = 0)                { return { C::Type::KeyUp, offset, channel, pitch, 0 }; }
C progression (int offset = 0)                                        { return { C::Type::NewProgression, offset, 0, 0, 0 }; }
C allOff (int offset = 0)                                             { return { C::Type::AllOff, offset, 0, 0, 0 }; }

// A pretend Logic around the engine, which keeps the book on every note.
struct Host final : pt::Sink
{
    std::unique_ptr<pt::Engine> engine = std::make_unique<pt::Engine>();
    pt::Params p;
    std::vector<Ev> out;
    bool on[16][128] {};
    int problems = 0;
    long long clock = 0;
    int current = 0, lastOffset = 0;
    double ppq = 0.0, bpm = 120.0, sr = 48000.0;
    bool playing = true, looping = false;
    double loopStart = 0.0, loopEnd = 4.0;

    Host() { p.seed = 4271; }
    void note (int offset, double beat, bool isOn, int channel, int pitch, int velocity) override
    {
        out.push_back ({ clock + offset, offset, beat, isOn, channel, pitch, velocity });
        if (offset < 0 || offset > std::max (0, current - 1) || offset < lastOffset) ++problems;
        lastOffset = offset;
        if (pitch < 0 || pitch > 127 || channel < 1 || channel > 16) { ++problems; return; }
        bool& s = on[channel - 1][pitch];
        if (isOn) { if (s || velocity < 1 || velocity > 127) ++problems; s = true; }
        else      { if (! s) ++problems; s = false; }
    }
    pt::Block block (int n) const
    {
        pt::Block b;
        b.playing = playing; b.havePosition = true; b.ppq = ppq; b.bpm = bpm; b.sampleRate = sr; b.numSamples = n;
        b.looping = looping; b.loopStart = loopStart; b.loopEnd = loopEnd;
        return b;
    }
    void run (int n, const std::vector<C>& c = {})
    {
        current = n; lastOffset = 0;
        engine->process (p, block (n), c.data(), (int) c.size(), *this);
        if (playing) ppq += n * bpm / 60.0 / sr;
        clock += n;
    }
    double perSample() const { return bpm / 60.0 / sr; }
    // play to a song position in blocks of the given size; with a cycle, cut at its end and go round (as Logic does)
    void playTo (double end, int n = 512)
    {
        playing = true;
        while (ppq < end - 1e-9)
        {
            int size = std::max (1, std::min (n, (int) std::llround ((end - ppq) / perSample())));
            if (looping && ppq < loopEnd - 1e-9) size = std::max (1, std::min (size, (int) std::llround ((loopEnd - ppq) / perSample())));
            run (size);
            if (looping && ppq >= loopEnd - 1e-9) return;
        }
    }
    void stop() { playing = false; run (256); run (256); }
    int sounding() const { int n = 0; for (auto& c : on) for (bool s : c) n += s; return n; }
    std::vector<Ev> ons (size_t from = 0) const { std::vector<Ev> v; for (size_t i = from; i < out.size(); ++i) if (out[i].on) v.push_back (out[i]); return v; }
};

// channel, pitch, velocity and beat of each note-on, relative to a start
std::vector<long long> tune (const std::vector<Ev>& v, double from = 0.0)
{
    std::vector<long long> r;
    for (const auto& e : v)
        if (e.on) { r.push_back (std::llround ((e.beat - from) * 96000)); r.push_back (e.channel * 1000000 + e.pitch * 1000 + e.velocity); }
    return r;
}

void fourChannels (Host& h) { h.p.outputMode = 1; }

// notes by voice, in four channel mode: note-ons only
std::vector<Ev> voice (const Host& h, int v, size_t from = 0)
{
    std::vector<Ev> r;
    for (const auto& e : h.ons (from)) if (e.channel == v + 1) r.push_back (e);
    return r;
}

int pc (int p) { return p % 12; }
bool inTriad (int pitch, const pt::Triad& t) { return pc (pitch) == t.root || pc (pitch) == t.third || pc (pitch) == t.fifth; }

// ------------------------------------------------------------------------------------------------ the fixes

void fixA()
{
    Host h; fourChannels (h);
    h.playTo (4.0);
    CHECK (! h.out.empty() && h.out[0].on && h.out[0].sample == 0 && h.out[0].beat == 0.0, "a: the step on Play is played");
    CHECK (h.ons().size() >= 4 && h.ons()[3].beat == 0.0, "a: all four voices at once");
    Host c; fourChannels (c); c.looping = true; c.loopStart = 4.0; c.loopEnd = 8.0; c.ppq = 4.0;
    for (int pass = 0; pass < 5; ++pass)
    {
        const size_t from = c.out.size();
        c.ppq = 4.0;
        c.playTo (8.0);
        int atStart = 0;
        for (const auto& e : c.ons (from)) atStart += e.beat == 4.0 ? 1 : 0;
        CHECK (atStart == 4, "a: cycle pass %d starts with all voices on the cycle start (%d)", pass, atStart);
    }
}

void fixB()
{
    // Every note lasts until it is due, or until its own voice moves on: another voice never cuts it.
    std::mt19937 g (11);
    long long notes = 0, shared = 0;
    for (int run = 0; run < 150; ++run)
    {
        Host h; h.p.seed = 1 + g() % 9999; h.p.spread = (int) (g() % 101); h.p.ornament = 80;
        for (auto& v : h.p.voice) v.gate = 100;
        fourChannels (h);                                   // each voice on its own channel: its notes can be followed
        h.playTo (32.0); h.stop();
        for (int c = 1; c <= 4; ++c)
        {
            bool sounding = false; int pitch = 0;
            for (const auto& e : h.out)
                if (e.channel == c)
                {
                    if (e.on) { CHECK (! sounding, "b: one note at a time per voice"); sounding = true; pitch = e.pitch; ++notes; }
                    else      { CHECK (sounding && e.pitch == pitch, "b: a note-off for the voice's own note"); sounding = false; }
                }
        }
        // merged: the same music on one channel
        Host m; m.p = h.p; m.p.outputMode = 0; m.playTo (32.0); m.stop();
        CHECK (m.problems == 0 && m.sounding() == 0, "b: merged: book is clean (%d)", m.problems);
        // in merged output each pitch must sound exactly while at least one voice (four-channel run) sounds it
        auto covered = [] (const Host& x, int pitch)
        {
            std::vector<std::pair<double, int>> edges;
            for (const auto& e : x.out) if (e.pitch == pitch) edges.push_back ({ e.beat, e.on ? 1 : -1 });
            std::stable_sort (edges.begin(), edges.end(), [] (auto& a, auto& b) { return a.first < b.first - 1e-9; });
            std::vector<double> spans; int n = 0; double since = 0, total = 0;
            for (auto& d : edges) { if (n == 0 && d.second > 0) since = d.first; n += d.second; if (n == 0) total += d.first - since; }
            return total;
        };
        for (int pitch = 30; pitch < 90; ++pitch)
        {
            const double a = covered (h, pitch), b = covered (m, pitch);
            if (a > 0) ++shared;
            CHECK (std::fabs (a - b) < 1e-6, "b: pitch %d sounds %.4f beats as four channels, %.4f merged (run %d)", pitch, a, b, run);
        }
    }
    std::printf ("fix b: %lld notes, each ended only by its own voice; merged output sounds each pitch for the same time\n", notes);
    // two voices struck on one pitch: off, on, and one note-off at the end
    Host h; h.p.target = 1; h.p.voice[0].gate = h.p.voice[1].gate = 100;
    h.playing = false; h.run (64, { key (60) });
    h.p.target = 2; h.run (64, { key (60, 10) });
    CHECK (h.out.size() == 3 && h.out[0].on && ! h.out[1].on && h.out[2].on, "b: the second voice strikes the shared note again (%d)", (int) h.out.size());
    h.run (64, { release (60) });
    CHECK (h.out.size() == 4 && ! h.out[3].on && h.sounding() == 0, "b: one note-off when both let go");
}

void fixC()
{
    long long chords = 0, below = 0;
    for (int scale = 0; scale < pt::kNumScales; ++scale)
        for (int root = 0; root < 12; ++root)
            for (int spread : { 0, 10, 18, 35, 50, 100 })
            {
                Host h; fourChannels (h);
                h.p.scale = scale; h.p.root = root; h.p.spread = spread; h.p.ornament = 0; h.p.rhythm = 0; h.p.rate = 1; h.p.activity = 100;
                h.p.seed = (uint32_t) (1 + scale * 40 + root + spread);
                for (int beat = 0; beat < 24; ++beat)
                {
                    const size_t from = h.out.size();
                    h.playTo (beat + 1.0, 4096);
                    const auto s = h.engine->status();
                    const auto t = pt::triadOn (s.scale, s.degree, s.root);
                    ++chords;
                    for (int v = 0; v < 4; ++v)
                        for (const auto& e : voice (h, v, from))
                        {
                            CHECK (v == 3 ? pc (e.pitch) == t.root : inTriad (e.pitch, t), "c: scale %d root %d spread %d voice %d plays %d outside its chord", scale, root, spread, v, e.pitch);
                            if (e.pitch < std::lround (pt::kVoiceCentre[v] - (4 + spread * 0.08)) ) ++below;
                        }
                }
            }
    CHECK (below > 500, "c: and the nearest note below the range is used where needed (%lld)", below);
    std::printf ("fix c: %lld chords over all scales, keys and spreads: the bass always on the root, the others on chord notes (%lld notes just below their range)\n", chords, below);
}

void fixD()
{
    Host h; fourChannels (h); h.playing = false; h.p.target = 2;
    h.run (512, { key (67, 100, 88, 3) });
    CHECK (h.out.size() == 1 && h.out[0].on && h.out[0].offset == 100 && h.out[0].channel == 2 && h.out[0].pitch == 67 && h.out[0].velocity == 88, "d: sounds at once");
    for (int i = 0; i < 200; ++i) h.run (512);
    CHECK (h.out.size() == 1, "d: while held");
    h.run (512, { release (67, 7, 4) });                  // the same key on another channel is not this key
    CHECK (h.out.size() == 1, "d: another channel's release is not this key's");
    h.p.target = 4;                                       // the Target moved meanwhile
    h.run (512, { release (67, 7, 3) });
    CHECK (h.out.size() == 2 && ! h.out[1].on && h.out[1].offset == 7 && h.sounding() == 0, "d: release ends it, whatever the Target is now");
    h.p.target = 1;
    h.run (512, { key (72) });
    CHECK (h.sounding() == 1, "d: held again");
    h.p.fromSeed = false;
    h.playing = true;
    const size_t from = h.out.size();
    h.run (64);
    CHECK (h.out.size() > from && ! h.out[from].on && h.out[from].pitch == 72 && h.out[from].offset == 0, "d: Play ends it");
    h.run (64, { release (72) });
    h.playTo (4.0); h.stop();
    CHECK (h.problems == 0 && h.sounding() == 0, "d: clean (%d)", h.problems);
}

void fixF()
{
    int starts = 0;
    for (int seed = 1; seed <= 2000; ++seed)
    {
        Host h; fourChannels (h); h.p.seed = (uint32_t) seed; h.p.scale = seed % 28; h.p.root = seed % 12; h.p.ornament = 100;
        h.run (64);
        const auto s = h.engine->status();
        const auto t = pt::triadOn (s.scale, 0, s.root);
        bool plain = s.degree == 0;
        for (const auto& e : h.ons()) plain = plain && inTriad (e.pitch, t);
        CHECK (plain && h.ons().size() == 4, "f: seed %d: first chord is the tonic, no ornaments", seed);
        starts += plain;
        // and after New Progression and after a key with no Target
        h.playTo (9.25);
        const size_t from = h.out.size();
        h.run (64, { seed % 2 ? progression() : key (60) });
        h.playTo (9.6);
        const auto after = h.engine->status();
        CHECK (after.degree == 0, "f: tonic after a new progression (%d)", after.degree);
        for (const auto& e : h.ons (from)) CHECK (inTriad (e.pitch, t), "f: no ornament on its first step");
    }
    std::printf ("fix f: %d of 2000 starts on the tonic chord without ornaments\n", starts);
}

void fixG()
{
    for (int rate = 0; rate < pt::kNumRates; ++rate)
        for (double start : { 0.0, 2.5, 3.9, 17.01 })
        {
            Host h; h.p.rate = rate; h.p.activity = 100; h.ppq = start;
            h.playTo (start + 12.0);
            for (const auto& e : h.ons())
            {
                const double k = e.beat / pt::kRateBeats[rate];
                CHECK (std::fabs (k - std::round (k)) < 1e-6, "g: rate %d from %.2f: note at %.6f is off the grid", rate, start, e.beat);
            }
        }
    // i: 1/2 falls on beats 1 and 3
    Host h; h.p.rate = 0; h.playTo (16.0);
    for (const auto& e : h.ons()) CHECK (std::fabs (e.beat / 2 - std::round (e.beat / 2)) < 1e-6, "i: 1/2 steps on beats 1 and 3 (%f)", e.beat);
    CHECK (h.ons().size() > 10 && h.ons()[4].beat < 8.0 + 1e-6, "i: it plays");
    // the grid survives a change of rate
    Host r; r.p.rate = 5; r.playTo (3.1); r.p.rate = 4; const size_t from = r.out.size(); r.playTo (9.0);
    for (const auto& e : r.ons (from)) CHECK (std::fabs (e.beat * 4 - std::round (e.beat * 4)) < 1e-6, "g: back on the 1/16 grid (%f)", e.beat);
    // chords change on multiples of the Harmonic Rhythm, counted from bar 1
    for (int rhythm = 0; rhythm < pt::kNumRhythms; ++rhythm)
    {
        Host c; fourChannels (c); c.p.rhythm = rhythm; c.p.activity = 0; c.ppq = 3.5;    // long holds: voices move mostly at chords
        const int length = pt::kRhythmBeats[rhythm];
        for (int beat = 4; beat < 100; ++beat)
        {
            c.playTo (beat - 0.01, 4096);
            const size_t before = c.out.size();
            c.playTo (beat + 0.01, 4096);
            if (beat % length == 0) CHECK (c.ons (before).size() == 4, "g: rhythm %d: every voice moves at beat %d (%d)", length, beat, (int) c.ons (before).size());
        }
    }
    // 1 beat at rate 1/2: every step is a chord (every 2 beats), as in the script
    Host t; t.p.rhythm = 0; t.p.rate = 0; t.p.activity = 0; t.playTo (20.0);
    CHECK (t.ons().size() == 40, "1 beat at 1/2: a chord every 2 beats (%d)", (int) t.ons().size());
}

void fixH()
{
    Host h; fourChannels (h); h.p.target = 1; h.p.voice[0].enabled = false;
    h.playing = false; h.run (64, { key (80) }); h.run (64, { release (80) });
    CHECK (h.out.empty(), "h: switched off: silent while stopped");
    h.playing = true; h.run (64);
    h.run (64, { key (81) }); h.playTo (8.0); h.stop();
    CHECK (voice (h, 0).empty(), "h: and while playing");
    int held[4]; h.engine->heldNotes (held);
    h.run (64, { key (83) }); h.engine->heldNotes (held);
    CHECK (held[0] == 83, "h: but it remembers the note (%d)", held[0]);
}

void fixJ()
{
    std::mt19937 g (3);
    int moved = 0, runs = 0;
    for (int run = 0; run < 400; ++run)
    {
        Host h; h.p.seed = 1 + g() % 9999; h.p.rhythm = 0;
        h.p.scale = run % 2 ? 27 : 0; h.playTo (1.0 + (run % 13), 4096);
        h.p.scale = 16 + run % 4;
        std::set<int> degrees;
        const double from = h.ppq;
        for (int i = 1; i <= 24; ++i) { h.playTo (from + i, 4096); degrees.insert (h.engine->status().degree); CHECK (h.engine->status().degree < pt::kScales[h.p.scale].size, "j: step within the new scale"); }
        ++runs; moved += degrees.size() > 2;
    }
    CHECK (moved == runs, "j: the harmony keeps moving after a change to a smaller scale (%d of %d)", moved, runs);
}

void fixKL()
{
    std::mt19937 g (17);
    for (int run = 0; run < 500; ++run)
    {
        const int v = run % 4;
        Host h; fourChannels (h); h.p.seed = 1 + g() % 9999; h.p.root = run % 12; h.p.scale = run % 28; h.p.ornament = 80; h.p.activity = 90;
        h.p.voice[v].freeze = true;
        h.playTo (16.0);
        auto n = voice (h, v);
        CHECK (! n.empty(), "k: a frozen voice plays");
        if (n.empty()) continue;
        const int first = n[0].pitch;
        const auto t = pt::triadOn (h.p.scale, 0, h.p.root);
        CHECK (inTriad (first, t), "k: it takes the first chord's note (%d)", first);
        for (const auto& e : n) CHECK (e.pitch == first, "k: and keeps it");
        // l: New Progression, Stop and Play (both On Play settings), a new Seed: the note stays
        const size_t from = h.out.size();
        h.run (64, { progression() }); h.playTo (24.0); h.stop();
        h.ppq = 0.0; h.p.fromSeed = run % 2 == 0; h.playTo (8.0);
        h.p.seed = h.p.seed % 9999 + 1; h.playTo (16.0); h.stop();
        for (const auto& e : voice (h, v, from)) CHECK (e.pitch == first, "l: held note kept (%d, was %d)", e.pitch, first);
        CHECK (voice (h, v, from).size() > 3, "l: and it goes on playing");
        // saved and brought back in a new copy
        int held[4]; h.engine->heldNotes (held);
        CHECK (held[v] == first, "l: the engine reports the held note");
        Host b; fourChannels (b); b.p = h.p; b.engine->restoreHeld (held);
        int again[4]; b.engine->heldNotes (again);
        CHECK (again[v] == first, "l: kept before it has run");
        b.playTo (8.0);
        for (const auto& e : voice (b, v)) CHECK (e.pitch == first, "l: restored note played");
        CHECK (! voice (b, v).empty(), "l: restored voice plays");
        CHECK (h.problems + b.problems == 0, "clean");
    }
    // a loaded project without a held note for a frozen voice: it takes the first chord's note
    Host h; fourChannels (h); h.p.voice[1].freeze = true; h.playTo (8.0); h.stop();
    const int none[4] = { -1, -1, -1, -1 };
    h.engine->restoreHeld (none); h.p.root = 6; h.ppq = 0.0; const size_t from = h.out.size(); h.playTo (4.0);
    CHECK (inTriad (voice (h, 1, from)[0].pitch, pt::triadOn (0, 0, 6)), "k: nothing saved: a fresh note");
}

void fixM()
{
    for (int v = 0; v < 4; ++v)
    {
        Host h; fourChannels (h); h.p.voice[v].gate = 100; h.p.activity = 0; h.playTo (5.1, 128);
        int sounding = 0; for (int p = 0; p < 128; ++p) sounding += h.on[v][p];
        CHECK (sounding == 1, "m: the voice sounds");
        h.p.voice[v].enabled = false; const size_t from = h.out.size(); h.run (64);
        CHECK (h.out.size() > from && ! h.out[from].on && h.out[from].channel == v + 1 && h.out[from].offset == 0, "m: switching it off ends the note at once");
        h.playTo (30.0);
        CHECK (voice (h, v, from).empty(), "m: and it stays silent");
        h.p.voice[v].enabled = true; h.playTo (40.0); h.stop();
        CHECK (! voice (h, v, from).empty() && h.problems == 0 && h.sounding() == 0, "m: and comes back");
    }
}

// ------------------------------------------------------------------------------------------------ keys, time, Seed

void keyTiming()
{
    // A key in the middle of a block does exactly what it does at the start of a block cut there.
    std::mt19937 g (29);
    long long compared = 0;
    for (int run = 0; run < 1500; ++run)
    {
        Host a, b;
        a.p.seed = 1 + g() % 9999; a.p.rate = (int) (g() % 8); a.p.target = (int) (g() % 5); a.p.rhythm = (int) (g() % 6); a.p.ornament = (int) (g() % 101);
        b.p = a.p;
        const int n = 64 + (int) (g() % 6000), at = 1 + (int) (g() % (unsigned) (n - 1));
        const double start = (g() % 2) ? (g() % 64) * 0.25 : (g() % 16000) / 1000.0;
        a.ppq = b.ppq = start;
        const int lead = (int) (g() % 6);
        for (int i = 0; i < lead; ++i) { a.run (2000); b.run (2000); }
        // keep the key clear of a step: at a step the two ways differ only in which comes first (tested below)
        const double beat = a.ppq + at * a.perSample(), s = pt::kRateBeats[a.p.rate], k = beat / s - std::round (beat / s);
        if (std::fabs (k) * s < 0.004) continue;
        const C c = g() % 5 == 0 ? progression() : key ((int) (g() % 128), at);
        C whole = c; whole.offset = at;
        C cut = c; cut.offset = 0;
        a.run (n, { whole });
        b.run (at); b.run (n - at, { cut });
        for (int i = 0; i < 20; ++i) { a.run (1700); b.run (1700); }
        ++compared;
        bool same = a.out.size() == b.out.size();
        for (size_t i = 0; same && i < a.out.size(); ++i)
            same = a.out[i].on == b.out[i].on && a.out[i].pitch == b.out[i].pitch && a.out[i].velocity == b.out[i].velocity && std::llabs (a.out[i].sample - b.out[i].sample) <= 1;
        CHECK (same, "a key mid-block, run %d (%d / %d messages)", run, (int) a.out.size(), (int) b.out.size());
    }
    CHECK (compared > 1000, "%lld compared", compared);
    // a take-over at the very moment of a step (a quantised note in a region) wins over that step, even at a chord change
    for (int run = 0; run < 600; ++run)
    {
        Host h; fourChannels (h); h.p.seed = (uint32_t) (run + 1); h.p.rate = run % 8; h.p.target = 1 + run % 4; h.p.ornament = 100;
        const double at = 4.0 * (1 + run % 3);                    // a chord change
        const int jitter = (run % 5) - 2;                         // within two samples either side
        const long long sample = std::llround (at / h.perSample()) + jitter;
        const int block = 64 + run % 900;
        while (h.clock + block <= sample) h.run (block);
        const size_t from = h.out.size();
        h.run (block, { key (100, (int) (sample - h.clock)) });
        h.playTo (at + 0.01, 256);
        const auto n = voice (h, h.p.target - 1, from);
        CHECK (! n.empty() && n.back().pitch == 100 && std::llabs (n.back().sample - std::llround (at / h.perSample())) <= 3, "take-over on a chord change, run %d (%d notes, last %d)", run, (int) n.size(), n.empty() ? -1 : n.back().pitch);
        CHECK (n.size() == 1, "and the step's own note is not struck first (%d)", (int) n.size());
        CHECK (h.problems == 0, "clean");
    }
    // with no Target, a key a hair after a step takes that step: the new progression starts on it
    for (int run = 0; run < 200; ++run)
    {
        Host h; h.p.seed = (uint32_t) (run + 1);
        const long long sample = std::llround (8.0 / h.perSample()) + run % 40;
        while (h.clock + 480 <= sample) h.run (480);
        h.run (480, { key (60, (int) (sample - h.clock)) });
        CHECK (h.engine->status().degree == 0, "new progression on the step it was played on (%d)", h.engine->status().degree);
    }
}

void blocksAndSeed()
{
    // the same Seed, settings and start give the same music whatever the block size and sample rate
    std::vector<long long> first;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int n : { 1, 17, 64, 480, 512, 4096, 16384 })
        {
            Host h; h.sr = sr; h.playTo (63.9, n);          // (stops between steps)
            const auto t = tune (h.out);
            if (first.empty()) first = t;
            bool same = t.size() == first.size();
            for (size_t i = 0; same && i < t.size(); ++i) same = std::llabs (t[i] - first[i]) <= 1;
            CHECK (same, "same music at %.0f Hz, block %d (%d / %d)", sr, n, (int) t.size() / 2, (int) first.size() / 2);
        }
    CHECK (first.size() > 140, "and it plays (%d notes)", (int) first.size() / 2);
    Host h; h.playTo (32.0); h.stop(); const size_t a = h.out.size(); const auto one = tune (h.out);
    h.ppq = 0.0; h.playTo (32.0); h.stop();
    CHECK (tune (std::vector<Ev> (h.out.begin() + (long) a, h.out.end())) == one, "From Seed: Play again, the same music");
    h.p.fromSeed = false; const size_t b = h.out.size(); h.ppq = 0.0; h.playTo (32.0); h.stop();
    CHECK (tune (std::vector<Ev> (h.out.begin() + (long) b, h.out.end())) != one, "Carry On: it goes on");
    Host other; other.p.seed = 4272; other.playTo (32.0); other.stop();
    CHECK (tune (other.out) != one, "another Seed, other music");
    // passes of a cycle keep evolving
    Host c; c.looping = true; c.loopEnd = 8.0;
    std::set<std::vector<long long>> passes;
    for (int i = 0; i < 12; ++i) { const size_t from = c.out.size(); c.ppq = 0.0; c.playTo (8.0); passes.insert (tune (std::vector<Ev> (c.out.begin() + (long) from, c.out.end()))); }
    CHECK (passes.size() == 12, "12 cycle passes, %d different", (int) passes.size());
    // a Seed changed while playing starts the new Seed's music at the next step
    Host s; s.playTo (16.0); s.p.seed = 99; const size_t from = s.out.size(); s.playTo (48.0);
    Host fresh; fresh.p.seed = 99; fresh.ppq = 16.0; fresh.playTo (48.0);
    CHECK (tune (std::vector<Ev> (s.out.begin() + (long) from, s.out.end())).size() > 100, "plays on");
    CHECK (tune (fresh.out) == tune (s.ons (from)), "the new Seed's music");
}

void stops()
{
    auto sounding = [] (Host& h) { for (auto& v : h.p.voice) v.gate = 100; h.p.activity = 0; h.playTo (5.1, 128); CHECK (h.sounding() > 0, "notes sounding"); };
    { Host h; sounding (h); h.stop(); CHECK (h.sounding() == 0 && h.problems == 0, "stop"); }
    { Host h; sounding (h); h.engine->reset(); h.playing = false; h.run (64); CHECK (h.sounding() == 0, "reset"); }
    { Host h; sounding (h); h.run (64, { allOff (3) }); CHECK (h.sounding() == 0 && h.problems == 0, "All Notes Off"); h.playTo (12.0); h.stop(); CHECK (h.sounding() == 0 && h.problems == 0, "and it plays on"); }
    { Host h; sounding (h); h.current = 64; h.lastOffset = 0; h.engine->bypass (h.block (64), h); CHECK (h.sounding() == 0 && h.problems == 0, "bypass"); h.playTo (12.0); h.stop(); CHECK (h.sounding() == 0, "and back"); }
    { Host h; sounding (h); h.ppq = 41.0; const size_t from = h.out.size(); h.run (64); CHECK (! h.out[from].on && h.out[from].offset == 0 && h.problems == 0, "jump ends the notes first"); }
    { Host h; h.playing = false; for (int i = 0; i < 500; ++i) h.run (512); CHECK (h.out.empty(), "silent while stopped"); }
    { Host h; h.ppq = -4.0; h.playTo (4.0); h.stop(); CHECK (h.problems == 0 && ! h.ons().empty() && h.ons()[0].beat == -4.0, "a count-in before bar 1"); }
    // a block that runs over the cycle end: nothing past it, and the next pass starts on its first step
    for (int n : { 333, 1000, 4096, 9000 })
    {
        Host h; h.looping = true; h.loopStart = 2.0; h.loopEnd = 6.0; h.ppq = 2.0;
        int passes = 0;
        while (passes < 20)
        {
            const size_t from = h.out.size();
            h.run (n);
            for (size_t i = from; i < h.out.size(); ++i) CHECK (h.out[i].beat <= 6.0 + 1e-9, "nothing past the cycle end (%f)", h.out[i].beat);
            if (h.ppq >= 6.0 - 1e-9)
            {
                const double over = h.ppq - 6.0;
                h.ppq = 2.0 + over; ++passes;
                const size_t next = h.out.size();
                h.run (n);
                bool start = false;
                for (size_t i = next; i < h.out.size(); ++i) start = start || (h.out[i].on && std::fabs (h.out[i].beat - h.block (0).ppq) < 10.0 && h.out[i].offset == 0);
                CHECK (start, "block %d: pass %d starts at once", n, passes);
            }
        }
        h.stop();
        CHECK (h.problems == 0 && h.sounding() == 0, "uncut cycle blocks (%d)", h.problems);
    }
    // a key after the cycle end in such a block counts in the next pass
    Host h; fourChannels (h); h.looping = true; h.loopEnd = 4.0; h.p.target = 1;
    h.playTo (3.9, 480);
    const int past = (int) std::llround (0.15 / h.perSample());
    h.run (9600, { key (101, past) });
    h.ppq = h.ppq - 4.0; const size_t from = h.out.size(); h.run (480);
    bool taken = false; for (const auto& e : voice (h, 0, from)) taken = taken || e.pitch == 101;
    CHECK (taken, "the key is not lost");
    h.stop(); CHECK (h.problems == 0 && h.sounding() == 0, "clean");
}

void fuzz (unsigned seed, int blocks)
{
    std::mt19937 g (seed);
    auto roll = [&] (int n) { return (int) (g() % (unsigned) n); };
    Host h;
    for (int i = 0; i < blocks; ++i)
    {
        if (roll (6) == 0)
        {
            auto& p = h.p;
            switch (roll (14))
            {
                case 0: p.root = roll (12); break;      case 1: p.scale = roll (28); break;     case 2: p.rhythm = roll (6); break;
                case 3: p.rate = roll (8); break;       case 4: p.activity = roll (101); break; case 5: p.ornament = roll (101); break;
                case 6: p.spread = roll (101); break;   case 7: p.outputMode = roll (2); break; case 8: p.target = roll (5); break;
                case 9: p.voice[roll (4)].enabled = roll (3) != 0; break;
                case 10: p.voice[roll (4)].freeze = roll (3) == 0; break;
                case 11: p.voice[roll (4)].gate = 10 + roll (91); break;
                case 12: if (roll (5) == 0) p.seed = (uint32_t) (1 + roll (9999)); break;
                default: p.fromSeed = roll (2) == 0; break;
            }
        }
        if (roll (40) == 0) h.playing = ! h.playing;
        if (roll (60) == 0) h.ppq = roll (200) * 0.25 + (roll (2) ? 0.0 : roll (1000) / 1000.0) - 4.0;
        if (roll (100) == 0) { h.looping = ! h.looping; h.loopStart = roll (8); h.loopEnd = h.loopStart + 1 + roll (8); }
        if (roll (300) == 0) h.engine->reset();
        if (roll (400) == 0) { int held[4]; h.engine->heldNotes (held); h.engine->restoreHeld (held); }
        const int n = roll (30) == 0 ? roll (2) : 2 + roll (3000);
        std::vector<C> c;
        int at = 0;
        while (roll (4) == 0 && c.size() < 12)
        {
            at = std::min (std::max (0, n - 1), at + roll (std::max (1, n)));
            switch (roll (8))
            {
                case 0: c.push_back (progression (at)); break;
                case 1: c.push_back (allOff (at)); break;
                case 2: case 3: case 4: c.push_back (key (40 + roll (6) * 5 + roll (3), at, 1 + roll (127), roll (3))); break;
                default: c.push_back (release (40 + roll (6) * 5 + roll (3), at, roll (3))); break;
            }
        }
        if (roll (200) == 0) { h.current = n; h.lastOffset = 0; h.engine->bypass (h.block (n), h); if (h.playing) h.ppq += n * h.perSample(); h.clock += n; }
        else h.run (n, c);
        CHECK (h.sounding() == h.engine->soundingCount(), "block %d: %d sounding, the engine thinks %d", i, h.sounding(), h.engine->soundingCount());
        if (h.looping && h.ppq >= h.loopEnd && h.ppq < h.loopEnd + 1.0) h.ppq = h.loopStart + (roll (2) ? h.ppq - h.loopEnd : 0.0);
    }
    h.stop();
    CHECK (h.sounding() == 0 && h.problems == 0, "fuzz %u: %d sounding, %d problems", seed, h.sounding(), h.problems);
    std::printf ("stuck-note fuzz %u: %d blocks, %d messages, nothing left sounding, no problems\n", seed, blocks, (int) h.out.size());
}
}

int main()
{
    fixA(); fixB(); fixC(); fixD(); fixF(); fixG(); fixH(); fixJ(); fixKL(); fixM();
    keyTiming();
    blocksAndSeed();
    stops();
    fuzz (1, 200000);
    fuzz (2, 200000);
    fuzz (20261205, 200000);
    std::printf ("engine tests: %lld checks, %lld failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
