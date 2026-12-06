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
//
// The extras of 0.2.0 (at their defaults they change nothing: checked against a frozen copy of the 0.1.0 engine):
//  - Cycle Passes = Repeat: the music as it stood when the playhead was last at the cycle start is remembered (in both
//    settings, so switching Repeat on keeps the pass being heard) and brought back each time it gets there again. Stop
//    or other cycle edges forget it. A frozen voice keeps its note. After a Seed change the next pass starts the Seed.
//  - Phrase Cadence: of every 4, 8 or 16 chords, counted along the song from bar 1, the last but one is the dominant
//    and the last the tonic, both struck without ornaments. A new progression still starts on the tonic.
//  - Loop Chords: the last 2 to 16 chords go round from the next chord change, each tied to its place in the song; if
//    fewer have been heard, new ones until there are enough. The loop survives Stop and Play and is saved with the
//    project; Off, a new progression or another Seed drop it. Cadence chords take their places over it.
//  - Swing: every second step, counted from bar 1, is late by that share of a step (not at the triplet rates); notes are
//    measured between the swung steps. A key between a step's straight and late time wins over that step.
//  - Octave moves what a voice sends, from its next note; the harmony is chosen as without it. A played key sounds as
//    played.

#pragma once

#include "pt/Music.h"

#include <cstdint>
#include <limits>

namespace pt
{
    inline constexpr double kJumpTolerance = 0.02;       // quarter notes: a bigger surprise in the song position is a jump
    inline constexpr double kStartTolerance = 0.001;     // quarter notes: a step this far before the start is still played
    inline constexpr double kKeyTolerance = 0.002;       // quarter notes: a key this close to a step counts as "at" it
    inline constexpr int kMaxCommands = 1024;

    struct VoiceParams
    {
        bool enabled = true, freeze = false;
        int velocity = 70, variance = 10, gate = 90;
        int octave = 0;                                  // -2 to +2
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
        int cyclePasses = 0;                             // 0: Evolve, 1: Repeat
        int phrase = 0;                                  // Phrase Cadence: index into kPhraseChords
        int loop = 0;                                    // Loop Chords: index into kLoopChords
        int swing = 0;                                   // 0 to 75 %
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
        bool cycleOn = false;                            // Logic's Cycle is on
        bool passKept = false;                           // Repeat: the pass being played is the one that comes again
        int phraseSize = 0, phrasePlace = 0;             // Phrase Cadence: chords in a phrase (0: off), this one (1..)
        int cadence = 0;                                 // this chord was made 1: the dominant, 2: the tonic
        int loopSize = 0, loopHave = 0, loopPlace = 0;   // Loop Chords: size (0: off), chords collected, place (1..)
    };

    struct LoopMemory                        // the loop, to be saved with the project (count 0: none)
    {
        int count = 0;
        long long anchor = 0;                // a chord slot (counted from bar 1) at which the loop is at its first chord
        int degree[kMaxLoop] = {};           // scale steps, oldest first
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

        // The Loop Chords loop, once it is complete.
        LoopMemory loopMemory() const;
        void restoreLoop (const LoopMemory&);            // from a loaded project (count 0: it has none)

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
            // a key played just ahead of a step Swing has delayed: that step leaves the voice alone
            long long claimTick = kNoClaim;
            int claimPitch = 60, claimHold = 1;
        };
        static constexpr long long kNoClaim = std::numeric_limits<long long>::min();

        // ---- the chords heard, the loop, and what a Repeat pass starts from ----
        struct Chords                        // up to the last 16, oldest first
        {
            int count = 0;
            int degree[kMaxLoop] = {};
            long long lastSlot = 0;
            void add (int d, long long slot);
        };
        struct Loop
        {
            int size = 0;                    // 0: off
            Chords chords;                   // what it takes its chords from
            long long anchor = 0;
            bool full() const { return size > 0 && chords.count >= size; }
        };
        struct Pass
        {
            bool valid = false;
            double start = 0.0, end = 0.0;   // the cycle it belongs to
            uint32_t rng = 1;
            int degree = 0, chordDegree = 0, chordRoot = 0, chordScale = 0, cadenceMade = 0;
            bool fresh = true, haveChord = false;
            long long lastStepTick = 0, chordSlot = 0;
            Chords heard;
            Loop loop;
            struct { int anchor, previous, ticks; bool hasNote; } voice[kVoices] {};
        };
        Voice voices[kVoices] = { { 60 }, { 55 }, { 50 }, { 40 } };
        uint32_t rng = 1;
        int degree = 0;
        bool needChord = true, fresh = true;
        long long lastStepTick = 0;
        bool haveChord = false;
        int chordDegree = 0, chordRoot = 0, chordScale = 0, cadenceMade = 0;
        long long chordSlot = 0;
        Chords heard;
        Loop loop;
        bool loopRestorePending = false;
        LoopMemory restoredLoop;
        Pass kept;
        bool cycleArmed = false;             // the playhead has yet to reach the cycle start
        bool reseededInCycle = false;        // the Seed changed while playing: a Repeat pass starts it from the top
        // ---- what the last block was set to ----
        bool cycleOn = false, repeating = false;
        int phraseSize = 0;
        int octaveNow[kVoices] = {};
        double swing = 0.0;                  // share of a step
        bool waiting = false;                // a step Swing has delayed past the last block
        double waitingBeat = 0.0;
        long long stepNow = 0;               // the step being played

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
        void restart (const Params&, bool keepLoop);     // back to the Seed; frozen voices keep their notes
        void setLoop (int size);
        void arrive (const Params&, double start, double end);       // the playhead reaches the cycle start
        Pass remember (double start, double end) const;
        void recall (const Pass&, const Params&);
        void clearClaims();
        double position (long long step, double stepLength) const;           // where a step sounds
        double span (long long step, int steps, double stepLength) const;    // from a step to a later one
        void newProgression (const Params&);
        void advanceChord (const Params&, long long tick);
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
