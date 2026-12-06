// Script against engine: every note, channel, time, length and velocity, over many seeds, scales and settings.
//   node tools/parity/compare.js <path to pt_replay>
//
// Part A: the reference copy against your script EXACTLY as it is, wherever the approved fixes change nothing (same
//         starting state; playing; Rate, Harmonic Rhythm and scale size fixed). Every note-on and the moment each note is
//         due to end. This shows the reference copy is your script.
// Part B: the engine against the reference copy with everything moving: every control, stop and Play, playhead jumps,
//         cycle, keys that take over a voice or start a new progression (while playing and while stopped), New
//         Progression, All Notes Off, Seed changes. Every note message, in order. This shows the plugin is the script.
const { execFileSync } = require ('child_process');
const { load } = require ('./script.js');
const replay = process.argv[2];
if (! replay) { console.error ('usage: node compare.js <pt_replay>'); process.exit (2); }

const NAMES = ['Key Root', 'Scale', 'Harmonic Rhythm', 'Cadence Strength', 'Figuration Rate', 'Voice Activity',
    'Ornamentation Amount', 'Register Spread', 'Output Mode', 'MIDI Override Target'];
const RANGE = [[0, 11], [0, 27], [0, 5], [0, 100], [0, 7], [0, 100], [0, 100], [0, 100], [0, 1], [0, 4]];
const DEFAULTS = [0, 0, 2, 60, 2, 35, 35, 50, 0, 0];
const VOICES = ['Soprano', 'Alto', 'Tenor', 'Bass'];
const VOICE_FIELDS = ['Enabled', 'Freeze', 'Velocity Base', 'Velocity Variance', 'Gate %'];
const VOICE_RANGE = [[0, 1], [0, 1], [1, 127], [0, 30], [10, 100]];
const VOICE_DEFAULTS = [[1, 0, 70, 10, 90], [1, 0, 65, 10, 90], [1, 0, 62, 10, 88], [1, 0, 75, 8, 92]];
const RATE_BEATS = [2, 1, 0.5, 1 / 3, 0.25, 1 / 6, 0.125, 0.0625];
const HARM_BEATS = [1, 2, 4, 8, 16, 32];
const SCALE_SIZE = [7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 5, 5, 6, 5, 5, 5, 5, 6, 8, 8, 6, 12];
const KEY_TOLERANCE = 0.002, START_TOLERANCE = 0.001;

let g = 20261205;
const rnd = () => { g = (Math.imul (g, 1664525) + 1013904223) >>> 0; return g / 4294967296; };
const int = (a, b) => a + Math.floor (rnd() * (b - a + 1));
const within = ([a, b]) => { const r = rnd(); return r < 0.08 ? a : r < 0.16 ? b : int (a, b); };

function settings (defaults)
{
    const values = defaults ? DEFAULTS.slice() : RANGE.map (within);
    const voices = VOICE_DEFAULTS.map (d => {
        if (defaults) return d.slice();
        const v = VOICE_RANGE.map (within);
        v[0] = rnd() < 0.85 ? 1 : 0; v[1] = rnd() < 0.15 ? 1 : 0;
        return v;
    });
    return { values, voices };
}

function put (script, s, tell)
{
    NAMES.forEach ((name, i) => script.params[name] = s.values[i]);
    VOICES.forEach ((voice, v) => VOICE_FIELDS.forEach ((field, i) => {
        const name = voice + ' ' + field, before = script.params[name];
        script.params[name] = s.voices[v][i];
        if (tell && before !== s.voices[v][i]) script.changed (name);
    }));
}

// ------------------------------------------------------------------------------------------------ part A

