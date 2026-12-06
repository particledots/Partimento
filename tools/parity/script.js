// A simulated Logic Scripter for the quartet script, with song position (sendAtBeat, GetTimingInfo, beats counted from
// 1.0 as Logic does) and the same seeded random numbers as the plugin.
//
// 'original'  is tools/scripter/baroque_quartet_generator_v4.js, the script untouched.
// 'reference' is tools/scripter/baroque_quartet_generator_v4_reference.js, the script with only the approved fixes.
const fs = require ('fs'), vm = require ('vm'), path = require ('path');
const FILES = {
    original:  path.join (__dirname, '..', 'scripter', 'baroque_quartet_generator_v4.js'),
    reference: path.join (__dirname, '..', 'scripter', 'baroque_quartet_generator_v4_reference.js'),
};

// What On Play = From Seed and the Seed control do (they are the plugin's own controls, not part of the script): the
// reference script's state as freshly loaded, except that a frozen voice keeps its note.
const RESTART = `
function __restart() {
    var placeholder = [60, 55, 50, 40], kept = [], v;
    for (v = 0; v < 4; v++) {
        kept.push((GetParameter(VOICE_NAMES[v] + " Freeze") > 0.5 && voiceHasNote[v])
            ? (voicePrevPitch[v] !== null ? voicePrevPitch[v] : voiceChordAnchor[v]) : null);
    }
    currentDegree = 0; newChordNeeded = true; freshProgression = true; lastStepTick = 0;
    for (v = 0; v < 4; v++) {
        voiceChordAnchor[v] = kept[v] !== null ? kept[v] : placeholder[v];
        voicePrevPitch[v] = kept[v];
        voiceTicksUntilMove[v] = 0;
        voiceHasNote[v] = kept[v] !== null;
    }
}
`;

function load (which)
{
    let rng = 1, info = { playing: false, blockStartBeat: 1, blockEndBeat: 1 };
    const random = () => {
        rng = (rng + 0x6D2B79F5) >>> 0;
        let t = rng;
        t = Math.imul (t ^ (t >>> 15), t | 1);
        t ^= t + Math.imul (t ^ (t >>> 7), t | 61);
        return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    };
    const out = [];
    class Event {
        constructor (o) { this.pitch = o ? o.pitch : 60; this.velocity = o ? o.velocity : 100; this.channel = o ? o.channel : 1; }
        record (beat, queued) { out.push ({ beat, queued, on: this instanceof NoteOn, channel: this.channel, pitch: this.pitch, velocity: this.velocity }); }
        send () { this.record (info.blockStartBeat, false); }
        // an event asked for before the current block starts is delivered at its start
        sendAtBeat (b) { this.record (Math.max (b, info.blockStartBeat), true); }
    }
    class NoteOn extends Event {}
    class NoteOff extends Event {}
    class ControlChange { constructor (n, v) { this.number = n; this.value = v; this.channel = 1; } send () {} sendAtBeat () {} }
    const ctx = { NoteOn, NoteOff, ControlChange, Math: Object.create (Math), GetTimingInfo: () => info, Infinity };
    ctx.Math.random = random;
    vm.createContext (ctx);
    const text = fs.readFileSync (FILES[which], 'utf8').replace (/\r\n/g, '\n');
    vm.runInContext (text + (which === 'reference' ? RESTART : ''), ctx);
    const params = {}, index = {};
    ctx.PluginParameters.forEach ((p, i) => { params[p.name] = p.defaultValue; index[p.name] = i; });
    ctx.GetParameter = n => { if (! (n in params)) throw new Error ('unknown control ' + n); return params[n]; };
    const timing = (playing, start, end) => { info = { playing, blockStartBeat: start, blockEndBeat: end }; };
    return {
        ctx, params, index, out,
        get rng () { return rng; }, set rng (v) { rng = v >>> 0; },
        seed (s) { rng = s >>> 0; },
        restart (s) { ctx.__restart(); rng = s >>> 0; },
        changed (name) { ctx.ParameterChanged (index[name], params[name]); },
        newProgression () { ctx.ParameterChanged (0, 1); ctx.ParameterChanged (0, 0); },
        key (down, pitch, velocity, channel, playing, beat)
        {
            timing (playing, beat, beat);
            const e = down ? new NoteOn() : new NoteOff();
            e.pitch = pitch; e.velocity = velocity; e.channel = channel;
            ctx.HandleMIDI (e);
        },
        allNotesOff (playing, beat) { timing (playing, beat, beat); ctx.HandleMIDI (new ControlChange (123, 0)); },
        timing,
        block (playing, start, end) { timing (playing, start, end); ctx.ProcessMIDI(); },
    };
}
module.exports = { load };
