/*
  BAROQUE QUARTET GENERATOR v4 — REFERENCE COPY for the Partimento plugin
  -------------------------------------------------------------------
  This is baroque_quartet_generator_v4.js (next to this file, untouched) with the fixes approved on
  2026-12-05, marked "FIX a" to "FIX m", and nothing else. tools/parity/ runs it in a simulated Scripter
  and compares every note it sends with the plugin's engine.

    a  the step that falls exactly on Play and on each cycle wrap is played
    b  each voice ends its old note when it starts a new one; no stale note-offs; two voices sharing a
       pitch on one channel: the second strikes it again, the note-off goes out when the last one ends
    c  a voice whose range holds no suitable note takes the nearest one just below the range
    d  a take-over note played while stopped sounds only while the key is held
    e  controllers, pitch bend, pressure and program changes pass through; All Notes Off and All Sound
       Off also end every note the script has sent
    f  the first chord of a new progression is the tonic, with no ornaments on that first step
    g  steps and chord changes are locked to the song position
    h  a switched-off voice stays silent on take-over (it still remembers the note)
    i  Figuration Rate 1/2 steps on beats 1 and 3 of the bar (part of g: counted from bar 1 beat 1)
    j  changing to a scale with fewer notes cannot leave the harmony stuck
    k  a voice frozen before it has played takes the first chord's note and holds it
    l  New Progression does not change a frozen voice's note
    m  switching a voice off ends its note at once

  "PLUGIN TIMING" marks the one hook the comparison needs: a key that takes over a voice at the very
  moment of a step wins over that step.
*/

var NeedsTimingInfo = true;

var VOICE_NAMES = ["Soprano", "Alto", "Tenor", "Bass"];
var VOICE_CENTER = [72, 65, 57, 48];

var RATE_LABELS = ["1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/64"];
var RATE_BEATS = {0: 2, 1: 1, 2: 0.5, 3: (1 / 3), 4: 0.25, 5: (1 / 6), 6: 0.125, 7: 0.0625};
var RATE_TICKS = {0: 96, 1: 48, 2: 24, 3: 16, 4: 12, 5: 8, 6: 6, 7: 3};     // FIX g: the same, in 48ths of a beat

var HARM_RHYTHM_LABELS = ["1 beat", "2 beats", "4 beats", "8 beats", "16 beats", "32 beats"];
var HARM_RHYTHM_BEATS = {0: 1, 1: 2, 2: 4, 3: 8, 4: 16, 5: 32};

var SCALES = [
    [0,2,4,5,7,9,11], [0,2,3,5,7,9,10], [0,1,3,5,7,8,10], [0,2,4,6,7,9,11],
    [0,2,4,5,7,9,10], [0,2,3,5,7,8,10], [0,1,3,5,6,8,10],
    [0,2,3,5,7,8,11], [0,2,3,5,7,9,11], [0,2,4,5,7,8,11], [0,2,3,6,7,8,11],
    [0,1,4,5,7,8,10], [0,1,4,5,7,8,11], [0,1,3,5,7,8,11], [0,1,3,5,7,9,11], [0,1,4,6,8,10,11],
    [0,2,4,7,9], [0,3,5,7,10], [0,3,5,6,7,10], [0,2,3,7,8], [0,1,5,7,10], [0,2,3,7,9], [0,1,5,6,10],
    [0,2,4,6,8,10], [0,2,3,5,6,8,9,11], [0,1,3,4,6,7,9,10], [0,2,4,6,9,10],
    [0,1,2,3,4,5,6,7,8,9,10,11]
];
var SCALE_LABELS = ["Major (Ionian)","Dorian","Phrygian","Lydian","Mixolydian","Aeolian (Natural Minor)","Locrian",
    "Harmonic Minor","Melodic Minor","Harmonic Major","Hungarian Minor","Phrygian Dominant","Double Harmonic (Byzantine)","Neapolitan Minor","Neapolitan Major","Enigmatic",
    "Major Pentatonic","Minor Pentatonic","Blues","Hirajoshi","In Sen","Kumoi","Iwato",
    "Whole Tone","Octatonic (Whole-Half)","Octatonic (Half-Whole)","Prometheus","Chromatic"];

