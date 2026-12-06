#include "pt/Engine.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace pt
{
namespace
{
    double jsRound (double x) { return std::floor (x + 0.5); }                  // the script's Math.round
    int clip (int v, int lo, int hi) { return std::max (lo, std::min (hi, v)); }
    long long floorDiv (long long a, long long b) { return a / b - ((a % b != 0 && (a < 0) != (b < 0)) ? 1 : 0); }
    long long floorMod (long long a, long long b) { return a - floorDiv (a, b) * b; }
    bool has (unsigned set, int pitch) { return (set >> (((pitch % 12) + 12) % 12) & 1u) != 0; }

    // The pitch of the set nearest to ref in lo..hi (the lowest of two equally near). If the range holds none, the
    // nearest one just below it.
    int nearestPitchInRange (int ref, unsigned set, int lo, int hi)
    {
        int best = -1, bestDistance = 1000;
        for (int p = lo; p <= hi; ++p)
            if (has (set, p) && std::abs (p - ref) < bestDistance)
            {
                bestDistance = std::abs (p - ref);
                best = p;
            }
        if (best >= 0) return best;
        for (int q = lo - 1; q >= 0; --q)
            if (has (set, q)) return q;
        return (int) jsRound ((lo + hi) / 2.0);
    }

    // One scale step up (dir 1) or down (-1) from a pitch.
    int diatonicStep (int pitch, unsigned set, int dir)
    {
        int candidates[29];
        int n = 0;
        for (int p = pitch - 14; p <= pitch + 14; ++p)
            if (has (set, p)) candidates[n++] = p;
        int index = 0, bestDistance = 1000;
        for (int i = 0; i < n; ++i)
            if (std::abs (candidates[i] - pitch) < bestDistance)
            {
                bestDistance = std::abs (candidates[i] - pitch);
                index = i;
            }
        return candidates[clip (index + dir, 0, n - 1)];
    }
}

Params clamped (const Params& in)
{
    Params p = in;
    p.root = clip (p.root, 0, 11);
    p.scale = clip (p.scale, 0, kNumScales - 1);
    p.rhythm = clip (p.rhythm, 0, kNumRhythms - 1);
    p.cadence = clip (p.cadence, 0, 100);
    p.rate = clip (p.rate, 0, kNumRates - 1);
    p.activity = clip (p.activity, 0, 100);
    p.ornament = clip (p.ornament, 0, 100);
    p.spread = clip (p.spread, 0, 100);
    p.outputMode = clip (p.outputMode, 0, 1);
    p.target = clip (p.target, 0, kVoices);
    p.cyclePasses = clip (p.cyclePasses, 0, 1);
    p.phrase = clip (p.phrase, 0, 3);
    p.loop = clip (p.loop, 0, 4);
    p.swing = clip (p.swing, 0, 75);
    for (auto& v : p.voice)
    {
        v.octave = clip (v.octave, -2, 2);
        v.velocity = clip (v.velocity, 1, 127);
        v.variance = clip (v.variance, 0, 30);
        v.gate = clip (v.gate, 10, 100);
    }
    return p;
}

// ================================================================================================ the quartet

double Engine::random()
{
    rng += 0x6D2B79F5u;
    uint32_t t = rng;
    t = (t ^ (t >> 15)) * (t | 1u);
    t ^= t + (t ^ (t >> 7)) * (t | 61u);
    return (double) (t ^ (t >> 14)) / 4294967296.0;
}

void Engine::Chords::add (int d, long long slot)
{
    if (count == kMaxLoop)
    {
        for (int i = 1; i < kMaxLoop; ++i) degree[i - 1] = degree[i];
        --count;
    }
    degree[count++] = d;
    lastSlot = slot;
}

void Engine::clearClaims()
{
    for (auto& v : voices) v.claimTick = kNoClaim;
}

void Engine::restart (const Params& p, bool keepLoop)
{
    static constexpr int placeholder[kVoices] = { 60, 55, 50, 40 };
    rng = p.seed;
    degree = 0;
    needChord = fresh = true;
    lastStepTick = 0;
    haveChord = false;
    cadenceMade = 0;
    heard = {};
    if (! (keepLoop && loop.full())) { loop.chords = {}; loop.anchor = 0; }
    clearClaims();
    for (int v = 0; v < kVoices; ++v)
    {
        Voice& voice = voices[v];
        const int kept = p.voice[v].freeze && voice.hasNote ? (voice.previous >= 0 ? voice.previous : voice.anchor) : -1;
        voice.anchor = kept >= 0 ? kept : placeholder[v];
        voice.previous = kept;
        voice.ticks = 0;
        voice.hasNote = kept >= 0;
    }
}

void Engine::newProgression (const Params& p)
{
    degree = 0;
    needChord = fresh = true;
    loop.chords = {};
    loop.anchor = 0;
    clearClaims();
    for (int v = 0; v < kVoices; ++v)
    {
        voices[v].ticks = 0;
        if (p.voice[v].freeze) continue;                 // a frozen voice keeps its note
        voices[v].previous = -1;
        voices[v].hasNote = false;
    }
}

int Engine::pickNextDegree (int from, int numDegrees, int cadence)
{
    double weight[12];
    for (int d = 0; d < numDegrees; ++d)
    {
        const int distance = std::min (std::abs (d - from), numDegrees - std::abs (d - from));
        double w = 1.0 / (1 + distance);
        if (d == 0 && from != 0) w = w * (1 + (cadence / 100.0) * 4);
        weight[d] = w;
    }
    double total = 0.0;
    for (int i = 0; i < numDegrees; ++i) total += weight[i];
    double r = random() * total;
    for (int j = 0; j < numDegrees; ++j)
    {
        if (r < weight[j]) return j;
        r -= weight[j];
    }
    return from;
}

int Engine::pickHoldTicks (int activity)
{
    const double average = 8 - (activity / 100.0) * 6;
    const int lo = std::max (1, (int) jsRound (average - 2));
    const int hi = (int) jsRound (average + 2);
    return (int) std::floor (random() * (hi - lo + 1)) + lo;
}

// ------------------------------------------------------------------------------------------------ loop and cycle

void Engine::setLoop (int size)
{
    if (size == loop.size) return;
    const bool wasOff = loop.size == 0, wasFull = loop.full();
    if (size == 0) { loop = {}; return; }
    if (wasOff) loop.chords = heard;                     // the chords heard before it began: another size picks from these
    loop.size = size;
    if (loop.full() && ! wasFull) loop.anchor = loop.chords.lastSlot + 1;       // its first chord at the next change
    if (wasOff && loop.full() && kept.valid && kept.loop.size == 0) kept.loop = loop;
}

Engine::Pass Engine::remember (double start, double end) const
{
    Pass s;
    s.valid = true;
    s.start = start; s.end = end;
    s.rng = rng; s.degree = degree; s.fresh = fresh; s.haveChord = haveChord;
    s.chordDegree = chordDegree; s.chordRoot = chordRoot; s.chordScale = chordScale; s.cadenceMade = cadenceMade;
    s.lastStepTick = lastStepTick; s.chordSlot = chordSlot;
    s.heard = heard; s.loop = loop;
    for (int v = 0; v < kVoices; ++v) s.voice[v] = { voices[v].anchor, voices[v].previous, voices[v].ticks, voices[v].hasNote };
    return s;
}

void Engine::recall (const Pass& s, const Params& p)
{
    rng = s.rng; degree = s.degree; fresh = s.fresh; haveChord = s.haveChord;
    chordDegree = s.chordDegree; chordRoot = s.chordRoot; chordScale = s.chordScale; cadenceMade = s.cadenceMade;
    lastStepTick = s.lastStepTick; chordSlot = s.chordSlot;
    heard = s.heard;
    needChord = true;
    for (int v = 0; v < kVoices; ++v)
    {
        voices[v].ticks = s.voice[v].ticks;
        if (p.voice[v].freeze && voices[v].hasNote) continue;        // a frozen voice keeps its note
        voices[v].anchor = s.voice[v].anchor;
        voices[v].previous = s.voice[v].previous;
        voices[v].hasNote = s.voice[v].hasNote;
    }
    if (loop.size > 0)                                   // Loop Chords stays as set; the loop is as the pass began
    {
        const bool had = s.loop.size > 0;
        loop.chords = had ? s.loop.chords : s.heard;
        loop.anchor = had ? s.loop.anchor : 0;
        if (loop.full() && ! (had && s.loop.full())) loop.anchor = loop.chords.lastSlot + 1;
    }
    clearClaims();
}

void Engine::arrive (const Params& p, double start, double end)
{
    const bool repeat = p.cyclePasses == 1;
    const bool same = kept.valid && std::fabs (kept.start - start) < 1e-6 && std::fabs (kept.end - end) < 1e-6;
    if (repeat && same && ! reseededInCycle)
        recall (kept, p);
    else
    {
        if (repeat && reseededInCycle) restart (p, false);
        kept = remember (start, end);
        if (repeat) needChord = true;                    // every pass starts with a new chord
    }
    reseededInCycle = false;
}

// ------------------------------------------------------------------------------------------------ chords and steps

double Engine::position (long long step, double stepLength) const
{
    const double grid = (double) step * stepLength;
    return swing > 0.0 && (step & 1) != 0 ? grid + swing * stepLength : grid;
}

double Engine::span (long long step, int steps, double stepLength) const
{
    return swing > 0.0 ? position (step + steps, stepLength) - position (step, stepLength) : steps * stepLength;
}

void Engine::advanceChord (const Params& p, long long tick)
{
    const int size = kScales[p.scale].size;
    degree %= size;
    // which chord of the song this is (at 1/2, "1 beat" can only change every 2 beats)
    const long long slot = floorDiv (tick, std::max ((long long) kRhythmBeats[p.rhythm] * 48, (long long) kRateTicks[p.rate]));
    const bool looped = loop.full();
    const bool opening = fresh && ! looped;              // the first chord of a progression: the tonic
    int next = fresh ? 0 : pickNextDegree (degree, size, p.cadence);     // (drawn even where the loop or cadence decides)
    if (looped) next = loop.chords.degree[loop.chords.count - loop.size + (int) floorMod (slot - loop.anchor, loop.size)] % size;
    cadenceMade = 0;
    const int phrase = kPhraseChords[p.phrase];
    if (phrase > 0 && ! opening)
    {
        const long long place = floorMod (slot, phrase);
        if (place == phrase - 2)      { next = dominantDegree (p.scale); cadenceMade = 1; }
        else if (place == phrase - 1) { next = 0; cadenceMade = 2; }
    }
    degree = next;
    chordSlot = slot;
    heard.add (degree, slot);
    if (loop.size > 0 && ! looped)                       // still collecting
    {
        loop.chords.add (degree, slot);
        if (loop.full()) loop.anchor = slot + 1;
    }
    const Triad chord = triadOn (p.scale, degree, p.root);
    const unsigned tones = (1u << chord.root) | (1u << chord.third) | (1u << chord.fifth);

    const double halfWidth = 4 + (p.spread / 100.0) * 8;
    int lo[kVoices], hi[kVoices], previous[kVoices], anchor[kVoices];
    for (int i = 0; i < kVoices; ++i)
    {
        lo[i] = std::max (0, (int) jsRound (kVoiceCentre[i] - halfWidth));
        hi[i] = std::min (127, (int) jsRound (kVoiceCentre[i] + halfWidth));
        previous[i] = voices[i].previous >= 0 ? voices[i].previous : kVoiceCentre[i];
    }
    anchor[0] = nearestPitchInRange (previous[0], tones, lo[0], hi[0]);
    for (int i = 1; i < kVoices; ++i)                    // each voice stays under the one above; the bass takes the root
    {
        const int top = std::min (hi[i], anchor[i - 1] - 1);
        anchor[i] = nearestPitchInRange (previous[i], i == kVoices - 1 ? 1u << chord.root : tones, lo[i], std::max (lo[i], top));
    }

    for (int v = 0; v < kVoices; ++v)
    {
        if (! p.voice[v].freeze || ! voices[v].hasNote) voices[v].anchor = anchor[v];
        voices[v].hasNote = true;
        voices[v].ticks = 0;                             // every voice moves at the new chord
    }
    haveChord = true;
    chordDegree = degree;
    chordRoot = p.root;
    chordScale = p.scale;
}

void Engine::step (const Params& p, double beat, long long tick, int takenVoice, const Timing& t, Sink& sink)
{
    const double figure = kRateBeats[p.rate];
    const long long chordTicks = (long long) kRhythmBeats[p.rhythm] * 48;
    bool plain = false;                                  // the first strike of a cadence chord: no ornaments
    if (needChord || floorDiv (tick, chordTicks) != floorDiv (lastStepTick, chordTicks))
    {
        advanceChord (p, tick);
        needChord = false;
        plain = cadenceMade != 0;
    }
    lastStepTick = tick;

    unsigned key = 0;
    for (int i = 0; i < kScales[p.scale].size; ++i) key |= 1u << ((p.root + kScales[p.scale].step[i]) % 12);

    for (int v = 0; v < kVoices; ++v)
    {
        const VoiceParams& control = p.voice[v];
        Voice& voice = voices[v];
        if (! control.enabled) continue;
        if (voice.claimTick == tick)                     // a key played just ahead of this (swung) step
        {
            voice.claimTick = kNoClaim;
            if (voice.ticks == 0)                        // (a new chord: the played note still wins)
            {
                voice.anchor = voice.previous = voice.claimPitch;
                voice.ticks = voice.claimHold - 1;
                continue;
            }
        }
        if (voice.ticks > 0) { --voice.ticks; continue; }

        const int previous = voice.previous >= 0 ? voice.previous : voice.anchor;
        int pitch;
        if (control.freeze)
            pitch = previous;
        else if (! fresh && random() * 100 < p.ornament)
        {
            const int dir = random() < 0.5 ? -1 : 1;
            pitch = diatonicStep (previous, key, dir);
            if (plain) pitch = voice.anchor;
        }
        else
            pitch = voice.anchor;
        pitch = clip (pitch, 0, 127);
        voice.previous = pitch;
        voice.hasNote = true;

        const int hold = pickHoldTicks (p.activity);
        voice.ticks = hold - 1;
        const double spread = random() * 2 - 1;
        const int velocity = (int) jsRound (std::max (1.0, std::min (127.0, control.velocity + spread * control.variance)));

        if (v == takenVoice) { endVoice (v, beat, t, sink); continue; }
        const double holdBeats = span (stepNow, hold, figure);
        startVoice (v, shifted (pitch, control.octave), velocity, p.outputMode == 0 ? 1 : v + 1, beat,
                    beat + holdBeats * (control.gate / 100.0), t, sink);
    }
    fresh = false;
}

// ================================================================================================ take-over

int Engine::takeNote (int v, int pitch)
{
    const int p = clip (pitch, 0, 127);
    voices[v].previous = voices[v].anchor = p;
    voices[v].hasNote = true;
    return p;
}

void Engine::takeOver (int v, const Params& p, const Command& c, double beat, bool atStep, const Timing& t, Sink& sink)
{
    endVoice (v, beat, t, sink);                          // cut off what the voice is sounding
    const int played = clip (c.key, 0, 127);              // heard as played; the voice carries on in its Octave
    const int pitch = takeNote (v, shifted (played, -p.voice[v].octave));
    const int hold = pickHoldTicks (p.activity);
    voices[v].ticks = hold - (atStep ? 1 : 0);
    voices[v].claimTick = kNoClaim;

    const double stepLength = kRateBeats[p.rate];
    double from = beat, holdBeats = atStep ? span (stepNow, hold, stepLength) : hold * stepLength;
    if (! atStep && swing > 0.0)
    {
        const long long k = (long long) std::floor ((beat + kKeyTolerance) / stepLength);
        if ((k & 1) != 0 && beat < position (k, stepLength) - kKeyTolerance && (double) k * stepLength > lastBoundary + 1e-7)
        {
            voices[v].claimTick = k * kRateTicks[p.rate];
            voices[v].claimPitch = pitch;
            voices[v].claimHold = hold;
            from = position (k, stepLength);
            holdBeats = span (k, hold, stepLength);
        }
    }
    if (! p.voice[v].enabled) return;                     // silent, but it remembers the note
    startVoice (v, played, clip (c.velocity, 1, 127), p.outputMode == 0 ? 1 : v + 1, beat,
                from + holdBeats * (p.voice[v].gate / 100.0), t, sink);
}

void Engine::takeWhileStopped (int v, const Params& p, const Command& c, double beat, const Timing& t, Sink& sink)
{
    endVoice (v, beat, t, sink);
    const int played = clip (c.key, 0, 127);
    takeNote (v, shifted (played, -p.voice[v].octave));
    if (! p.voice[v].enabled) return;
    startVoice (v, played, clip (c.velocity, 1, 127), p.outputMode == 0 ? 1 : v + 1, beat, std::numeric_limits<double>::infinity(), t, sink);
    voices[v].keyed = true;
    voices[v].keyChannel = c.channel;
    voices[v].key = c.key;
}

// ================================================================================================ note keeper

int Engine::offsetOf (const Timing& t, double beat)
{
    if (t.quartersPerSample <= 0.0) return t.last;       // stopped: the caller has put the offset in `last`
    const long o = std::lround ((beat - t.ppq0) / t.quartersPerSample);
    return (int) std::max (0L, std::min ((long) t.last, o));
}

bool Engine::isSounding (int channel, int pitch) const
{
    for (const auto& v : voices)
        if (v.on && v.channel == channel && v.pitch == pitch) return true;
    return false;
}

int Engine::soundingCount() const
{
    int n = 0;
    for (int v = 0; v < kVoices; ++v)
    {
        if (! voices[v].on) continue;
        bool counted = false;
        for (int u = 0; u < v; ++u) counted = counted || (voices[u].on && voices[u].channel == voices[v].channel && voices[u].pitch == voices[v].pitch);
        n += counted ? 0 : 1;
    }
    return n;
}

void Engine::endVoice (int v, double beat, const Timing& t, Sink& sink)
{
    Voice& voice = voices[v];
    if (! voice.on) return;
    voice.on = voice.keyed = false;
    if (! isSounding (voice.channel, voice.pitch))
        sink.note (offsetOf (t, beat), std::max (beat, t.ppq0), false, voice.channel, voice.pitch, 0);
}

void Engine::startVoice (int v, int pitch, int velocity, int channel, double beat, double due, const Timing& t, Sink& sink)
{
    endVoice (v, beat, t, sink);
    const int offset = offsetOf (t, beat);
    const double when = std::max (beat, t.ppq0);         // a step a hair before the block sounds at its start
    if (isSounding (channel, pitch)) sink.note (offset, when, false, channel, pitch, 0);    // strike it again
    sink.note (offset, when, true, channel, pitch, velocity);
    Voice& voice = voices[v];
    voice.on = true;
    voice.keyed = false;
    voice.channel = channel;
    voice.pitch = pitch;
    voice.due = due;
}

void Engine::flush (double upTo, bool strictlyBefore, const Timing& t, Sink& sink)
{
    for (;;)                                             // earliest first
    {
        int best = -1;
        for (int v = 0; v < kVoices; ++v)
        {
            const Voice& n = voices[v];
            if (n.on && (strictlyBefore ? n.due < upTo - 1e-9 : n.due <= upTo + 1e-9) && (best < 0 || n.due < voices[best].due - 1e-9))
                best = v;
        }
        if (best < 0) return;
        endVoice (best, std::max (std::min (voices[best].due, upTo), t.ppq0), t, sink);
    }
}

void Engine::endAll (double beat, const Timing& t, Sink& sink)
{
    for (int v = 0; v < kVoices; ++v) endVoice (v, beat, t, sink);
}

// ================================================================================================ transport

void Engine::apply (const Command& c, const Params& p, double beat, bool running, bool atStep, const Timing& t, Sink& sink)
{
    switch (c.type)
    {
        case Command::Type::NewProgression:
            newProgression (p);
            break;
        case Command::Type::KeyDown:
            if (p.target == 0)  newProgression (p);
            else if (running)   takeOver (p.target - 1, p, c, beat, atStep, t, sink);
            else                takeWhileStopped (p.target - 1, p, c, beat, t, sink);
            break;
        case Command::Type::KeyUp:
            for (int v = 0; v < kVoices; ++v)
                if (voices[v].on && voices[v].keyed && voices[v].keyChannel == c.channel && voices[v].key == c.key)
                    endVoice (v, beat, t, sink);
            break;
        case Command::Type::AllOff:
            endAll (beat, t, sink);
            break;
    }
}

void Engine::reset()
{
    allOffPending = true;
    resetSeen = true;
}

void Engine::bypass (const Block& block, Sink& sink)
{
    const Timing t { block.ppq, 0.0, 0 };
    endAll (block.ppq, t, sink);
    allOffPending = false;
    numCarried = 0;
    clearClaims();
    waiting = false;
    if (! block.playing) { wasRunning = false; kept.valid = false; reseededInCycle = false; }
    expectedPpq = -1.0e12;                               // coming back: find the grid again (the music is not restarted)
    loopOvershoot = -1.0;
}

void Engine::process (const Params& in, const Block& block, const Command* commands, int numCommands, Sink& sink)
{
    run (clamped (in), block, commands, std::min (numCommands, kMaxCommands), sink);
}

void Engine::run (const Params& p, const Block& block, const Command* commands, int numCommands, Sink& sink)
{
    const bool running = block.playing && block.havePosition && block.sampleRate > 0.0;
    const double bpm = block.bpm > 0.0 ? block.bpm : 120.0;
    const int last = std::max (0, block.numSamples - 1);
    const Timing t { block.ppq, running ? bpm / 60.0 / block.sampleRate : 0.0, running ? last : 0 };   // stopped: offset 0
    const double ppq0 = block.ppq;

    if (allOffPending)
    {
        endAll (ppq0, t, sink);
        allOffPending = false;
        numCarried = 0;
    }
    if (! seeded)
    {
        rng = p.seed;
        seeded = true;
        appliedSeed = p.seed;
    }
    else if (p.seed != appliedSeed)
    {
        restart (p, false);
        appliedSeed = p.seed;
        kept.valid = false;
        reseededInCycle = wasRunning;
    }
    if (restorePending)
    {
        restorePending = false;
        static constexpr int placeholder[kVoices] = { 60, 55, 50, 40 };
        for (int v = 0; v < kVoices; ++v)
            if (restored[v] >= 0)
                takeNote (v, restored[v]);
            else if (p.voice[v].freeze)
            {
                voices[v].anchor = placeholder[v];
                voices[v].previous = -1;
                voices[v].hasNote = false;
            }
    }
    if (loopRestorePending)
    {
        loopRestorePending = false;
        loop = {};
        heard = {};
        kept.valid = false;
        loop.size = kLoopChords[p.loop];
        if (loop.size > 0)
        {
            for (int i = 0; i < restoredLoop.count; ++i) loop.chords.add (restoredLoop.degree[i], restoredLoop.anchor - 1);
            loop.anchor = restoredLoop.anchor;
        }
    }
    setLoop (kLoopChords[p.loop]);
    const bool loopValid = block.looping && block.loopEnd > block.loopStart + kJumpTolerance;
    cycleOn = loopValid;
    repeating = p.cyclePasses == 1;
    phraseSize = kPhraseChords[p.phrase];
    swing = isTripletRate (p.rate) ? 0.0 : p.swing / 100.0;
    for (int v = 0; v < kVoices; ++v) octaveNow[v] = p.voice[v].octave;
    for (int v = 0; v < kVoices; ++v)
        if (! p.voice[v].enabled) endVoice (v, ppq0, t, sink);

    // a command's own moment while stopped: its sample, no song movement
    auto still = [&] (const Command& c) { return Timing { ppq0, 0.0, clip (c.offset, 0, last) }; };

    if (! running)
    {
        if (wasRunning) endAll (ppq0, t, sink);
        wasRunning = false;
        loopOvershoot = -1.0;
        numCarried = 0;
        kept.valid = false;
        cycleArmed = reseededInCycle = waiting = false;
        clearClaims();
        for (int i = 0; i < numCommands; ++i) apply (commands[i], p, ppq0, false, false, still (commands[i]), sink);
        return;
    }
    if (block.numSamples <= 0)
    {
        for (int i = 0; i < numCommands; ++i) apply (commands[i], p, ppq0, wasRunning, false, t, sink);
        return;
    }

    const double ppq1 = ppq0 + block.numSamples * t.quartersPerSample;
    const bool jumped = wasRunning && std::fabs (ppq0 - expectedPpq) > kJumpTolerance;
    const bool wrapped = jumped && loopValid && loopOvershoot >= 0.0
                         && ppq0 >= block.loopStart - kJumpTolerance && ppq0 <= block.loopStart + loopOvershoot + kJumpTolerance;
    // Play was pressed: after a stop we saw, or (if Logic did not run the plugin while stopped) after a reset and a move.
    const bool starting = ! wasRunning || (resetSeen && jumped && ! wrapped);
    resetSeen = false;

    if (starting || jumped) { endAll (ppq0, t, sink); clearClaims(); waiting = false; }
    if (starting && p.fromSeed) restart (p, true);
    if (starting) { kept.valid = false; reseededInCycle = false; }
    if ((starting || jumped) && ! wrapped) numCarried = 0;
    if (! loopValid) { kept.valid = false; cycleArmed = reseededInCycle = false; }
    else if (starting || jumped) cycleArmed = wrapped || ppq0 <= block.loopStart + kJumpTolerance;
    else if (ppq0 < block.loopStart - kJumpTolerance) cycleArmed = true;

    const double stepLength = kRateBeats[p.rate];
    long long k;
    if (starting || jumped)
    {
        const double from = wrapped ? block.loopStart : ppq0;
        k = (long long) std::ceil ((from - kStartTolerance) / stepLength);
        if (swing > 0.0 && ((k - 1) & 1) != 0 && position (k - 1, stepLength) >= from - kStartTolerance) --k;
        lastBoundary = (double) (k - 1) * stepLength;
        needChord = true;
    }
    else
    {
        k = std::max ((long long) std::ceil ((ppq0 - kJumpTolerance) / stepLength),
                      (long long) std::floor ((lastBoundary + 1e-7) / stepLength) + 1);
        if (waiting)                                     // (and if Swing was turned down, it plays at once)
        {
            const long long w = std::llround (waitingBeat / stepLength);
            if (std::fabs ((double) w * stepLength - waitingBeat) < 1e-7 && waitingBeat > lastBoundary + 1e-7 && w < k) k = w;
        }
    }
    waiting = false;
    wasRunning = true;

    // A block that runs over the cycle end: nothing at or after the end is played from here.
    const bool cut = loopValid && ppq0 < block.loopEnd - 1e-7 && ppq1 > block.loopEnd + 1e-7;
    const double limit = cut ? block.loopEnd : ppq1;

    // Keys left over from a cycle end come first, at the start of this block; then this block's commands.
    const int carriedNow = numCarried;
    const int total = carriedNow + numCommands;
    Command first[64];
    for (int i = 0; i < carriedNow; ++i) { first[i] = carried[i]; first[i].offset = 0; }
    numCarried = 0;
    auto command = [&] (int i) -> const Command& { return i < carriedNow ? first[i] : commands[i - carriedNow]; };
    auto at = [&] (int i) { return ppq0 + clip (command (i).offset, 0, last) * t.quartersPerSample; };
    auto takes = [&] (int i) { return p.target > 0 && command (i).type == Command::Type::KeyDown; };
    auto starts = [&] (int i)
    { return command (i).type == Command::Type::NewProgression || (p.target == 0 && command (i).type == Command::Type::KeyDown); };

    // the moment the playhead reaches the cycle start: before anything that happens at or after it
    auto reach = [&] (double moment, double tolerance)
    {
        if (cycleArmed && moment >= block.loopStart - tolerance)
        {
            cycleArmed = false;
            arrive (p, block.loopStart, block.loopEnd);
        }
    };

    int next = 0;
    for (;; ++k)
    {
        const double beat = position (k, stepLength);
        if (! (beat < limit - 1e-7))
        {   // a take-over key right at the end of the block pulls in the step it lands on
            bool pull = false;
            for (int j = next; j < total && at (j) < limit; ++j) pull = pull || (takes (j) && beat <= at (j) + kKeyTolerance);
            if (loopValid && ppq0 < block.loopEnd && beat >= block.loopEnd - 1e-7) pull = false;
            if (! pull)
            {
                if (! cut && (double) k * stepLength < limit - 1e-7) { waiting = true; waitingBeat = (double) k * stepLength; }
                break;
            }
        }
        // what comes before this step, each after the notes that end before it (so everything stays in time order)
        while (next < total && at (next) < limit
               && (takes (next) ? at (next) < beat - kKeyTolerance : at (next) <= beat + (starts (next) ? kKeyTolerance : 0.0) + 1e-9))
        {
            const double when = std::min (at (next), beat);
            reach (at (next), kKeyTolerance);
            flush (when, true, t, sink);
            apply (command (next), p, when, true, false, t, sink);
            ++next;
        }
        flush (beat, false, t, sink);                                  // notes that end before this step
        int tiedEnd = next;
        for (int j = next; j < total && at (j) < limit && at (j) <= beat + kKeyTolerance; ++j)
            if (takes (j)) tiedEnd = j + 1;
        const bool taken = tiedEnd > next;
        reach (beat, kStartTolerance);
        stepNow = k;
        step (p, beat, k * kRateTicks[p.rate], taken ? p.target - 1 : -1, t, sink);
        for (; next < tiedEnd; ++next)                                 // the take-over wins over the step
            apply (command (next), p, std::max (at (next), beat), true, true, t, sink);
        lastBoundary = (double) k * stepLength;
    }
    while (next < total && at (next) < limit)
    {
        reach (at (next), kKeyTolerance);
        flush (at (next), true, t, sink);
        apply (command (next), p, at (next), true, false, t, sink);
        ++next;
    }
    if (cycleArmed && limit > block.loopStart + kKeyTolerance) reach (limit, 0.0);
    flush (limit, true, t, sink);                                      // notes that end inside this block
    if (cut)
    {
        endAll (block.loopEnd, t, sink);
        for (; next < total && numCarried < 64; ++next) carried[numCarried++] = command (next);   // for the next pass
    }

    loopOvershoot = loopValid && ppq0 < block.loopEnd && ppq1 >= block.loopEnd - kJumpTolerance ? std::max (0.0, ppq1 - block.loopEnd) : -1.0;
    expectedPpq = ppq1;
}

// ================================================================================================ for the plugin

void Engine::heldNotes (int (&out)[kVoices]) const
{
    for (int v = 0; v < kVoices; ++v)
        out[v] = restorePending ? restored[v] : voices[v].hasNote ? (voices[v].previous >= 0 ? voices[v].previous : voices[v].anchor) : -1;
}

LoopMemory Engine::loopMemory() const
{
    if (loopRestorePending) return restoredLoop;
    LoopMemory m;
    if (! loop.full()) return m;
    m.count = loop.chords.count;
    m.anchor = loop.anchor;
    for (int i = 0; i < m.count; ++i) m.degree[i] = loop.chords.degree[i];
    return m;
}

void Engine::restoreLoop (const LoopMemory& m)
{
    restoredLoop = m;
    restoredLoop.count = clip (m.count, 0, kMaxLoop);
    for (int i = 0; i < kMaxLoop; ++i) restoredLoop.degree[i] = clip (m.degree[i], 0, 11);
    loopRestorePending = true;
}

void Engine::restoreHeld (const int (&held)[kVoices])
{
    for (int v = 0; v < kVoices; ++v) restored[v] = held[v] < 0 ? -1 : std::min (held[v], 127);
    restorePending = true;
}

Status Engine::status() const
{
    Status s;
    s.running = wasRunning;
    s.haveChord = haveChord;
    s.degree = chordDegree;
    s.root = chordRoot;
    s.scale = chordScale;
    for (int v = 0; v < kVoices; ++v)
    {
        const Voice& voice = voices[v];
        s.pitch[v] = voice.on ? voice.pitch : -1;
        s.keeps[v] = voice.hasNote ? shifted (voice.previous >= 0 ? voice.previous : voice.anchor, octaveNow[v]) : -1;
    }
    s.cycleOn = cycleOn;
    s.passKept = repeating && cycleOn && wasRunning && kept.valid && ! reseededInCycle;
    s.phraseSize = phraseSize;
    if (phraseSize > 0 && haveChord) s.phrasePlace = (int) floorMod (chordSlot, phraseSize) + 1;
    if (phraseSize > 0 && haveChord && cadenceMade != 0 && s.phrasePlace == phraseSize - (cadenceMade == 1 ? 1 : 0)) s.cadence = cadenceMade;
    s.loopSize = loop.size;
    s.loopHave = std::min (loop.size, loop.chords.count);
    if (loop.full()) s.loopPlace = (int) floorMod (chordSlot - loop.anchor, loop.size) + 1;
    return s;
}
}