function partA (count)
{
    let compared = 0, notes = 0, failed = 0, skipped = 0;
    for (let index = 0; compared < count && index < count * 6; ++index)
    {
        const s = settings (index % 25 === 0);
        if (s.values[4] === 0) s.values[4] = 2;                      // at 1/2 the script steps on beats 2 and 4 (fix i)
        s.voices.forEach (v => { v[0] = 1; v[1] = 0; });             // everyone plays first, so everyone has a note
        s.values[9] = int (0, 4);
        const rate = s.values[4], step = RATE_BEATS[rate], harm = HARM_BEATS[s.values[2]];
        const chordLength = Math.max (harm, step === 2 && harm === 1 ? 2 : harm);
        const seed = int (1, 9999);
        const ref = load ('reference'), orig = load ('original');
        put (ref, s, false); ref.restart (seed);
        const intended = { ref: [], orig: [] };
        let recording = false, fellBack = false;
        const startVoice = ref.ctx.startVoice;
        ref.ctx.startVoice = (v, pitch, velocity, channel, beat, off) => {
            if (recording) intended.ref.push ([beat, channel, pitch, velocity, off]);
            startVoice (v, pitch, velocity, channel, beat, off);
        };
        // the unchanged script's notes: each note-on and the beat its note-off is asked for
        const NoteOn = orig.ctx.NoteOn, NoteOff = orig.ctx.NoteOff;
        let lastOn = null;
        const sendAtBeat = NoteOn.prototype.sendAtBeat, send = NoteOn.prototype.send;
        const note = (e, beat) => { if (e instanceof NoteOn) { lastOn = [beat, e.channel, e.pitch, e.velocity, 0]; intended.orig.push (lastOn); } };
        const onProto = Object.getPrototypeOf (NoteOn.prototype);
        onProto.sendAtBeat = function (b) { if (recording) { if (this instanceof NoteOff) lastOn[4] = b; else note (this, b); } };
        onProto.send = function () { if (recording) note (this, orig.now); };
        const nearest = orig.ctx.nearestPitchInRange;
        orig.ctx.nearestPitchInRange = (r, pcs, lo, hi) => {
            let any = false;
            for (let p = lo; p <= hi; ++p) any = any || pcs.indexOf (((p % 12) + 12) % 12) !== -1;
            if (! any && recording) fellBack = true;                  // fix c changes this one
            return nearest (r, pcs, lo, hi);
        };

        // the reference copy plays from bar 1 up to a chord boundary
        const boundary = chordLength * int (1, 4);
        let pos = 0;
        const clear = x => { const r = x / step - Math.round (x / step); return Math.abs (r) * step > 0.003; };
        const stop = boundary - 0.01;
        while (pos < stop) { let end = Math.min (stop, pos + 0.005 + rnd() * 0.4); while (end < stop && ! clear (end)) end += 0.0013; ref.block (true, pos + 1, end + 1); pos = end; }
        // the unchanged script takes over from exactly that state
        orig.ctx.currentDegree = ref.ctx.currentDegree;
        orig.ctx.voiceChordAnchor = ref.ctx.voiceChordAnchor.slice();
        orig.ctx.voicePrevPitch = ref.ctx.voicePrevPitch.slice();
        orig.ctx.voiceTicksUntilMove = ref.ctx.voiceTicksUntilMove.slice();
        orig.ctx.chordTicksRemaining = 0;
        put (orig, s, false);
        orig.ctx.lastStepBeat = boundary + 1 - step;
        orig.ctx.prevBlockEndBeat = pos + 1;
        orig.rng = ref.rng;
        recording = true;
        const end = boundary + Math.max (24, chordLength * 4);
        let keys = 0;
        while (pos < end)
        {
            if (rnd() < 0.05)
            {   // controls move (not the ones the fixes make behave differently)
                const i = [0, 1, 3, 5, 6, 7, 8, 9][int (0, 7)];
                if (i === 1) { const same = SCALE_SIZE.map ((n, k) => n === SCALE_SIZE[s.values[1]] ? k : -1).filter (k => k >= 0); s.values[1] = same[int (0, same.length - 1)]; }
                else s.values[i] = within (RANGE[i]);
                const v = int (0, 3), f = [1, 2, 3, 4][int (0, 3)];
                s.voices[v][f] = f === 1 ? (rnd() < 0.5 ? 1 : 0) : within (VOICE_RANGE[f]);
            }
            put (ref, s, false); put (orig, s, false);
            let to = pos + 0.005 + rnd() * 0.4;
            while (! clear (to)) to += 0.0013;
            const target = s.values[9];
            if (target > 0 && clear (pos) && rnd() < 0.03)
            {
                const pitch = int (24, 96), velocity = int (1, 127);
                orig.now = pos + 1;
                ref.key (true, pitch, velocity, 1, true, pos + 1);
                orig.key (true, pitch, velocity, 1, true, pos + 1);
                ++keys;
            }
            orig.now = pos + 1;
            ref.block (true, pos + 1, to + 1);
            orig.block (true, pos + 1, to + 1);
            pos = to;
        }
        if (fellBack) { ++skipped; continue; }
        ++compared;
        // the reference copy records a take-over's note too (it goes through startVoice)
        const a = intended.orig, b = intended.ref;
        let bad = a.length !== b.length ? Math.min (a.length, b.length) : -1;
        for (let i = 0; i < Math.min (a.length, b.length); ++i)
            if (Math.abs (a[i][0] - b[i][0]) > 1e-6 || a[i][1] !== b[i][1] || a[i][2] !== b[i][2] || a[i][3] !== b[i][3] || Math.abs (a[i][4] - b[i][4]) > 1e-6) { bad = i; break; }
        notes += a.length;
        if (bad >= 0 && ++failed <= 5) console.log (`FAIL part A scenario ${index} (rate ${rate} rhythm ${s.values[2]}) at note ${bad}: script ${JSON.stringify (a[bad])} reference ${JSON.stringify (b[bad])} (${a.length} / ${b.length})`);
    }
    console.log (`parity A (reference copy against your script unchanged): ${compared - failed} of ${compared} scenarios identical, ${notes} notes compared (${skipped} set aside where fix c applies)`);
    if (compared < count || notes < count * 20) { console.log ('FAIL: part A compared too little'); ++failed; }
    return failed;
}