// ---- State ----
var currentDegree = 0;
var newChordNeeded = true;                       // FIX g (replaces the script's tick countdown)
var lastStepTick = 0;                            // FIX g
var freshProgression = true;                     // FIX f
var voiceChordAnchor = [60, 55, 50, 40];
var voicePrevPitch = [null, null, null, null];
var voiceTicksUntilMove = [0, 0, 0, 0];
var voiceHasNote = [false, false, false, false]; // FIX k: false while the anchor is only the placeholder above
var voiceSounding = [null, null, null, null];    // FIX b: {pitch, channel, offBeat} for each voice
var voiceKey = [null, null, null, null];         // FIX d: the held key a stopped take-over note belongs to
var wasPlaying = false;
var lastBoundary = 0;                            // FIX a, g
var prevBlockEndBeat = null;
var takenNow = -1;                               // PLUGIN TIMING: the voice being taken over at this very step

// ---- UI ----
var PluginParameters = [
    {name: "New Progression", type: "momentary", defaultValue: 0},
    {name: "Key Root", type: "menu",
        valueStrings: ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"],
        defaultValue: 0},
    {name: "Scale", type: "menu", valueStrings: SCALE_LABELS.slice(), defaultValue: 0},
    {name: "Harmonic Rhythm", type: "menu", valueStrings: HARM_RHYTHM_LABELS.slice(), defaultValue: 2},
    {name: "Cadence Strength", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 100, defaultValue: 60},
    {name: "Figuration Rate", type: "menu", valueStrings: RATE_LABELS.slice(), defaultValue: 2},
    {name: "Voice Activity", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 100, defaultValue: 35},
    {name: "Ornamentation Amount", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 100, defaultValue: 35},
    {name: "Register Spread", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 100, defaultValue: 50},
    {name: "Output Mode", type: "menu",
        valueStrings: ["Single Channel (Merged)", "4 Channels (S=1 A=2 T=3 B=4)"], defaultValue: 0},
    {name: "MIDI Override Target", type: "menu",
        valueStrings: ["None", "Soprano", "Alto", "Tenor", "Bass"], defaultValue: 0}
];
var VOICE_DEFAULT_VEL = [70, 65, 62, 75];
var VOICE_DEFAULT_VELVAR = [10, 10, 10, 8];
var VOICE_DEFAULT_GATE = [90, 90, 88, 92];
for (var vi = 0; vi < 4; vi++) {
    var vn = VOICE_NAMES[vi];
    PluginParameters.push({name: vn + " Enabled", type: "checkbox", defaultValue: 1});
    PluginParameters.push({name: vn + " Freeze", type: "checkbox", defaultValue: 0});
    PluginParameters.push({name: vn + " Velocity Base", type: "lin", minValue: 1, maxValue: 127, numberOfSteps: 126, defaultValue: VOICE_DEFAULT_VEL[vi]});
    PluginParameters.push({name: vn + " Velocity Variance", type: "lin", minValue: 0, maxValue: 30, numberOfSteps: 30, defaultValue: VOICE_DEFAULT_VELVAR[vi]});
    PluginParameters.push({name: vn + " Gate %", type: "lin", minValue: 10, maxValue: 100, numberOfSteps: 90, defaultValue: VOICE_DEFAULT_GATE[vi]});
}

function ParameterChanged(param, value) {
    if (param === 0 && value > 0) newProgression();
    if (param >= 11 && (param - 11) % 5 === 0 && value < 0.5) {                  // FIX m
        endVoice((param - 11) / 5, GetTimingInfo().blockStartBeat);
    }
}

