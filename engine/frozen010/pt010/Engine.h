// The Partimento engine: the four-voice quartet (your script), locked to Logic's transport, and the note keeper that
// makes stuck notes impossible. Plain C++, no plugin code, no memory allocation while running.
//
// It plays the same notes as tools/scripter/baroque_quartet_generator_v4_reference.js (the script with the approved
// fixes); tools/parity/ checks that. Rules on top of the script:
//  - The grid is the song position: a step falls on every multiple of the Figuration Rate counted from bar 1 beat 1,
//    and a new chord on every multiple of the Harmonic Rhythm. The first step after Play, a jump, a cycle wrap or a
//    new progression takes a new chord at once.
//  - Every note belongs to one voice, and its note-off is sent from that record. Two voices on one pitch and channel:
//    the second strikes the note again, and the note-off goes out when the last of them ends.
//  - Transport stop, a jump, a cycle wrap, reset, bypass and All Notes Off end every sounding note at once. Switching
//    a voice off ends its note at once.
//  - A control changed while a note sounds: the note ends when it was already due; the change applies from the next
//    step; the note-off goes to the channel the note started on.
//  - On Play = From Seed: pressing Play starts the music again from the Seed. Carry On: it continues, like the script.
//    A frozen voice keeps its note either way. Passes of a cycle keep evolving.
//  - Changing the Seed starts again from the new Seed at the next step.
//  - Keys act at their exact moment. A key that takes over a voice at the very moment of a step wins over that step;
//    a key that starts a new progression at the very moment of a step (or a hair after it) takes that step.
//  - While stopped, a key that takes over a voice sounds only while it is held.

#pragma once

#include "pt010/Music.h"

#include <cstdint>

namespace pt010
{
    inline constexpr double kJumpTolerance = 0.02;       // quarter notes: a bigger surprise in the song position is a jump
    inline constexpr double kStartTolerance = 0.001;     // quarter notes: a step this far before the start is still played
    inline constexpr double kKeyTolerance = 0.002;       // quarter notes: a key this close to a step counts as "at" it
    inline constexpr int kMaxCommands = 1024;

    struct VoiceParams
    {
        bool enabled = true, freeze = false;
        int velocity = 70, variance = 10, gate = 90;
    };

    struct Params
    {
        int root = 0, scale = 0, rhythm = 2, cadence = 60, rate = 2, activity = 35, ornament = 35, spread = 50;
        int outputMode = 0;                              // 0: all on channel 1, 1: S A T B on channels 1 to 4
        int target = 0;                                  // 0: none, 1 to 4: the voice a played key takes over
        VoiceParams voice[kVoices] = { { true, false, 70, 10, 90 }, { true, false, 65, 10, 90 },
                                       { true, false, 62, 10, 88 }, { true, false, 75, 8, 92 } };
        uint32_t seed = 1;
        bool fromSeed = true;                            // On Play: From Seed (false: Carry On)
    };

    Params clamped (const Params&);

    struct Block
    {
        bool playing = false, havePosition = false;
        double ppq = 0.0;                    // song position of the block's first sample, in quarter notes (bar 1 beat 1 = 0)
        double bpm = 120.0, sampleRate = 44100.0;
        int numSamples = 0;
        bool looping = false;
        double loopStart = 0.0, loopEnd = 0.0;
    };

    // Things that arrive inside a block, in time order.
    struct Command
    {
        enum class Type { NewProgression, KeyDown, KeyUp, AllOff };
        Type type = Type::NewProgression;
        int offset = 0;
        int channel = 0, key = 0, velocity = 0;          // KeyDown, KeyUp: the player's key (channel 0 to 15)
    };

    struct Sink
    {
        virtual ~Sink() = default;
        virtual void note (int offset, double beat, bool on, int channel /* 1 to 16 */, int pitch, int velocity) = 0;
    };

    struct Status                            // what the panel shows
    {
        bool running = false;
        bool haveChord = false;
        int degree = 0, root = 0, scale = 0;             // the current chord: its step, in this key and scale
        int pitch[kVoices] = { -1, -1, -1, -1 };         // the note each voice is sounding now (-1: none)
        int keeps[kVoices] = { -1, -1, -1, -1 };         // the note each voice would hold if frozen (-1: none yet)
    };

    class Engine
    {
    public:
        void process (const Params& params, const Block& block, const Command* commands, int numCommands, Sink& sink);
        void bypass (const Block& block, Sink& sink);    // call instead of process while bypassed
        void reset();                                    // the host reset the plugin: the next block ends every note

        // The notes frozen voices keep, to be saved with the project (-1: that voice has no note yet).
        void heldNotes (int (&out)[kVoices]) const;
        void restoreHeld (const int (&held)[kVoices]);   // from a loaded project

        Status status() const;
        int soundingCount() const;                       // notes (channel and pitch) the engine has on at this moment

    private:
        // ---- the quartet (the script's state) ----
        struct Voice
        {
            int anchor = 60;                 // the chord note it was given
            int previous = -1;               // the note it last played (-1: none yet)
            int ticks = 0;                   // steps still to hold
            bool hasNote = false;            // false while the anchor is only a placeholder
            // the note keeper
            bool on = false;
            int channel = 1, pitch = 0;
            double due = 0.0;                // song position the note ends at
            bool keyed = false;              // a take-over made while stopped: ends when its key is released
            int keyChannel = 0, key = 0;
        };
        Voice voices[kVoices] = { { 60 }, { 55 }, { 50 }, { 40 } };
        uint32_t rng = 1;
        int degree = 0;
        bool needChord = true, fresh = true;
        long long lastStepTick = 0;
        bool haveChord = false;
        int chordDegree = 0, chordRoot = 0, chordScale = 0;

        // ---- transport ----
        bool seeded = false;
        uint32_t appliedSeed = 0;
        bool wasRunning = false, allOffPending = false, resetSeen = false;
        double expectedPpq = 0.0, lastBoundary = 0.0;
        double loopOvershoot = -1.0;                     // >= 0: the last block reached the cycle end, by this much
        bool restorePending = false;
        int restored[kVoices] = { -1, -1, -1, -1 };
        Command carried[64] {};                          // keys that came after a cycle end inside one block
        int numCarried = 0;

        struct Timing { double ppq0, quartersPerSample; int last; };

        double random();
        void restart (const Params&);                    // back to the Seed; frozen voices keep their notes
        void newProgression (const Params&);
        void advanceChord (const Params&);
        int pickNextDegree (int from, int numDegrees, int cadence);
        int pickHoldTicks (int activity);
        void step (const Params&, double beat, long long tick, int takenVoice, const Timing&, Sink&);
        void takeOver (int v, const Params&, const Command&, double beat, bool atStep, const Timing&, Sink&);
        void takeWhileStopped (int v, const Params&, const Command&, double beat, const Timing&, Sink&);
        int takeNote (int v, int pitch);

        static int offsetOf (const Timing&, double beat);
        bool isSounding (int channel, int pitch) const;
        void endVoice (int v, double beat, const Timing&, Sink&);
        void startVoice (int v, int pitch, int velocity, int channel, double beat, double due, const Timing&, Sink&);
        void flush (double upTo, bool strictlyBefore, const Timing&, Sink&);
        void endAll (double beat, const Timing&, Sink&);

        void apply (const Command&, const Params&, double beat, bool running, bool atStep, const Timing&, Sink&);
        void run (const Params&, const Block&, const Command*, int numCommands, Sink&);
    };
}