// ------------------------------------------------------------------------------------------------ part B

function scenario (index)
{
    const s = settings (index % 20 === 0);
    const [bpm, sr] = [[120, 48000], [100, 44100], [90, 48000], [150, 96000]][int (0, 3)];
    const perSample = bpm / 60 / sr;
    const perBeat = Math.round (sr * 60 / bpm);
    let seed = int (1, 9999), fromSeed = rnd() < 0.6;
    const script = load ('reference');
    put (script, s, false);
    script.seed (seed);
    const loop = rnd() < 0.4;
    const loopStart = int (0, 3) * 4, loopEnd = loopStart + int (1, 3) * (rnd() < 0.5 ? 1 : 4);
    const position = () => rnd() < 0.6 ? int (0, 32) * perBeat : int (0, 32 * perBeat);
    let pos = loop ? loopStart * perBeat : position();
    let playing = rnd() < 0.8, was = false, previousEnd = null, appliedSeed = seed;
    const held = [];
    const lines = [], expected = [];
    const used = { takeOver: 0, stopped: 0, progression: 0, tied: 0, wraps: 0, jumps: 0, starts: 0, seeds: 0 };
    const blocks = 600;
    for (let b = 0; b < blocks; ++b)
    {
        // controls move
        if (rnd() < 0.05)
        {
            if (rnd() < 0.55) { const i = int (0, 9); s.values[i] = within (RANGE[i]); }
            else { const v = int (0, 3), f = int (0, 4); s.voices[v][f] = f < 2 ? (rnd() < (f === 0 ? 0.8 : 0.3) ? 1 : 0) : within (VOICE_RANGE[f]); }
        }
        if (rnd() < 0.004) seed = int (1, 9999);
        if (rnd() < 0.003) fromSeed = ! fromSeed;
        // transport
        let jumpedHere = false;
        if (b > 0 && rnd() < (playing ? 0.008 : 0.1)) { playing = ! playing; if (playing && rnd() < 0.7) pos = loop ? loopStart * perBeat : position(); }
        else if (b > 0 && playing && ! loop && rnd() < 0.008) { const to = position(); if (Math.abs (to - pos) > 2 * perBeat) { pos = to; jumpedHere = true; } }
        let n = [1, 16, 64, 128, 256, 512, 1024, 4096][int (0, 7)];
        if (rnd() < 0.5) n = int (1, 6000);
        if (loop && playing && pos < loopEnd * perBeat && pos + n > loopEnd * perBeat) n = loopEnd * perBeat - pos;   // Logic splits the block
        const ppq = pos * perSample;
        const start = ppq + 1, end = ppq + n * perSample + 1;

        const first = script.out.length;
        script.timing (playing, start, end);
        // 1. the controls, then a new Seed, as the engine takes them
        put (script, s, true);
        if (seed !== appliedSeed) { script.restart (seed); appliedSeed = seed; ++used.seeds; }
        const starting = playing && ! was;
        if (starting && fromSeed) script.restart (seed);
        if (starting) ++used.starts;
        if (playing && ! starting && jumpedHere) ++used.jumps;
        // 2. what arrives in this block, all at its first sample: New Progression, then MIDI
        const commands = [];
        if (rnd() < 0.006) commands.push ({ type: 0, channel: 0, key: 0, velocity: 0 });
        if (rnd() < (playing ? 0.03 : 0.12))
        {
            const k = { type: 1, channel: int (0, 15), key: int (0, 127), velocity: int (1, 127) };
            commands.push (k); held.push (k);
            if (rnd() < 0.1) { const other = { type: 1, channel: k.channel, key: int (0, 127), velocity: int (1, 127) }; commands.push (other); held.push (other); }
        }
        if (held.length && rnd() < (playing ? 0.03 : 0.2))
        {
            const k = held.splice (int (0, held.length - 1), 1)[0];
            commands.push ({ type: 2, channel: k.channel, key: k.key, velocity: 0 });
        }
        if (rnd() < 0.004) commands.push ({ type: 3, channel: 0, key: 0, velocity: 0 });

        const target = s.values[9];
        const apply = (c, beat) => {
            if (c.type === 0) { script.newProgression(); ++used.progression; }
            else if (c.type === 3) script.allNotesOff (playing, beat);
            else
            {
                if (c.type === 1 && target > 0) ++used[playing ? 'takeOver' : 'stopped'];
                if (c.type === 1 && target === 0) ++used.progression;
                script.key (c.type === 1, c.key, c.velocity, c.channel + 1, playing, beat);
            }
        };
        const starts = c => c.type === 0 || (c.type === 1 && target === 0);
        if (! playing)
        {
            script.block (false, start, end);
            for (const c of commands) apply (c, start);
        }
        else
        {
            const disc = previousEnd === null || Math.abs (start - previousEnd) > 0.02;
            if (loop && disc && ! starting && previousEnd !== null) ++used.wraps;
            // the step this block would play first
            const stepLength = RATE_BEATS[s.values[4]];
            const k = disc ? Math.ceil ((ppq - START_TOLERANCE) / stepLength)
                           : Math.max (Math.ceil ((ppq - 0.02) / stepLength), Math.floor ((script.ctx.lastBoundary + 1e-7) / stepLength) + 1);
            const stepAt = k * stepLength;
            // a step left just behind this block (the Rate changed) plays first, whatever arrives in the block
            const overdue = commands.length > 0 && stepAt < ppq - KEY_TOLERANCE;
            if (overdue) script.block (true, start, start);
            let i = 0;
            while (i < commands.length && starts (commands[i])) apply (commands[i++], start);
            let from = start;
            if (i < commands.length)
            {
                const rest = commands.slice (i);
                const inLoop = ! (loop && ppq < loopEnd && stepAt >= loopEnd - 1e-7);
                const tied = ! overdue && target > 0 && rest.some (c => c.type === 1) && stepAt <= ppq + KEY_TOLERANCE && inLoop;
                if (tied)
                {   // PLUGIN TIMING: the step first, with the taken voice silent, then the keys
                    ++used.tied;
                    let last = 0;
                    rest.forEach ((c, j) => { if (c.type === 1) last = j + 1; });
                    from = Math.max (stepAt, ppq) + 1 + 1e-6;
                    script.ctx.takenNow = target - 1;
                    script.block (true, start, from);
                    script.timing (true, Math.max (stepAt + 1, start), from);
                    for (const c of rest.slice (0, last)) apply (c, Math.max (stepAt + 1, start));
                    script.ctx.takenNow = -1;
                    for (const c of rest.slice (last)) apply (c, Math.max (stepAt + 1, start));
                }
                else
                {   // first anything the transport asks for (a jump or Play ends notes), then the commands
                    if (! overdue) script.block (true, start, start);
                    for (const c of rest) apply (c, start);
                }
            }
            script.block (true, from, Math.max (from, end));
        }
        previousEnd = playing ? script.ctx.prevBlockEndBeat : null;
        for (const e of script.out.slice (first))
            expected.push ({ block: b, beat: e.beat - 1, on: e.on, channel: e.channel, pitch: e.pitch, velocity: e.on ? e.velocity : 0 });

        const line = ['B', playing ? 1 : 0, ppq.toPrecision (17), bpm, sr, n, loop ? 1 : 0, loopStart, loopEnd, commands.length];
        for (const c of commands) line.push (c.type, 0, c.channel, c.key, c.velocity);
        line.push (...s.values);
        for (const v of s.voices) line.push (...v);
        line.push (seed, fromSeed ? 1 : 0);
        lines.push (line.join (' '));
        was = playing;
        if (playing) { pos += n; if (loop && pos === loopEnd * perBeat) pos = loopStart * perBeat; }
    }
    lines.push ('E');
    return { lines, expected, used, info: `seed ${seed} bpm ${bpm} loop ${loop} fromSeed ${fromSeed} scale ${s.values[1]} rate ${s.values[4]}` };
}