function HandleMIDI(event) {
    var timingInfo = GetTimingInfo();
    if (event instanceof NoteOff) {                                              // FIX d
        releaseKey(event, timingInfo.blockStartBeat);
        return;
    }
    if (!(event instanceof NoteOn)) {                                            // FIX e
        if (event instanceof ControlChange && (event.number === 120 || event.number === 123)) {
            endAll(timingInfo.blockStartBeat);
        }
        event.send();
        return;
    }

    var targetIdx = Math.round(GetParameter("MIDI Override Target")) - 1; // -1 = None, 0-3 = voice index
    if (targetIdx < 0) {
        newProgression();
        return;
    }
    if (!timingInfo.playing) {                                                   // FIX d
        stoppedTakeOver(targetIdx, event, timingInfo.blockStartBeat);
        return;
    }
    overrideVoice(targetIdx, event.pitch, event.velocity);
}

function newProgression() {
    currentDegree = 0;
    newChordNeeded = true;
    freshProgression = true;                                                     // FIX f
    for (var v = 0; v < 4; v++) {
        if (GetParameter(VOICE_NAMES[v] + " Freeze") > 0.5) continue;            // FIX l
        voicePrevPitch[v] = null;
        voiceHasNote[v] = false;                                                 // FIX k
    }
    voiceTicksUntilMove = [0, 0, 0, 0];
}

// ---- FIX b: the note keeper -------------------------------------------------
function sendNote(on, pitch, velocity, channel, beat) {
    var e = on ? new NoteOn() : new NoteOff();
    e.pitch = pitch;
    e.velocity = velocity;
    e.channel = channel;
    if (beat <= GetTimingInfo().blockStartBeat) e.send(); else e.sendAtBeat(beat);
}

function isSounding(channel, pitch) {
    for (var v = 0; v < 4; v++) {
        var n = voiceSounding[v];
        if (n !== null && n.channel === channel && n.pitch === pitch) return true;
    }
    return false;
}

function endVoice(v, beat) {
    var n = voiceSounding[v];
    if (n === null) return;
    voiceSounding[v] = null;
    voiceKey[v] = null;
    if (!isSounding(n.channel, n.pitch)) sendNote(false, n.pitch, 0, n.channel, beat);
}

function startVoice(v, pitch, velocity, channel, beat, offBeat) {
    endVoice(v, beat);
    if (isSounding(channel, pitch)) sendNote(false, pitch, 0, channel, beat);    // strike it again
    sendNote(true, pitch, velocity, channel, beat);
    voiceSounding[v] = {pitch: pitch, channel: channel, offBeat: offBeat};
}

function endDue(upTo, strictlyBefore) {
    for (;;) {
        var best = -1;
        for (var v = 0; v < 4; v++) {
            var n = voiceSounding[v];
            if (n === null) continue;
            var due = strictlyBefore ? n.offBeat < upTo - 1e-9 : n.offBeat <= upTo + 1e-9;
            if (due && (best < 0 || n.offBeat < voiceSounding[best].offBeat - 1e-9)) best = v;   // same moment: S first
        }
        if (best < 0) return;
        endVoice(best, Math.max(Math.min(voiceSounding[best].offBeat, upTo), GetTimingInfo().blockStartBeat));
    }
}

function endAll(beat) {
    for (var v = 0; v < 4; v++) endVoice(v, beat);
}

// ---- Take-over ----------------------------------------------------------------
function channelFor(v) {
    return (Math.round(GetParameter("Output Mode")) === 0) ? 1 : (v + 1);
}

function takeNote(v, pitch) {
    var p = Math.max(0, Math.min(127, pitch));
    voicePrevPitch[v] = p;
    voiceChordAnchor[v] = p;
    voiceHasNote[v] = true;
    return p;
}

