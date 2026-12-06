/*
  BAROQUE QUARTET GENERATOR v4 — for Logic Pro's Scripter (MIDI FX)
  -------------------------------------------------------------------
  v4 fixes a cycle-mode bug: with a loop set in Logic, high notes
  could get stuck and then appear to retrigger/accumulate as the
  loop repeated. Cause: a loop wrap can strand an already-scheduled
  note-off at a beat position that's now "in the future" relative to
  where the transport jumped back to, so it doesn't fire when it
  should -- and can instead cut off a completely different, later
  note at the same pitch. Fixed by force-killing every currently
  sounding note the instant a loop wrap or transport stop is
  detected, rather than relying on old scheduled note-offs to still
  land correctly across the discontinuity.

  Also carries v3's two ways to intervene in a specific voice live,
  without stopping or resetting the whole progression:

  1. FREEZE (per voice) -- a checkbox per voice. When on, that voice
     stops moving through the harmony and keeps repeating its last
     note instead, while the other voices continue normally. (Under
     the hood it's still re-triggering that same note each hold
     cycle rather than one infinitely-sustained note, since a script
     can't extend a note-off it already scheduled -- but the audible
     effect is a held, static voice against a moving texture.)

  2. MIDI OVERRIDE TARGET -- a menu (None / Soprano / Alto / Tenor /
     Bass). With a voice selected, playing a MIDI note into the
     plug-in immediately retargets THAT voice to the pitch you
     played -- cutting its currently-sounding note short and
     replacing it, live, like reaching in and playing one line of
     the quartet yourself. The other three voices are untouched and
     keep generating normally. When Override Target is "None" (the
     default), playing a note behaves as before: it resets the whole
     progression.

  An overridden or unfrozen voice picks back up on its own at the
  next chord change, or the next time its hold naturally ends,
  whichever comes first.

  SETUP: same as v2 -- insert as MIDI FX, paste in, Run, press play.
*/

var NeedsTimingInfo = true;

var VOICE_NAMES = ["Soprano", "Alto", "Tenor", "Bass"];
var VOICE_CENTER = [72, 65, 57, 48];

var RATE_LABELS = ["1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/64"];
var RATE_BEATS = {0: 2, 1: 1, 2: 0.5, 3: (1 / 3), 4: 0.25, 5: (1 / 6), 6: 0.125, 7: 0.0625};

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
var chordTicksRemaining = 0;
var voiceChordAnchor = [60, 55, 50, 40];
var voicePrevPitch = [null, null, null, null];
var voiceTicksUntilMove = [0, 0, 0, 0];
var voiceLastNoteOn = [null, null, null, null]; // for early cutoff on manual override
var lastStepBeat = -1;
var prevBlockEndBeat = null;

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
}

function HandleMIDI(event) {
    if (!(event instanceof NoteOn)) return;

    var targetIdx = Math.round(GetParameter("MIDI Override Target")) - 1; // -1 = None, 0-3 = voice index
    if (targetIdx < 0) {
        newProgression();
        return;
    }
    overrideVoice(targetIdx, event.pitch, event.velocity);
}

function newProgression() {
    currentDegree = 0;
    chordTicksRemaining = 0;
    voicePrevPitch = [null, null, null, null];
    voiceTicksUntilMove = [0, 0, 0, 0];
}

function overrideVoice(v, pitch, velocity) {
    var timingInfo = GetTimingInfo();
    var beat = timingInfo.blockStartBeat;

    // Cut off whatever this voice is currently sounding, immediately.
    if (voiceLastNoteOn[v] !== null) {
        var earlyOff = new NoteOff(voiceLastNoteOn[v]);
        earlyOff.velocity = 0;
        earlyOff.send();
    }

    var vn = VOICE_NAMES[v];
    var outputMode = Math.round(GetParameter("Output Mode"));
    var figStep = RATE_BEATS[GetParameter("Figuration Rate")];
    var voiceActivity = GetParameter("Voice Activity");
    var gatePct = GetParameter(vn + " Gate %");

    var noteOn = new NoteOn();
    noteOn.pitch = Math.max(0, Math.min(127, pitch));
    noteOn.velocity = velocity;
    noteOn.channel = (outputMode === 0) ? 1 : (v + 1);
    noteOn.send();

    voiceLastNoteOn[v] = noteOn;
    voicePrevPitch[v] = noteOn.pitch;
    voiceChordAnchor[v] = noteOn.pitch;

    var holdTicks = pickHoldTicks(voiceActivity);
    voiceTicksUntilMove[v] = holdTicks;

    var holdBeats = holdTicks * figStep;
    var noteOff = new NoteOff(noteOn);
    noteOff.velocity = 0;
    noteOff.sendAtBeat(beat + holdBeats * (gatePct / 100));
}

