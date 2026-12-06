// A pretend Logic around the engine, for the engine tests.
#pragma once

#include "pt/Engine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <set>
#include <vector>

namespace pttest
{
inline long long checks = 0, failures = 0;
#define CHECK(c, ...) do { ++checks; if (! (c)) { if (++failures <= 25) { std::printf ("FAIL line %d: %s  ", __LINE__, #c); std::printf (__VA_ARGS__); std::printf ("\n"); } } } while (0)

struct Ev { long long sample; int offset; double beat; bool on; int channel, pitch, velocity; };

using C = pt::Command;
inline C key (int pitch, int offset = 0, int velocity = 99, int channel = 0) { return { C::Type::KeyDown, offset, channel, pitch, velocity }; }
inline C release (int pitch, int offset = 0, int channel = 0)                { return { C::Type::KeyUp, offset, channel, pitch, 0 }; }
inline C progression (int offset = 0)                                        { return { C::Type::NewProgression, offset, 0, 0, 0 }; }
inline C allOff (int offset = 0)                                             { return { C::Type::AllOff, offset, 0, 0, 0 }; }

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
inline std::vector<long long> tune (const std::vector<Ev>& v, double from = 0.0)
{
    std::vector<long long> r;
    for (const auto& e : v)
        if (e.on) { r.push_back (std::llround ((e.beat - from) * 96000)); r.push_back (e.channel * 1000000 + e.pitch * 1000 + e.velocity); }
    return r;
}

inline void fourChannels (Host& h) { h.p.outputMode = 1; }

// notes by voice, in four channel mode: note-ons only
inline std::vector<Ev> voice (const Host& h, int v, size_t from = 0)
{
    std::vector<Ev> r;
    for (const auto& e : h.ons (from)) if (e.channel == v + 1) r.push_back (e);
    return r;
}

inline int pc (int p) { return p % 12; }
inline bool inTriad (int pitch, const pt::Triad& t) { return pc (pitch) == t.root || pc (pitch) == t.third || pc (pitch) == t.fifth; }
}