function overrideVoice(v, pitch, velocity) {
    var timingInfo = GetTimingInfo();
    var beat = timingInfo.blockStartBeat;

    // Cut off whatever this voice is currently sounding, immediately.
    endVoice(v, beat);

    var vn = VOICE_NAMES[v];
    var figStep = RATE_BEATS[GetParameter("Figuration Rate")];
    var voiceActivity = GetParameter("Voice Activity");
    var gatePct = GetParameter(vn + " Gate %");

    var p = takeNote(v, pitch);

    var holdTicks = pickHoldTicks(voiceActivity);
    voiceTicksUntilMove[v] = holdTicks - (takenNow === v ? 1 : 0);               // PLUGIN TIMING: this step counts

    if (GetParameter(vn + " Enabled") < 0.5) return;                             // FIX h

    var holdBeats = holdTicks * figStep;
    startVoice(v, p, velocity, channelFor(v), beat, beat + holdBeats * (gatePct / 100));
}

function stoppedTakeOver(v, event, beat) {                                       // FIX d
    endVoice(v, beat);
    var p = takeNote(v, event.pitch);
    if (GetParameter(VOICE_NAMES[v] + " Enabled") < 0.5) return;                 // FIX h
    startVoice(v, p, event.velocity, channelFor(v), beat, Infinity);
    voiceKey[v] = {channel: event.channel, pitch: event.pitch};
}

function releaseKey(event, beat) {                                               // FIX d
    for (var v = 0; v < 4; v++) {
        var k = voiceKey[v];
        if (k !== null && k.channel === event.channel && k.pitch === event.pitch) endVoice(v, beat);
    }
}

// ---- Harmony ------------------------------------------------------------------
function nearestPitchInRange(refPitch, pitchClasses, lo, hi) {
    var best = null, bestDist = Infinity;
    for (var p = lo; p <= hi; p++) {
        var pc = ((p % 12) + 12) % 12;
        if (pitchClasses.indexOf(pc) !== -1) {
            var d = Math.abs(p - refPitch);
            if (d < bestDist) { bestDist = d; best = p; }
        }
    }
    if (best === null) {                                                         // FIX c
        for (var q = lo - 1; q >= 0; q--) {
            if (pitchClasses.indexOf(q % 12) !== -1) return q;
        }
    }
    return (best === null) ? Math.round((lo + hi) / 2) : best;
}

function diatonicStep(pitch, keyScalePCs, dir) {
    var candidates = [];
    for (var p = pitch - 14; p <= pitch + 14; p++) {
        var pc = ((p % 12) + 12) % 12;
        if (keyScalePCs.indexOf(pc) !== -1) candidates.push(p);
    }
    var idx = 0, bestDist = Infinity;
    for (var i = 0; i < candidates.length; i++) {
        var d = Math.abs(candidates[i] - pitch);
        if (d < bestDist) { bestDist = d; idx = i; }
    }
    var newIdx = Math.max(0, Math.min(candidates.length - 1, idx + dir));
    return candidates[newIdx];
}

function pickNextDegree(fromDegree, numDegrees, cadenceStrength) {
    var weights = [];
    for (var d = 0; d < numDegrees; d++) {
        var dist = Math.min(Math.abs(d - fromDegree), numDegrees - Math.abs(d - fromDegree));
        var w = 1 / (1 + dist);
        if (d === 0 && fromDegree !== 0) {
            w = w * (1 + (cadenceStrength / 100) * 4);
        }
        weights.push(w);
    }
    var total = 0;
    for (var i = 0; i < weights.length; i++) total += weights[i];
    var r = Math.random() * total;
    for (var j = 0; j < weights.length; j++) {
        if (r < weights[j]) return j;
        r -= weights[j];
    }
    return fromDegree;
}

