// Feeds scenarios to the engine and prints every note it sends. tools/parity/compare.js writes the scenarios, runs the
// reference script on the same ones and compares.
//   input:  B playing ppq bpm sampleRate numSamples looping loopStart loopEnd
//             commands  then for each: type offset channel key velocity        (type as pt::Command::Type)
//             root scale rhythm cadence rate activity ornament spread outputMode target
//             then for each of the four voices: enabled freeze velocity variance gate
//             seed fromSeed
//           E        (end of one scenario: a new engine for the next)
//   output: block beat on channel pitch velocity offset        and  E at the end of each scenario
#include "pt/Engine.h"

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

namespace
{
    struct Print final : pt::Sink
    {
        long block = 0;
        void note (int offset, double beat, bool on, int channel, int pitch, int velocity) override
        {
            std::printf ("%ld %.12f %d %d %d %d %d\n", block, beat, on ? 1 : 0, channel, pitch, velocity, offset);
        }
    };

    int integer()
    {
        int v = 0;
        if (std::scanf ("%d", &v) != 1) { std::fprintf (stderr, "bad scenario: number expected\n"); std::exit (1); }
        return v;
    }
    double real()
    {
        double v = 0;
        if (std::scanf ("%lf", &v) != 1) { std::fprintf (stderr, "bad scenario: number expected\n"); std::exit (1); }
        return v;
    }
}

int main()
{
    auto engine = std::make_unique<pt::Engine>();
    Print sink;
    char tag[4];
    while (std::scanf ("%3s", tag) == 1)
    {
        if (tag[0] == 'E') { std::printf ("E\n"); engine = std::make_unique<pt::Engine>(); sink.block = 0; continue; }
        pt::Block b;
        b.playing = integer() != 0; b.havePosition = true;
        b.ppq = real(); b.bpm = real(); b.sampleRate = real(); b.numSamples = integer();
        b.looping = integer() != 0; b.loopStart = real(); b.loopEnd = real();
        std::vector<pt::Command> commands ((size_t) integer());
        for (auto& c : commands)
        {
            c.type = (pt::Command::Type) integer(); c.offset = integer(); c.channel = integer(); c.key = integer(); c.velocity = integer();
        }
        pt::Params p;
        p.root = integer(); p.scale = integer(); p.rhythm = integer(); p.cadence = integer(); p.rate = integer();
        p.activity = integer(); p.ornament = integer(); p.spread = integer(); p.outputMode = integer(); p.target = integer();
        for (auto& v : p.voice)
        {
            v.enabled = integer() != 0; v.freeze = integer() != 0; v.velocity = integer(); v.variance = integer(); v.gate = integer();
        }
        p.seed = (uint32_t) integer();
        p.fromSeed = integer() != 0;
        engine->process (p, b, commands.data(), (int) commands.size(), sink);
        ++sink.block;
    }
    return 0;
}