function nearestPitchInRange(refPitch, pitchClasses, lo, hi) {
    var best = null, bestDist = Infinity;
    for (var p = lo; p <= hi; p++) {
        var pc = ((p % 12) + 12) % 12;
        if (pitchClasses.indexOf(pc) !== -1) {
            var d = Math.abs(p - refPitch);
            if (d < bestDist) { bestDist = d; best = p; }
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

    currentDegree = pickNextDegree(currentDegree, scaleArr.length, cadenceStrength);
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
        if (!frozen) {
            voiceChordAnchor[v] = newAnchor[v];
        }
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

function scheduleSubdivision(beat) {
    var figStep = RATE_BEATS[GetParameter("Figuration Rate")];

    if (chordTicksRemaining <= 0) {
        advanceChord();
        var harmBeats = HARM_RHYTHM_BEATS[GetParameter("Harmonic Rhythm")];
        chordTicksRemaining = Math.max(1, Math.round(harmBeats / figStep));
    }

    var keyRootPC = Math.round(GetParameter("Key Root"));
    var scaleArr = SCALES[Math.round(GetParameter("Scale"))];
    var keyScalePCs = [];
    for (var k = 0; k < scaleArr.length; k++) keyScalePCs.push((keyRootPC + scaleArr[k]) % 12);

    var ornamentAmt = GetParameter("Ornamentation Amount");
    var voiceActivity = GetParameter("Voice Activity");
    var outputMode = Math.round(GetParameter("Output Mode"));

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
        } else if (Math.random() * 100 < ornamentAmt) {
            var dir = (Math.random() < 0.5) ? -1 : 1;
            pitch = diatonicStep(prev, keyScalePCs, dir);
        } else {
            pitch = voiceChordAnchor[v];
        }
        pitch = Math.max(0, Math.min(127, pitch));
        voicePrevPitch[v] = pitch;

        var holdTicks = pickHoldTicks(voiceActivity);
        voiceTicksUntilMove[v] = holdTicks - 1;

        var velBase = GetParameter(vn + " Velocity Base");
        var velVar = GetParameter(vn + " Velocity Variance");
        var gatePct = GetParameter(vn + " Gate %");
        var velocity = Math.round(Math.max(1, Math.min(127, velBase + (Math.random() * 2 - 1) * velVar)));

        var noteOn = new NoteOn();
        noteOn.pitch = pitch;
        noteOn.velocity = velocity;
        noteOn.channel = (outputMode === 0) ? 1 : (v + 1);
        noteOn.sendAtBeat(beat);
        voiceLastNoteOn[v] = noteOn;

        var holdBeats = holdTicks * figStep;
        var noteOff = new NoteOff(noteOn);
        noteOff.velocity = 0;
        noteOff.sendAtBeat(beat + holdBeats * (gatePct / 100));
    }

    chordTicksRemaining--;
}

// Loop wraps and manual relocates can strand already-scheduled
// note-offs (aimed at a beat position that's now "in the future"
// relative to where the transport jumped to), which is what causes
// notes to hang and then get shut off by a stray note-off much
// later -- appearing as stuck/accumulating notes. Force-killing
// every currently-tracked note the instant a discontinuity is
// detected sidesteps this rather than relying on old scheduled
// note-offs to still land correctly.
function killAllHeldNotes() {
    for (var v = 0; v < 4; v++) {
        if (voiceLastNoteOn[v] !== null) {
            var off = new NoteOff(voiceLastNoteOn[v]);
            off.velocity = 0;
            off.send();
            voiceLastNoteOn[v] = null;
        }
    }
}

function ProcessMIDI() {
    var timingInfo = GetTimingInfo();
    if (!timingInfo.playing) {
        if (lastStepBeat >= 0) killAllHeldNotes();
        lastStepBeat = -1;
        prevBlockEndBeat = null;
        return;
    }

    var stepLength = RATE_BEATS[GetParameter("Figuration Rate")];

    var discontinuity = (prevBlockEndBeat === null) ||
        (Math.abs(timingInfo.blockStartBeat - prevBlockEndBeat) > stepLength);

    if (lastStepBeat < 0 || discontinuity) {
        lastStepBeat = Math.floor(timingInfo.blockStartBeat / stepLength) * stepLength;
        if (discontinuity) {
            chordTicksRemaining = 0;
            killAllHeldNotes();
        }
    }

    var nextStep = lastStepBeat + stepLength;
    while (nextStep < timingInfo.blockEndBeat) {
        if (nextStep >= timingInfo.blockStartBeat) {
            scheduleSubdivision(nextStep);
        }
        lastStepBeat = nextStep;
        nextStep += stepLength;
    }

    prevBlockEndBeat = timingInfo.blockEndBeat;
}