function getChordTones(scaleArr, degreeIndex, keyRootPC) {
    var len = scaleArr.length;
    var rootPC = (keyRootPC + scaleArr[degreeIndex % len]) % 12;
    var thirdPC = (keyRootPC + scaleArr[(degreeIndex + 2) % len]) % 12;
    var fifthPC = (keyRootPC + scaleArr[(degreeIndex + 4) % len]) % 12;
    return {rootPC: rootPC, tones: [rootPC, thirdPC, fifthPC]};
}

function advanceChord() {
    var keyRootPC = Math.round(GetParameter("Key Root"));
    var scaleArr = SCALES[Math.round(GetParameter("Scale"))];
    var cadenceStrength = GetParameter("Cadence Strength");
    var registerSpread = GetParameter("Register Spread");

    currentDegree = currentDegree % scaleArr.length;                             // FIX j
    currentDegree = freshProgression ? 0                                         // FIX f
        : pickNextDegree(currentDegree, scaleArr.length, cadenceStrength);
    var chord = getChordTones(scaleArr, currentDegree, keyRootPC);

    var halfWidth = 4 + (registerSpread / 100) * 8;
    var lo = [], hi = [];
    for (var i = 0; i < 4; i++) {
        lo.push(Math.max(0, Math.round(VOICE_CENTER[i] - halfWidth)));
        hi.push(Math.min(127, Math.round(VOICE_CENTER[i] + halfWidth)));
    }

    var sopPrev = (voicePrevPitch[0] !== null) ? voicePrevPitch[0] : VOICE_CENTER[0];
    var sopPitch = nearestPitchInRange(sopPrev, chord.tones, lo[0], hi[0]);

    var altPrev = (voicePrevPitch[1] !== null) ? voicePrevPitch[1] : VOICE_CENTER[1];
    var altHi = Math.min(hi[1], sopPitch - 1);
    var altPitch = nearestPitchInRange(altPrev, chord.tones, lo[1], Math.max(lo[1], altHi));

    var tenPrev = (voicePrevPitch[2] !== null) ? voicePrevPitch[2] : VOICE_CENTER[2];
    var tenHi = Math.min(hi[2], altPitch - 1);
    var tenPitch = nearestPitchInRange(tenPrev, chord.tones, lo[2], Math.max(lo[2], tenHi));

    var bassPrev = (voicePrevPitch[3] !== null) ? voicePrevPitch[3] : VOICE_CENTER[3];
    var bassHi = Math.min(hi[3], tenPitch - 1);
    var bassPitch = nearestPitchInRange(bassPrev, [chord.rootPC], lo[3], Math.max(lo[3], bassHi));

    var newAnchor = [sopPitch, altPitch, tenPitch, bassPitch];
    for (var v = 0; v < 4; v++) {
        var frozen = GetParameter(VOICE_NAMES[v] + " Freeze") > 0.5;
        if (!frozen || !voiceHasNote[v]) {                                       // FIX k
            voiceChordAnchor[v] = newAnchor[v];
        }
        voiceHasNote[v] = true;
        // Frozen voices keep their existing anchor (their last held pitch)
        // and still get forced to retrigger below, so they stay audible.
    }
    voiceTicksUntilMove = [0, 0, 0, 0]; // force every voice to retrigger at the new chord
}

function pickHoldTicks(voiceActivity) {
    var avg = 8 - (voiceActivity / 100) * 6;
    var lo = Math.max(1, Math.round(avg - 2));
    var hi = Math.round(avg + 2);
    return Math.floor(Math.random() * (hi - lo + 1)) + lo;
}