function partB (count)
{
    let ok = 0, notes = 0, failed = 0;
    const used = {};
    const scales = new Set(), roots = new Set();
    for (let from = 0; from < count; from += 200)
    {
        const all = [];
        for (let i = from; i < Math.min (count, from + 200); ++i) all.push (scenario (i));
        const output = execFileSync (replay, { input: all.map (s => s.lines.join ('\n')).join ('\n') + '\n', maxBuffer: 1 << 29 }).toString().split ('\n');
        let at = 0;
        all.forEach ((s, i) => {
            const got = [];
            for (; at < output.length && output[at] !== 'E'; ++at)
            {
                if (! output[at]) continue;
                const [block, beat, on, channel, pitch, velocity] = output[at].split (' ').map (Number);
                got.push ({ block, beat, on: !! on, channel, pitch, velocity });
            }
            ++at;
            const e = s.expected;
            let bad = e.length !== got.length ? Math.min (e.length, got.length) : -1;
            for (let j = 0; j < Math.min (e.length, got.length); ++j)
            {
                const x = e[j], y = got[j];
                if (x.block !== y.block || x.on !== y.on || x.channel !== y.channel || x.pitch !== y.pitch || x.velocity !== y.velocity || Math.abs (x.beat - y.beat) > 1.5e-6) { bad = j; break; }
            }
            notes += e.filter (x => x.on).length;
            for (const k in s.used) used[k] = (used[k] || 0) + s.used[k];
            for (const l of s.lines) { const f = l.split (' '); if (f[0] === 'B') { const c = +f[9]; roots.add (f[10 + 5 * c]); scales.add (f[11 + 5 * c]); } }
            if (bad < 0) ++ok;
            else if (++failed <= 5) console.log (`FAIL part B scenario ${from + i} (${s.info}) at message ${bad}:\n   script ${JSON.stringify (e.slice (Math.max (0, bad - 2), bad + 3))}\n   engine ${JSON.stringify (got.slice (Math.max (0, bad - 2), bad + 3))}\n   (${e.length} / ${got.length} messages)`);
        });
    }
    console.log (`parity B (engine against the reference copy): ${ok} of ${count} scenarios identical, ${notes} notes compared`);
    console.log (`  covered: ${scales.size} scales, ${roots.size} keys, ${used.starts} Play presses, ${used.jumps} jumps, ${used.wraps} cycle wraps, ${used.takeOver} take-overs playing (${used.tied} on a step), ${used.stopped} stopped, ${used.progression} new progressions, ${used.seeds} Seed changes`);
    if (notes < count * 50 || scales.size !== 28 || roots.size !== 12) { console.log ('FAIL: part B compared too little'); ++failed; }
    for (const k of ['starts', 'jumps', 'wraps', 'takeOver', 'tied', 'stopped', 'progression', 'seeds'])
        if (! (used[k] > 20)) { console.log (`FAIL: part B did not exercise ${k}`); ++failed; }
    return failed;
}

const failed = partA (500) + partB (2000);
console.log (`parity: ${failed} failures`);
process.exit (failed ? 1 : 0);
