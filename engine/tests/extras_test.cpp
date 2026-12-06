// The five extras of 0.2.0, and the proof that at their defaults 0.2.0 plays exactly as 0.1.0 (a frozen copy of it).
#include "host.h"
#include "pt010/Engine.h"

namespace
{
using namespace pttest;
using Tune = std::vector<long long>;

int roll (std::mt19937& g, int a, int b) { return a + (int) (g() % (unsigned) (b - a + 1)); }

// the 0.1.0 controls, anywhere
void shuffle (pt::Params& p, std::mt19937& g, bool freezes)
{
    p.root = roll (g, 0, 11); p.scale = roll (g, 0, 27); p.rhythm = roll (g, 0, 4); p.cadence = roll (g, 0, 100); p.rate = roll (g, 0, 7);
    p.activity = roll (g, 0, 100); p.ornament = roll (g, 0, 100); p.spread = roll (g, 0, 100); p.outputMode = roll (g, 0, 1);
    for (auto& v : p.voice)
    {
        v.velocity = roll (g, 1, 127); v.variance = roll (g, 0, 30); v.gate = roll (g, 10, 100);
        v.enabled = roll (g, 0, 7) != 0; v.freeze = freezes && roll (g, 0, 9) == 0;
    }
    p.seed = (uint32_t) roll (g, 1, 9999);
}

// ------------------------------------------------------------------------------------------------ defaults = 0.1.0

struct Old final : pt010::Sink
{
    pt010::Engine engine;
    std::vector<Ev> out;
    long long clock = 0;
    void note (int offset, double beat, bool on, int channel, int pitch, int velocity) override
    { out.push_back ({ clock + offset, offset, beat, on, channel, pitch, velocity }); }
};

void testFrozen()
{
    std::mt19937 g (2026);
    long long compared = 0;
    for (int run = 0; run < 1500; ++run)
    {
        Host h; Old o;
        h.sr = roll (g, 0, 1) ? 44100.0 : 48000.0; h.bpm = roll (g, 40, 220);
        for (int i = 0; i < 500; ++i)
        {
            if (i == 0 || roll (g, 0, 14) == 0)
            {
                if (i > 0 || run % 8 != 0)               // every eighth run starts on the defaults
                {
                    const uint32_t seed = h.p.seed;
                    shuffle (h.p, g, true);              // the extras stay at their defaults
                    if (roll (g, 0, 8) != 0) h.p.seed = seed;
                    h.p.fromSeed = roll (g, 0, 1) != 0; h.p.target = roll (g, 0, 4);
                }
            }
            if (roll (g, 0, 40) == 0) h.playing = ! h.playing;
            if (roll (g, 0, 60) == 0) h.ppq = roll (g, -8, 64) * 0.25 + (roll (g, 0, 1) ? 0.0 : roll (g, 0, 999) / 1000.0);
            if (roll (g, 0, 80) == 0) { h.looping = ! h.looping; h.loopStart = roll (g, 0, 8); h.loopEnd = h.loopStart + roll (g, 1, 8) * 0.5; }
            if (roll (g, 0, 150) == 0) { h.engine->reset(); o.engine.reset(); }
            if (roll (g, 0, 200) == 0)
            {
                int held[4]; h.engine->heldNotes (held);
                h.engine->restoreHeld (held); h.engine->restoreLoop ({}); o.engine.restoreHeld (held);
            }
            const int n = roll (g, 0, 20) == 0 ? roll (g, 0, 1) : roll (g, 2, 3000);
            std::vector<C> mine;
            int at = 0;
            while (roll (g, 0, 5) == 0 && mine.size() < 6)
            {
                at = std::min (std::max (0, n - 1), at + roll (g, 0, std::max (0, n - 1)));
                const int what = roll (g, 0, 6);
                mine.push_back (what == 0 ? progression (at) : what == 1 ? allOff (at) : what < 5 ? key (40 + roll (g, 0, 20), at, roll (g, 1, 127))
                                                                                         : release (40 + roll (g, 0, 20), at));
            }
            std::vector<pt010::Command> theirs;
            for (const auto& c : mine) theirs.push_back ({ (pt010::Command::Type) (int) c.type, c.offset, c.channel, c.key, c.velocity });
            pt010::Params q;
            const pt::Params& p = h.p;
            q.root = p.root; q.scale = p.scale; q.rhythm = p.rhythm; q.cadence = p.cadence; q.rate = p.rate; q.activity = p.activity;
            q.ornament = p.ornament; q.spread = p.spread; q.outputMode = p.outputMode; q.target = p.target; q.seed = p.seed; q.fromSeed = p.fromSeed;
            for (int v = 0; v < 4; ++v)
                q.voice[v] = { p.voice[v].enabled, p.voice[v].freeze, p.voice[v].velocity, p.voice[v].variance, p.voice[v].gate };
            const pt::Block b = h.block (n);
            pt010::Block c;
            c.playing = b.playing; c.havePosition = b.havePosition; c.ppq = b.ppq; c.bpm = b.bpm; c.sampleRate = b.sampleRate;
            c.numSamples = n; c.looping = b.looping; c.loopStart = b.loopStart; c.loopEnd = b.loopEnd;
            o.clock = h.clock;
            if (roll (g, 0, 60) == 0)
            {
                h.current = n; h.lastOffset = 0;
                h.engine->bypass (b, h); o.engine.bypass (c, o);
                if (h.playing) h.ppq += n * h.perSample();
                h.clock += n;
            }
            else
            {
                h.run (n, mine);
                o.engine.process (q, c, theirs.data(), (int) theirs.size(), o);
            }
            const auto s = h.engine->status(); const auto t = o.engine.status();
            bool shown = s.degree == t.degree && s.haveChord == t.haveChord && s.root == t.root && s.scale == t.scale;
            for (int v = 0; v < 4; ++v) shown = shown && s.pitch[v] == t.pitch[v] && s.keeps[v] == t.keeps[v];
            CHECK (shown, "run %d block %d: the panel would show something else than 0.1.0", run, i);
            if (h.looping && h.ppq >= h.loopEnd && h.ppq < h.loopEnd + 2.0) h.ppq = h.loopStart + (roll (g, 0, 1) ? h.ppq - h.loopEnd : 0.0);
        }
        bool same = h.out.size() == o.out.size();
        for (size_t i = 0; same && i < h.out.size(); ++i)
        {
            const Ev& x = h.out[i]; const Ev& y = o.out[i];
            same = x.sample == y.sample && x.beat == y.beat && x.on == y.on && x.channel == y.channel && x.pitch == y.pitch && x.velocity == y.velocity;
        }
        CHECK (same, "run %d: differs from 0.1.0 (%d messages, then %d)", run, (int) h.out.size(), (int) o.out.size());
        compared += (long long) h.out.size();
    }
    std::printf ("defaults against the frozen 0.1.0 engine: %lld notes on and off at the same samples, none different\n", compared);
    CHECK (compared > 100000, "enough compared (%lld)", compared);
}

// ------------------------------------------------------------------------------------------------ Cycle Passes: Repeat

void cycle (Host& h, double start, double end) { h.looping = true; h.loopStart = start; h.loopEnd = end; h.ppq = start; }

// play on to the cycle end, go round, and give back what the pass sounded like
Tune finish (Host& h, size_t from, int n = 512)
{
    h.playTo (h.loopEnd, n);
    Tune t = tune (std::vector<Ev> (h.out.begin() + (long) from, h.out.end()), h.loopStart);
    h.ppq = h.loopStart;
    return t;
}
Tune pass (Host& h, int n = 512) { return finish (h, h.out.size(), n); }

void testRepeat()
{
    std::mt19937 g (41);
    int evolved = 0, repeated = 0;
    for (int run = 0; run < 900; ++run)
    {
        Host h; shuffle (h.p, g, true);
        h.p.fromSeed = roll (g, 0, 1) != 0; h.p.cyclePasses = 1;
        h.p.phrase = roll (g, 0, 3); h.p.loop = roll (g, 0, 4); h.p.swing = roll (g, 0, 1) ? roll (g, 0, 75) : 0;
        for (auto& v : h.p.voice) v.octave = roll (g, -2, 2);
        const double start = roll (g, 0, 3) == 0 ? roll (g, 0, 8000) / 1000.0 : roll (g, 0, 16) * 0.5;
        const double end = start + (roll (g, 0, 3) == 0 ? roll (g, 1500, 20000) / 1000.0 : roll (g, 4, 40) * 0.5);
        const int mode = run % 3;                        // 0: Play at the cycle start, 1: run in from before, 2: Play inside
        const int n = roll (g, 0, 1) ? 480 : roll (g, 32, 4000);
        cycle (h, start, end);
        if (mode == 1) h.ppq = start - roll (g, 1, 16) * 0.5;
        if (mode == 2) h.ppq = start + (end - start) * 0.6;
        std::vector<Tune> passes;
        for (int i = 0; i < 6; ++i)
        {
            const size_t from = h.out.size();
            h.playTo (end, n);
            std::vector<Ev> inside;
            for (size_t k = from; k < h.out.size(); ++k) if (h.out[k].beat >= start - 0.002) inside.push_back (h.out[k]);
            passes.push_back (tune (inside, start));
            h.ppq = start;
        }
        const int first = mode == 2 ? 1 : 0;
        // run in from before: the first pass is the one kept when the cycle starts where a chord starts anyway
        const bool onChord = std::fabs (start / pt::kRhythmBeats[h.p.rhythm] - std::round (start / pt::kRhythmBeats[h.p.rhythm])) < 1e-9;
        const int from = mode == 1 && ! onChord ? 1 : first;
        for (int i = from + 1; i < 6; ++i)
        {
            CHECK (passes[(size_t) i] == passes[(size_t) from], "run %d (mode %d, cycle %.3f to %.3f): pass %d is not pass %d (%d, %d)", run, mode, start, end, i, from, (int) passes[(size_t) i].size(), (int) passes[(size_t) from].size());
            ++repeated;
        }
        h.stop();
        CHECK (h.problems == 0 && h.sounding() == 0, "run %d: clean (%d)", run, h.problems);
        // Evolve goes on changing
        Host e; e.p = h.p; e.p.cyclePasses = 0; e.p.loop = 0; cycle (e, 0.0, 32.0);
        for (auto& v : e.p.voice) { v.freeze = false; v.enabled = true; }
        if (run < 100) { const Tune a = pass (e); const Tune b = pass (e); evolved += a != b; }
    }
    CHECK (evolved == 100, "Evolve: passes differ (%d of 100)", evolved);
    std::printf ("Cycle Passes Repeat: %d later passes identical to the kept one (Play at the cycle start, run in, Play inside; cycles off the grid)\n", repeated);

    // blocks that run over the cycle end, as Logic may send them
    for (int run = 0; run < 150; ++run)
    {
        Host h; shuffle (h.p, g, false); h.p.cyclePasses = 1; h.p.swing = run % 2 ? roll (g, 1, 75) : 0; h.p.loop = roll (g, 0, 4);
        cycle (h, 2.0, 2.0 + roll (g, 4, 30) * 0.5);
        const int n = roll (g, 100, 9000);
        std::vector<std::vector<int>> passes (1);
        while (passes.size() < 6)
        {
            const size_t from = h.out.size();
            h.run (n);
            for (size_t i = from; i < h.out.size(); ++i) if (h.out[i].on) { passes.back().push_back (h.out[i].channel * 100000 + h.out[i].pitch * 1000 + h.out[i].velocity); }
            if (h.ppq >= h.loopEnd - 1e-9) { h.ppq = h.loopStart + std::max (0.0, h.ppq - h.loopEnd); passes.emplace_back(); }
        }
        for (int i = 1; i < 5; ++i) CHECK (passes[(size_t) i] == passes[0], "uncut blocks, run %d (%d): pass %d (%d / %d)", run, n, i, (int) passes[(size_t) i].size(), (int) passes[0].size());
        h.stop();
        CHECK (h.problems == 0 && h.sounding() == 0, "uncut: clean (%d)", h.problems);
    }

    auto fresh = [] (Host& h, uint32_t seed) { h.p.seed = seed; h.p.cyclePasses = 1; h.p.ornament = 60; h.p.rhythm = 1; cycle (h, 8.0, 24.0); };
    for (uint32_t seed = 1; seed <= 120; ++seed)
    {
        const int v = (int) (seed % 4);
        {   // switching Repeat on during a pass keeps that pass; off again, they go on changing
            Host h; fresh (h, seed); h.p.cyclePasses = 0;
            pass (h); pass (h);
            const size_t from = h.out.size(); h.playTo (13.0); h.p.cyclePasses = 1;
            const Tune heard = finish (h, from);
            CHECK (pass (h) == heard && pass (h) == heard, "seed %u: switching Repeat on keeps the pass being heard", seed);
            h.p.cyclePasses = 0;
            CHECK (pass (h) != heard, "seed %u: and Evolve moves on", seed);
        }
        {   // controls stay live; putting them back brings the pass back
            Host h; fresh (h, seed); fourChannels (h);
            const Tune one = pass (h);
            const size_t from = h.out.size(); h.playTo (11.0); h.p.ornament = 100; h.p.voice[v].freeze = true; h.p.voice[(v + 1) % 4].enabled = false;
            const Tune changed = finish (h, from);
            h.p.ornament = 60; h.p.voice[v].freeze = false; h.p.voice[(v + 1) % 4].enabled = true;
            CHECK (changed != one && pass (h) == one, "seed %u: undone, the pass returns", seed);
            // frozen during a pass: the note is kept through the cycle point
            const size_t mid = h.out.size(); h.playTo (13.0); h.p.voice[v].freeze = true;
            const size_t frozen = h.out.size(); finish (h, mid);
            const Tune a = pass (h), b = pass (h);
            std::set<int> pitches;
            for (const auto& e : voice (h, v, frozen)) pitches.insert (e.pitch);
            CHECK (pitches.size() == 1 && a == b, "seed %u: the frozen voice keeps its note through the cycle point (%d)", seed, (int) pitches.size());
        }
        {   // a note played by hand, New Progression and a None key last to the end of the pass
            Host h; fresh (h, seed); fourChannels (h);
            const Tune one = pass (h);
            for (int kind = 0; kind < 3; ++kind)
            {
                h.p.target = kind == 0 ? 1 + v : 0;
                const size_t from = h.out.size(); h.playTo (12.5 + (seed % 5) * 0.25);
                h.run (512, { kind == 1 ? progression() : key (101) });
                const Tune changed = finish (h, from);
                if (kind == 0) CHECK (changed != one, "seed %u: the played note is in that pass", seed);
                CHECK (pass (h) == one, "seed %u: and not in the next (kind %d)", seed, kind);
            }
        }
        {   // played every pass (a region in the cycle): every pass the same, also right on the cycle start
            Host h; fresh (h, seed); h.p.target = seed % 5;
            std::vector<Tune> t;
            for (int i = 0; i < 5; ++i)
            {
                const size_t from = h.out.size();
                if (seed % 2) { h.run (64, { key (70, 0) }); }
                else { h.playTo (14.0); h.run (64, { key (70, 0) }); }
                t.push_back (finish (h, from));
            }
            CHECK (t[1] == t[2] && t[2] == t[3] && t[3] == t[4], "seed %u: a note in a region repeats", seed);
        }
        {   // another Seed: from the next pass, what that Seed plays from the cycle start, and that again
            Host h; fresh (h, seed); h.p.loop = (int) (seed % 4); h.p.fromSeed = seed % 8 < 4;
            pass (h); pass (h);
            const size_t from = h.out.size(); h.playTo (15.0); h.p.seed = seed + 500;
            finish (h, from);
            Host f; f.p = h.p; cycle (f, 8.0, 24.0);
            const Tune want = pass (f);
            const Tune a = pass (h), b = pass (h);
            CHECK (a == want && b == want, "seed %u: the new Seed from the cycle start", seed);
        }
        {   // Stop forgets, and so do other cycle edges
            Host h; fresh (h, seed); h.p.fromSeed = false;
            const Tune one = pass (h); pass (h); h.stop(); h.ppq = 8.0;
            const Tune two = pass (h);
            CHECK (two != one && pass (h) == two, "seed %u: after Stop a new pass is kept", seed);
            h.loopEnd = 28.0;
            const Tune three = pass (h);
            CHECK (pass (h) == three && three != two, "seed %u: other edges, another pass", seed);
        }
        {   // Loop Chords switched on during a repeating pass, and a New Progression after that
            Host h; fresh (h, seed);
            pass (h);
            const size_t from = h.out.size(); h.playTo (17.0); h.p.loop = 1 + (int) (seed % 4);
            finish (h, from);
            const Tune a = pass (h);
            CHECK (pass (h) == a, "seed %u: with the loop, identical again", seed);
            const size_t mid = h.out.size(); h.playTo (13.0); h.run (64, { progression() });
            finish (h, mid);
            CHECK (pass (h) == a, "seed %u: New Progression undone at the cycle point, loop and all", seed);
        }
    }
}

// ------------------------------------------------------------------------------------------------ Phrase Cadence

// the chord (scale step) of each of `count` chord places from `from` on, listening in the middle of each
std::vector<int> chords (Host& h, int count, double length = 4.0, double from = 0.0)
{
    std::vector<int> d;
    for (int i = 0; i < count; ++i) { h.playTo (from + i * length + length * 0.5, 4096); d.push_back (h.engine->status().degree); }
    return d;
}

void testCadence()
{
    const std::set<int> noFifth { 6, 15, 22, 23, 24, 26 };    // Locrian, Enigmatic, Iwato, Whole Tone, Octatonic W-H, Prometheus
    for (int s = 0; s < pt::kNumScales; ++s)
    {
        const int d = pt::dominantDegree (s);
        CHECK (pt::kScales[s].step[d] == (noFifth.count (s) ? 6 : 7), "scale %d: dominant %d semitones", s, pt::kScales[s].step[d]);
    }
    std::mt19937 g (53);
    long long cadences = 0;
    for (int run = 0; run < 900; ++run)
    {
        Host h; fourChannels (h); shuffle (h.p, g, false); fourChannels (h);
        h.p.scale = run % 28; h.p.phrase = 1 + run % 3; h.p.ornament = 100; h.p.rhythm = run % 3; h.p.rate = run % 5 == 0 ? 0 : run % 8;
        const int size = pt::kPhraseChords[h.p.phrase];
        const double length = std::max ((double) pt::kRhythmBeats[h.p.rhythm], pt::kRateBeats[h.p.rate]);
        const int begin = roll (g, 0, 40);               // Play anywhere in the song
        h.ppq = begin * length;
        for (int i = begin; i < begin + 40; ++i)
        {
            if (i == begin + 25) h.ppq += (double) (size * 3 + 5) * length;          // and move the playhead
            const int slot = (int) std::floor (h.ppq / length + 1e-6);
            const size_t from = h.out.size();
            h.playTo (slot * length + length * 0.5, 4096);
            const auto s = h.engine->status();
            const int place = slot % size;
            CHECK (s.phrasePlace == place + 1 && s.phraseSize == size, "run %d: chord %d of %d (%d)", run, place + 1, size, s.phrasePlace);
            if (i == begin) { CHECK (s.degree == 0 && s.cadence == 0, "run %d: a progression starts on the tonic wherever it starts", run); }
            else if (place >= size - 2)
            {
                const int want = place == size - 2 ? pt::dominantDegree (h.p.scale) : 0;
                CHECK (s.degree == want && s.cadence == (place == size - 2 ? 1 : 2), "run %d slot %d: step %d, wanted %d", run, slot, s.degree, want);
                const auto t = pt::triadOn (h.p.scale, want, h.p.root);
                const auto ons = h.ons (from);
                for (const auto& e : ons)
                    if (std::fabs (e.beat - ons[0].beat) < 1e-9)
                        CHECK (e.channel == 4 ? pc (e.pitch) == t.root : inTriad (e.pitch, t), "run %d: the cadence chord is struck plain", run);
                ++cadences;
            }
            else CHECK (s.cadence == 0, "run %d: no cadence elsewhere", run);
            h.playTo ((slot + 1) * length, 4096);
        }
        h.stop();
        CHECK (h.problems == 0 && h.sounding() == 0, "clean");
        // New Progression on the dominant's place
        const double step = pt::kRateBeats[h.p.rate], dominant = (size - 2) * length;
        Host n; n.p = h.p; n.playTo (dominant + 0.01); n.run (64, { progression() });
        n.playTo ((std::floor (n.ppq / step) + 1.0) * step + 0.01);              // the next step, wherever its place is
        CHECK (n.engine->status().degree == 0 && n.engine->status().cadence == 0, "run %d: a new progression starts on the tonic there too", run);
    }
    // up to the first cadence the music is as without
    for (uint32_t seed = 1; seed <= 200; ++seed)
    {
        Host a, b; a.p.seed = b.p.seed = seed; a.p.ornament = b.p.ornament = 70; b.p.phrase = 2;
        a.playTo (23.9); b.playTo (23.9);
        CHECK (tune (a.out) == tune (b.out), "seed %u: same until the dominant", seed);
    }
    std::printf ("Phrase Cadence: %lld cadence chords checked over all scales, lengths and rates, with the playhead moved\n", cadences);
}

// ------------------------------------------------------------------------------------------------ Loop Chords

void testLoop()
{
    long long checked = 0;
    for (uint32_t seed = 1; seed <= 500; ++seed)
    {
        const int which = 1 + (int) (seed % 4), size = pt::kLoopChords[which];
        auto setUp = [&] (Host& h) { h.p.seed = seed; h.p.scale = (int) (seed % 28); h.p.ornament = 50; h.p.cadence = 20; };
        Host plain; setUp (plain);
        const auto free = chords (plain, 60);
        {   // on from Play: the first chords as ever, then round and round, each on its own bar
            Host h; setUp (h); h.p.loop = which;
            const auto d = chords (h, 56);
            for (int i = 0; i < 56; ++i, ++checked) CHECK (d[(size_t) i] == free[(size_t) (i % size)], "seed %u: chord %d of the loop", seed, i);
            const auto s = h.engine->status();
            CHECK (s.loopSize == size && s.loopHave == size && s.loopPlace == 55 % size + 1, "seed %u: shown %d %d %d", seed, s.loopSize, s.loopHave, s.loopPlace);
            // Stop and Play: the loop is kept, and the music is the same from the top
            h.stop(); h.ppq = 0.0; const size_t from = h.out.size(); chords (h, 40); h.stop();
            Host again; setUp (again); again.p.loop = which; chords (again, 40); again.stop();
            CHECK (tune (std::vector<Ev> (h.out.begin() + (long) from, h.out.end())) == tune (again.out), "seed %u: Play again, the same", seed);
        }
        // switched on during chord m: the last chords heard, from the next change
        const int m = (int) (seed % 23);
        Host h; setUp (h);
        chords (h, m + 1);
        h.p.loop = which;
        const auto later = chords (h, 56 - m - 1, 4.0, (m + 1) * 4.0);
        auto want = [&] (int slot)                       // the chord of a bar once it goes round
        {
            if (m + 1 < size) return free[(size_t) (slot % size)];
            return free[(size_t) (m + 1 - size + (((slot - m - 1) % size) + size) % size)];
        };
        for (int i = m + 1; i < 56; ++i, ++checked)
            CHECK (later[(size_t) (i - m - 1)] == (i < size ? free[(size_t) i] : want (i)), "seed %u, on at chord %d, size %d: chord %d", seed, m, size, i);
        // saved and brought back in a new copy: the same chords on the same bars
        const pt::LoopMemory memory = h.engine->loopMemory();
        CHECK (memory.count >= size, "seed %u: something to save (%d)", seed, memory.count);
        Host b; setUp (b); b.p.loop = which; b.engine->restoreLoop (memory);
        CHECK (b.engine->loopMemory().count == memory.count && b.engine->loopMemory().anchor == memory.anchor, "kept before it has run");
        const auto back = chords (b, 40);
        for (int i = 0; i < 40; ++i, ++checked) CHECK (back[(size_t) i] == want (i), "seed %u: reopened, chord %d", seed, i);
        // moving the playhead: still the chord of that bar
        std::mt19937 g (seed);
        for (int i = 0; i < 20; ++i)
        {
            const int bar = roll (g, 0, 200);
            b.ppq = bar * 4.0 + 1.0; b.playTo (bar * 4.0 + 2.0, 4096); ++checked;
            CHECK (b.engine->status().degree == want (bar), "seed %u: after a jump to bar %d", seed, bar);
        }
        // another key and a smaller scale and back
        b.p.scale = 16; b.p.root = 5; chords (b, 5, 4.0, 400.0); b.p.scale = (int) (seed % 28); b.p.root = 0;
        b.ppq = 800.0; b.playTo (802.0); CHECK (b.engine->status().degree == want (200), "seed %u: the loop survives another scale", seed);
        // another length and back gives the same chords again
        const pt::LoopMemory before = b.engine->loopMemory();
        b.p.loop = 1; chords (b, 5, 4.0, 804.0); b.p.loop = which; b.ppq = 840.0; b.playTo (842.0);
        CHECK (b.engine->status().degree == want (210) && b.engine->loopMemory().count == before.count, "seed %u: length changed and changed back", seed);
        // New Progression drops it: the tonic, new chords, and then those go round
        b.ppq = 900.0; b.playTo (900.5); b.run (64, { progression() });
        const auto after = chords (b, 3 * size, 4.0, 900.0);
        CHECK (after[0] == 0, "seed %u: the tonic (%d)", seed, after[0]);
        for (int i = size; i < 3 * size; ++i, ++checked) CHECK (after[(size_t) i] == after[(size_t) (i % size)], "seed %u: the new loop, chord %d", seed, i);
        // another Seed drops it too
        b.p.seed = seed + 1000; b.ppq = 2000.0; b.playTo (2000.5);
        CHECK (b.engine->status().loopHave == 1 && b.engine->loopMemory().count == 0, "seed %u: a new Seed starts a new loop (%d)", seed, b.engine->status().loopHave);
        // Off: on from the chord that is sounding, no loop any more
        b.p.loop = 0; b.playTo (2002.0);
        CHECK (b.engine->status().loopSize == 0 && b.engine->loopMemory().count == 0, "off");
        // with the Phrase Cadence: it takes its places, the loop goes on underneath
        Host c; setUp (c); c.p.loop = which; c.p.phrase = 1;
        const auto both = chords (c, 48);
        Host first; setUp (first); first.p.phrase = 1;
        const auto start = chords (first, size);
        for (int i = size; i < 48; ++i, ++checked)
        {
            const int place = i % 4;
            const int expect = place == 2 ? pt::dominantDegree (c.p.scale) : place == 3 ? 0 : start[(size_t) (i % size)];
            CHECK (both[(size_t) i] == expect, "seed %u: loop with cadence, chord %d: %d, wanted %d", seed, i, both[(size_t) i], expect);
        }
        // a partly collected loop is not saved, and Play starts collecting again
        Host p; setUp (p); p.p.loop = 4; chords (p, 5);
        CHECK (p.engine->loopMemory().count == 0 && p.engine->status().loopHave == 5, "collecting (%d)", p.engine->status().loopHave);
        p.stop(); p.ppq = 0.0; chords (p, 2);
        CHECK (p.engine->status().loopHave == 2, "collecting again (%d)", p.engine->status().loopHave);
    }
    // 1 beat at 1/2 changes every 2 beats: the loop and the phrase count what is heard
    Host h; h.p.rhythm = 0; h.p.rate = 0; h.p.loop = 2;
    const auto d = chords (h, 24, 2.0);
    for (int i = 4; i < 24; ++i) CHECK (d[(size_t) i] == d[(size_t) (i % 4)], "1 beat at 1/2: chord %d", i);
    std::printf ("Loop Chords: %lld chords checked (from Play, switched on later, reopened, playhead moved, with the cadence)\n", checked);
}

// ------------------------------------------------------------------------------------------------ Swing

void testSwing()
{
    std::mt19937 g (61);
    long long moved = 0;
    for (int run = 0; run < 800; ++run)
    {
        Host a; shuffle (a.p, g, false); fourChannels (a);
        for (auto& v : a.p.voice) v.enabled = true;
        a.p.rate = run % 8;
        Host b; b.p = a.p; b.p.swing = run % 4 == 0 ? 75 : roll (g, 1, 75);
        const double step = pt::kRateBeats[a.p.rate], share = pt::isTripletRate (a.p.rate) ? 0.0 : b.p.swing / 100.0;
        const double end = 64.0 * step + step * 0.9;
        a.playTo (end, roll (g, 32, 4000)); b.playTo (end, roll (g, 32, 4000));
        const auto x = a.ons(), y = b.ons();
        CHECK (x.size() == y.size(), "run %d: the same number of notes (%d, %d)", run, (int) x.size(), (int) y.size());
        for (size_t i = 0; i < std::min (x.size(), y.size()); ++i, ++moved)
        {
            const long long k = std::llround (x[i].beat / step);
            const double want = k * step + ((k & 1) != 0 ? share * step : 0.0);
            CHECK (x[i].channel == y[i].channel && x[i].pitch == y[i].pitch && x[i].velocity == y[i].velocity && std::fabs (y[i].beat - want) < 1e-6,
                   "run %d rate %d swing %d: note %d at %f, wanted %f", run, a.p.rate, b.p.swing, (int) i, y[i].beat, want);
        }
        if (share == 0.0)
        {
            bool same = tune (a.out) == tune (b.out);
            CHECK (same, "run %d: no swing on triplets", run);
        }
        b.stop();
        CHECK (b.problems == 0 && b.sounding() == 0, "clean");
        // at Gate 100 % a voice's notes meet end to end
        Host c; c.p = b.p; for (auto& v : c.p.voice) v.gate = 100;
        c.playTo (end);
        for (int ch = 1; ch <= 4; ++ch)
        {
            double off = -1.0;
            for (const auto& e : c.out) if (e.channel == ch)
            {
                if (e.on) { if (off >= 0) CHECK (std::fabs (e.beat - off) < 1e-6, "run %d: voice %d: off at %f, next at %f", run, ch, off, e.beat); }
                else off = e.beat;
            }
        }
    }
    // Swing moving all the time never loses or doubles a step
    for (int run = 0; run < 300; ++run)
    {
        Host a; shuffle (a.p, g, false); fourChannels (a);
        Host b; b.p = a.p;
        const double end = 200.0 * pt::kRateBeats[a.p.rate];
        a.playTo (end + 0.9 * pt::kRateBeats[a.p.rate]);
        while (b.ppq < end + 0.9 * pt::kRateBeats[a.p.rate] - 1e-9)
        {
            if (roll (g, 0, 5) == 0) b.p.swing = roll (g, 0, 3) == 0 ? 0 : roll (g, 0, 75);
            b.run (std::max (1, std::min (roll (g, 16, 2000), (int) std::llround ((end + 0.9 * pt::kRateBeats[a.p.rate] - b.ppq) / b.perSample()))));
        }
        auto notes = [] (const Host& h) { std::vector<int> v; for (const auto& e : h.ons()) v.push_back (e.channel * 100000 + e.pitch * 1000 + e.velocity); return v; };
        auto x = notes (a), y = notes (b);
        const size_t n = std::min (x.size(), y.size());
        CHECK (x.size() <= y.size() + 4 && y.size() <= x.size() + 4 && std::equal (x.begin(), x.begin() + (long) n, y.begin()), "moving swing, run %d: %d and %d notes", run, (int) x.size(), (int) y.size());
        b.stop();
        CHECK (b.problems == 0 && b.sounding() == 0, "moving swing: clean (%d)", b.problems);
    }
    // Play between a step's straight and late time still plays it
    Host s; s.p.swing = 60; s.ppq = 4.5 + 0.1; s.playTo (5.2);
    CHECK (! s.ons().empty() && std::fabs (s.ons()[0].beat - 4.8) < 1e-6, "Play just before a late step (%f)", s.ons().empty() ? -1.0 : s.ons()[0].beat);
    // a key between a step's straight and late time wins over that step, also where the chord changes
    int keys = 0;
    for (int run = 0; run < 1200; ++run)
    {
        Host h; fourChannels (h); h.p.seed = (uint32_t) (run + 1); h.p.swing = 20 + run % 56; h.p.target = 1 + run % 4; h.p.ornament = 80;
        h.p.rate = run % 2 ? 1 : 2; h.p.rhythm = run % 3 == 0 ? 0 : 2;
        const double step = pt::kRateBeats[h.p.rate], share = h.p.swing / 100.0;
        const int k = 2 * (3 + run % 9) + 1;              // a late step (at 1/4 with "1 beat": a chord change)
        const double grid = k * step, late = grid + share * step;
        const double when = grid + (run % 7 == 0 ? -0.0015 : (run % 11) / 11.0 * (late - grid - 0.004));
        const long long sample = std::llround (when / h.perSample());
        const int block = 64 + run % 700;
        while (h.clock + block <= sample) h.run (block);
        const size_t from = h.out.size();
        h.run (block, { key (101, (int) (sample - h.clock)) });
        h.playTo (late + 0.01, 256);
        const auto n = voice (h, h.p.target - 1, from);
        std::vector<Ev> around;
        for (const auto& e : n) if (e.beat > when - 0.002) around.push_back (e);
        CHECK (around.size() == 1 && around[0].pitch == 101 && std::llabs (around[0].sample - sample) <= 1, "swing key, run %d: %d notes, first %d at %f (key at %f, step %f)", run, (int) around.size(), around.empty() ? -1 : around[0].pitch, around.empty() ? -1.0 : around[0].beat, when, late);
        h.playTo (late + 8.0); h.stop();
        CHECK (h.problems == 0 && h.sounding() == 0, "clean");
        ++keys;
    }
    // with no Target, such a key starts the new progression on that step
    for (int run = 0; run < 200; ++run)
    {
        Host h; h.p.seed = (uint32_t) (run + 1); h.p.swing = 70; h.p.rate = 1; h.p.rhythm = 0;
        h.playTo (9.1); h.run (64, { key (60) });
        const size_t from = h.out.size();
        h.playTo (9.9);
        CHECK (h.engine->status().degree == 0 && ! h.ons (from).empty() && std::fabs (h.ons (from)[0].beat - 9.7) < 1e-6, "run %d: new progression on the late step", run);
    }
    std::printf ("Swing: %lld notes at their swung places (same notes as straight), %d keys played just ahead of a late step\n", moved, keys);
}

// ------------------------------------------------------------------------------------------------ Octave

void testOctave()
{
    std::mt19937 g (71);
    long long moved = 0;
    for (int run = 0; run < 600; ++run)
    {
        Host a; shuffle (a.p, g, true); fourChannels (a);
        Host b; b.p = a.p;
        for (auto& v : b.p.voice) v.octave = roll (g, -2, 2);
        a.playTo (64.0); b.playTo (64.0);
        CHECK (a.out.size() == b.out.size(), "run %d: same messages", run);
        for (size_t i = 0; i < std::min (a.out.size(), b.out.size()); ++i, ++moved)
        {
            const Ev& x = a.out[i]; const Ev& y = b.out[i];
            CHECK (x.sample == y.sample && x.on == y.on && x.channel == y.channel && x.velocity == y.velocity && y.pitch == pt::shifted (x.pitch, b.p.voice[x.channel - 1].octave),
                   "run %d: message %d: %d becomes %d", run, (int) i, x.pitch, y.pitch);
        }
    }
    for (int v = 0; v < 4; ++v)
        for (int octave : { -2, -1, 1, 2 })
        {
            // a sounding note ends as it started; the next one moves
            Host h; fourChannels (h); h.p.voice[v].gate = 100; h.p.activity = 0; h.playTo (5.1, 128);
            int sounding = -1; for (int p = 0; p < 128; ++p) if (h.on[v][p]) sounding = p;
            const size_t from = h.out.size();
            h.p.voice[v].octave = octave; h.run (64);
            CHECK (h.on[v][sounding], "voice %d: not cut", v);
            h.playTo (24.0);
            for (const auto& e : h.out) if (e.channel == v + 1 && ! e.on && e.sample >= h.out[from].sample) { CHECK (e.pitch == sounding, "its own note ends first"); break; }
            // a frozen voice moves with the knob, and a played note sounds as played and stays there
            h.p.voice[v].freeze = true; h.playTo (28.0);
            const int held = voice (h, v).back().pitch;
            h.p.voice[v].octave = 0; const size_t at = h.out.size(); h.playTo (48.0);
            CHECK (! voice (h, v, at).empty() && voice (h, v, at).back().pitch == held - 12 * octave, "frozen: moves with Octave");
            h.p.voice[v].octave = octave; h.p.target = v + 1; const size_t k = h.out.size(); h.run (64, { key (67) }); h.playTo (80.0);
            CHECK (voice (h, v, k).size() > 2, "plays on");
            for (const auto& e : voice (h, v, k)) CHECK (e.pitch == 67, "voice %d octave %d: the played note, as played (%d)", v, octave, e.pitch);
            CHECK (h.engine->status().keeps[v] == 67, "shown");
            int notes[4]; h.engine->heldNotes (notes);
            Host r; r.p = h.p; r.engine->restoreHeld (notes); r.playTo (16.0);
            for (const auto& e : voice (r, v)) CHECK (e.pitch == 67, "reopened (%d)", e.pitch);
            h.stop();
            // played while stopped: also as played
            h.run (64, { key (74) });
            CHECK (h.on[v][74], "stopped: as played");
            h.run (64, { release (74) });
            CHECK (h.sounding() == 0 && h.problems == 0, "clean");
        }
    CHECK (pt::shifted (127, 2) == 127 && pt::shifted (0, -2) == 0 && pt::shifted (120, 1) == 120 && pt::shifted (60, -2) == 36, "folded into range");
    std::printf ("Octave: %lld messages moved by whole octaves, nothing else changed\n", moved);
}

// ------------------------------------------------------------------------------------------------ everything at once

void fuzzExtras (unsigned seed, int blocks)
{
    std::mt19937 g (seed);
    Host h;
    for (int i = 0; i < blocks; ++i)
    {
        if (roll (g, 0, 4) == 0)
        {
            auto& p = h.p;
            switch (roll (g, 0, 15))
            {
                case 0: p.scale = roll (g, 0, 27); break;   case 1: p.rhythm = roll (g, 0, 5); break;   case 2: p.rate = roll (g, 0, 7); break;
                case 3: p.activity = roll (g, 0, 100); break; case 4: p.outputMode = roll (g, 0, 1); break; case 5: p.target = roll (g, 0, 4); break;
                case 6: p.voice[roll (g, 0, 3)].enabled = roll (g, 0, 2) != 0; break;
                case 7: p.voice[roll (g, 0, 3)].freeze = roll (g, 0, 2) == 0; break;
                case 8: p.voice[roll (g, 0, 3)].gate = roll (g, 10, 100); break;
                case 9: if (roll (g, 0, 4) == 0) p.seed = (uint32_t) roll (g, 1, 9999); break;
                case 10: p.cyclePasses = roll (g, 0, 1); break;
                case 11: p.phrase = roll (g, 0, 3); break;
                case 12: p.loop = roll (g, 0, 4); break;
                case 13: p.swing = roll (g, 0, 2) == 0 ? 0 : roll (g, 0, 75); break;
                case 14: p.voice[roll (g, 0, 3)].octave = roll (g, -2, 2); break;
                default: p.fromSeed = roll (g, 0, 1) != 0; break;
            }
        }
        if (roll (g, 0, 39) == 0) h.playing = ! h.playing;
        if (roll (g, 0, 59) == 0) h.ppq = roll (g, 0, 200) * 0.25 + (roll (g, 0, 1) ? 0.0 : roll (g, 0, 999) / 1000.0) - 4.0;
        if (roll (g, 0, 99) == 0) { h.looping = ! h.looping; h.loopStart = roll (g, 0, 8) * (roll (g, 0, 1) ? 1.0 : 0.37); h.loopEnd = h.loopStart + roll (g, 1, 16) * (roll (g, 0, 1) ? 0.5 : 0.31); }
        if (roll (g, 0, 299) == 0) h.engine->reset();
        if (roll (g, 0, 399) == 0) { int held[4]; h.engine->heldNotes (held); h.engine->restoreHeld (held); h.engine->restoreLoop (h.engine->loopMemory()); }
        const int n = roll (g, 0, 29) == 0 ? roll (g, 0, 1) : roll (g, 2, 3000);
        std::vector<C> c;
        int at = 0;
        while (roll (g, 0, 3) == 0 && c.size() < 12)
        {
            at = std::min (std::max (0, n - 1), at + roll (g, 0, std::max (0, n - 1)));
            switch (roll (g, 0, 7))
            {
                case 0: c.push_back (progression (at)); break;
                case 1: c.push_back (allOff (at)); break;
                case 2: case 3: case 4: c.push_back (key (40 + roll (g, 0, 5) * 5 + roll (g, 0, 2), at, roll (g, 1, 127), roll (g, 0, 2))); break;
                default: c.push_back (release (40 + roll (g, 0, 5) * 5 + roll (g, 0, 2), at, roll (g, 0, 2))); break;
            }
        }
        if (roll (g, 0, 199) == 0) { h.current = n; h.lastOffset = 0; h.engine->bypass (h.block (n), h); if (h.playing) h.ppq += n * h.perSample(); h.clock += n; }
        else h.run (n, c);
        CHECK (h.sounding() == h.engine->soundingCount(), "extras block %d: %d sounding, the engine thinks %d", i, h.sounding(), h.engine->soundingCount());
        const auto s = h.engine->status();
        CHECK (s.degree >= 0 && s.degree < 12 && s.loopPlace <= s.loopSize && s.loopHave <= s.loopSize && s.phrasePlace <= s.phraseSize, "status in range");
        if (h.looping && h.ppq >= h.loopEnd && h.ppq < h.loopEnd + 1.0) h.ppq = h.loopStart + (roll (g, 0, 1) ? h.ppq - h.loopEnd : 0.0);
    }
    h.stop();
    CHECK (h.sounding() == 0 && h.problems == 0, "extras fuzz %u: %d sounding, %d problems", seed, h.sounding(), h.problems);
    std::printf ("stuck-note fuzz with the extras %u: %d blocks, %d messages, nothing left sounding, %d problems\n", seed, blocks, (int) h.out.size(), h.problems);
}
}

void testExtras()
{
    testFrozen();
    testRepeat();
    testCadence();
    testLoop();
    testSwing();
    testOctave();
    fuzzExtras (5, 200000);
    fuzzExtras (6, 200000);
    fuzzExtras (20261205, 200000);
}