function scheduleSubdivision(beat, tick) {
    var figStep = RATE_BEATS[GetParameter("Figuration Rate")];

    var harmTicks = HARM_RHYTHM_BEATS[GetParameter("Harmonic Rhythm")] * 48;     // FIX g
    if (newChordNeeded || Math.floor(tick / harmTicks) !== Math.floor(lastStepTick / harmTicks)) {
        advanceChord();
        newChordNeeded = false;
    }
    lastStepTick = tick;

    var keyRootPC = Math.round(GetParameter("Key Root"));
    var scaleArr = SCALES[Math.round(GetParameter("Scale"))];
    var keyScalePCs = [];
    for (var k = 0; k < scaleArr.length; k++) keyScalePCs.push((keyRootPC + scaleArr[k]) % 12);

    var ornamentAmt = GetParameter("Ornamentation Amount");
    var voiceActivity = GetParameter("Voice Activity");

    for (var v = 0; v < 4; v++) {
        var vn = VOICE_NAMES[v];
        if (GetParameter(vn + " Enabled") < 0.5) continue;

        if (voiceTicksUntilMove[v] > 0) {
            voiceTicksUntilMove[v]--;
            continue;
        }

        var frozen = GetParameter(vn + " Freeze") > 0.5;
        var prev = (voicePrevPitch[v] !== null) ? voicePrevPitch[v] : voiceChordAnchor[v];
        var pitch;
        if (frozen) {
            pitch = prev; // repeat the same held pitch, ignore harmony/ornamentation
        } else if (!freshProgression && Math.random() * 100 < ornamentAmt) {     // FIX f
            var dir = (Math.random() < 0.5) ? -1 : 1;
            pitch = diatonicStep(prev, keyScalePCs, dir);
        } else {
            pitch = voiceChordAnchor[v];
        }
        pitch = Math.max(0, Math.min(127, pitch));
        voicePrevPitch[v] = pitch;
        voiceHasNote[v] = true;

        var holdTicks = pickHoldTicks(voiceActivity);
        voiceTicksUntilMove[v] = holdTicks - 1;

        var velBase = GetParameter(vn + " Velocity Base");
        var velVar = GetParameter(vn + " Velocity Variance");
        var gatePct = GetParameter(vn + " Gate %");
        var velocity = Math.round(Math.max(1, Math.min(127, velBase + (Math.random() * 2 - 1) * velVar)));

        if (v === takenNow) { endVoice(v, beat); continue; }                     // PLUGIN TIMING

        var holdBeats = holdTicks * figStep;
        startVoice(v, pitch, velocity, channelFor(v), beat, beat + holdBeats * (gatePct / 100));
    }

    freshProgression = false;                                                    // FIX f
}

// FIX a, g, i: steps fall on multiples of the Figuration Rate counted from bar 1 beat 1 (Logic's beat 1.0),
// the step at the very start of playback or of a cycle is played, and a jump or cycle wrap ends every note.
function ProcessMIDI() {
    var timingInfo = GetTimingInfo();
    if (!timingInfo.playing) {
        if (wasPlaying) endAll(timingInfo.blockStartBeat);
        wasPlaying = false;
        prevBlockEndBeat = null;
        return;
    }

    var rate = GetParameter("Figuration Rate");
    var stepLength = RATE_BEATS[rate];
    var start = timingInfo.blockStartBeat - 1, end = timingInfo.blockEndBeat - 1;   // song position, from 0

    var discontinuity = (prevBlockEndBeat === null) ||
        (Math.abs(timingInfo.blockStartBeat - prevBlockEndBeat) > 0.02);

    var k;
    if (discontinuity) {
        endAll(timingInfo.blockStartBeat);
        newChordNeeded = true;
        k = Math.ceil((start - 0.001) / stepLength);
        lastBoundary = (k - 1) * stepLength;
    } else {
        k = Math.max(Math.ceil((start - 0.02) / stepLength), Math.floor((lastBoundary + 1e-7) / stepLength) + 1);
    }
    wasPlaying = true;

    for (; k * stepLength < end - 1e-7; k++) {
        endDue(k * stepLength + 1, false);
        scheduleSubdivision(k * stepLength + 1, k * RATE_TICKS[rate]);
        lastBoundary = k * stepLength;
    }
    endDue(timingInfo.blockEndBeat, true);

    prevBlockEndBeat = timingInfo.blockEndBeat;
}
