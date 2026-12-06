# Partimento

An AU MIDI effect for Logic Pro (plus a VST3): a self-playing four-voice (soprano, alto, tenor, bass) texture in a Baroque
manner. It walks through the chords of a chosen scale, pulls back to the tonic, and ornaments by scale step. It is Bryn's
Logic Scripter script **Baroque Quartet Generator v4** made into a plugin, by particledots.

Status: **both milestones finished (version 0.2.0, the five extras), tested in Logic on 2026-12-05.**

0.2.0 test result (Bryn, Intel Mac with macOS 12.7.8 and Logic 10.7.8; "everything worked as described"): all eight test
steps worked: a project from 0.1.0 keeps its settings; Cycle Passes dimmed with Logic's Cycle off; Repeat plays every pass
the same and Evolve lets them differ; Phrase Cadence gives the dominant then the tonic; Loop Chords goes round, with Cadence
Strength dimmed, and survives save and reopen; Swing shuffles and dims at 1/8T; Octave and a played key as described; no
notes left ringing after changing the extras and pressing Stop. CI (run 47597655229, commit 0922cc3), all jobs passed:
engine tests 3,572,749 checks; the 0.2.0 engine at its defaults against a frozen copy of the 0.1.0 engine, 450,665 notes
none different; script comparison 445,542 notes none different; plugin-layer check 5,806,219 checks (projects of 0.1.0 and
0.2.0 restore); auval succeeded (aumi Prtm Pdot); pluginval level 5 passed (AU and VST3).

0.1.0 test result (Bryn, M4 Mac mini with macOS Tahoe and Logic 11.2.2, and Intel Mac with macOS 12.7.8 and Logic 10.7.8;
"tested on both macs ... fabulous"): all eight test steps worked. Loads, the panel and Zoom; four voices on Play with Chord
Now and Now Playing following; Seed 123 gives the same music again from bar 1 and nothing rings after Stop; a 2-bar cycle;
no hanging notes with Scale, Rate, Harmonic Rhythm, Soprano off and on, playhead moves, bypass and Stop ("yes as
described"); Freeze on Bass with New Progression; keys taking over the soprano while playing and while stopped, and a key
with None starting again; "resizes well, saves and reopens correctly". CI (run 47589476171): script comparison 152,508 notes
(reference against original) and 445,542 notes (engine against reference), none different (also on Apple Silicon); engine
tests 871,810 checks; plugin-layer check 5,676,955 checks; auval succeeded (aumi Prtm Pdot); pluginval level 5 passed (AU
and VST3).

## Using it

Put Partimento in a **MIDI FX slot** above a software instrument and press Play. Defaults: C Major, a chord every 4 beats,
1/8 figuration, all four voices on channel 1.

- **Progression.** **New Progression** starts again from the tonic. **Seed** (1 to 9999) is the music's number; it is saved
  with the project. Drag it, double-click to type, or press **New Seed**. **On Play: From Seed** (default) starts the Seed's
  music every time you press Play; **Carry On** goes on from where it stopped.
- **Key & Harmony.** **Key Root**, the script's 28 **scales**, **Harmonic Rhythm** (how long each chord lasts), **Cadence**
  (Cadence Strength: the pull back to the tonic), **Spread** (Register Spread: how wide each voice's range is).
- **Figuration.** **Rate** (1/2 to 1/64), **Voice Activity** (higher: shorter notes), **Ornamentation** (steps away from the
  chord note, along the scale).
- **Played Notes.** A key you play goes to **None** (default: it starts a new progression) or to one voice, **S, A, T or B**
  (the MIDI Override Target). A gold line shows where it goes. The keys are used by Partimento and are not heard themselves.
- **Chord Now** shows the chord, its notes, and every chord of the scale with the current one lit.
- **The Four Voices.** Each has **On**, **Freeze** (keeps its note and strikes it again as the others move), **Velocity**,
  **Variance**, **Gate**, **Octave** (-2 to +2), and shows the note it is playing (Logic's names, C3 = middle C). **Held**
  marks a frozen voice.
- **Output.** **Single (Merged)**: everything on channel 1. **4 Channels**: soprano 1, alto 2, tenor 3, bass 4.
- **Zoom** (top right, 75 to 200 %) is saved with the project.
- **Extras** (all off or neutral by default, when Partimento plays exactly as 0.1.0 did):
  - **Cycle Passes: Evolve** (default) or **Repeat** (every pass of Logic's cycle plays the same music).
  - **Phrase Cadence: Off** (default) or every **4, 8 or 16 chords**: the phrase ends dominant, then tonic.
  - **Loop Chords: Off** (default) or the last **2, 4, 8 or 16** chords go round while the voices keep figuring.
  - **Swing** 0 to 75 % (default 0).
  - The line under each of the first three says what it is doing. A dimmed control does nothing at the moment: Cycle Passes
    while Logic's Cycle is off, Swing at the triplet rates, Cadence Strength while chords are going round.

Logic's own list of controls (automation) uses the script's names.

## How it behaves

- **Same seed, same music:** with From Seed, the same Seed, settings, automation and play start position give the same
  notes. Starting in the middle of a song starts the Seed's music there; it is not "scrubbed" forward from bar 1.
- **Cycle:** each pass goes on evolving, as in the script, unless Cycle Passes is Repeat.
- **Steps and chords follow Logic's song position**, counted from bar 1 (in beats).
- **Changing Seed while playing** starts that Seed's music at the next step. Frozen voices keep their notes.
- **New copies** of the plugin each pick their own Seed.
- **Playing a voice while Logic plays:** your note sounds at once and lasts as long as one of that voice's own notes would
  (Voice Activity, Rate, Gate), then the voice carries on from it. If a chord change comes first, it replaces your note.
  Releasing the key changes nothing.
- **Playing a voice while Logic is stopped:** the note sounds while you hold the key. Pressing Play ends it. In From Seed it
  is only kept afterwards if the voice is frozen.
- **A note played exactly on a step** (for example a quantised note in a region) wins over that step.
- **With None,** a key played on a step starts the new progression on that step. New Progression or a key pressed while
  stopped has no lasting effect in From Seed, because Play starts from the Seed. Played by hand while playing, they are part
  of the music only if recorded (as notes or automation).
- **After New Progression,** a voice frozen before the next chord arrives takes its note from that new chord.
- **Frozen notes** survive Stop, Play and New Progression, and are saved with the project.
- **Harmonic Rhythm "1 beat" with Rate "1/2"** changes chord every 2 beats (steps only fall every 2 beats). The panel says
  so when both are chosen.
- **Voices can cross,** as in the script.
- **Very high Ornamentation** lets voices wander far outside their usual ranges, as in the script: a voice only returns to
  its range when it takes a chord note rather than an ornament, and at 100 % it never does.
- **MIDI:** controllers, sustain pedal, pitch bend, pressure, program changes and system messages pass through unchanged.

### The extras

- **Repeat** plays again the pass that began the last time the playhead was at the cycle start, so switching it on during a
  pass keeps the pass you are hearing. If you press Play inside the cycle, the first full pass is the one kept. Stop, or
  moving the cycle edges, forgets it; it is not saved with the project.
- While repeating, every control still works. Freeze, switching a voice on or off, and Ornamentation can also shift the
  other voices' figures; undo the change and the original pass returns.
- While repeating, a frozen voice keeps its note through the cycle point. A note you play by hand, New Progression, or a
  key with None lasts to the end of that pass; then the kept pass returns. To keep a played note, freeze that voice. Notes
  in a region inside the cycle happen on every pass.
- **Changing Seed while repeating:** the new Seed is heard from the next step; from the next pass you get what it plays when
  Play is pressed at the cycle start, and that repeats.
- **Phrase Cadence** counts chords from bar 1 of the song (4-beat chords, every 4: bar 3 dominant, bar 4 tonic), also after
  moving the playhead. A new progression's first chord is still the tonic. The dominant is the scale's own chord on the step
  nearest a fifth (so minor in Natural Minor; Locrian, Enigmatic, Iwato, Whole Tone, Octatonic (Whole-Half) and Prometheus
  use the tritone step). There are no ornaments on the first strike of either cadence chord. Frozen voices do not move.
- **Loop Chords** takes the last chords, including the one sounding, from the next chord change; if fewer have been heard it
  collects new ones first. Each stays tied to its place in the song. Changing Key Root or Scale carries the loop with it.
  Changing its length picks again from the chords heard before it began (up to 16), so 8 to 2 to 8 gets the 8 back. The loop
  survives Stop and Play and is saved with the project; Off, New Progression, a None key or a new Seed clear it (while
  repeating, only to the end of the pass). With Phrase Cadence as well, the two cadence chords replace the loop's chord
  where they fall.
- **Swing** makes every second step, counted from bar 1, late by that percentage of a step: 33 % is a triplet shuffle, 75 %
  very lopsided. At 1/4 and 1/2 it swings whole beats, including chord changes that fall on late steps. A key played between
  a step's straight and swung times counts as on that step. No swing at 1/8T and 1/16T.
- **Octave** moves only what is sent out, from that voice's next note, frozen voices included; the harmony is chosen as
  without it. A key you play sounds at the pitch you played, then the voice carries on in its Octave. A note pushed past
  Logic's lowest or highest note is brought back by octaves.

### No stuck notes

- A note's release is decided when it starts. Changing a control never cuts it, except switching its voice off, which ends
  it at once. Changing Output Mode takes effect from each voice's next note; the old note is released on its old channel.
- Stop, a jump of the playhead, the cycle point, Logic resetting the plugin, All Notes Off / All Sound Off and bypass switch
  off every note Partimento has sent, at once.
- Two voices on the same pitch and channel: the second strikes it again, and the release comes when the last one lets go.

## The script and the plugin

The plugin's notes are checked against the script on every build (below). The fixes, approved before building, are in
`tools/scripter/baroque_quartet_generator_v4_reference.js`:

| Fix | In the script | In Partimento |
|---|---|---|
| a | the step on Play and at each cycle wrap is skipped | played |
| b | a note-off left pending can cut a later note of the same pitch short | each voice ends its own note; shared pitches handled |
| c | Spread below 19 can give the bass a wrong, out-of-key note | the nearest right note, just below the range if need be |
| d | a note played to a voice while stopped stays on | sounds only while the key is held |
| e | controllers, pitch bend, pedal and pressure are swallowed | passed through |
| f | the first chord of a progression is random | the tonic, without ornaments on that first step |
| g | chords count from where Play started; changing Rate shifts the grid | both locked to the song position |
| h | a switched-off voice sounds when played into | silent (it remembers the note) |
| i | at 1/2, steps fall on beats 2 and 4 | beats 1 and 3 |
| j | changing to a scale with fewer notes can leave the harmony stuck | cannot |
| k | a voice frozen before playing holds a placeholder note | takes the first chord's note |
| l | New Progression changes a frozen voice's note | it keeps it |
| m | switching a voice off leaves its note sounding | ends it at once |

Also different, because it is a plugin: the random numbers are **seeded** (so it does not repeat what your Scripter copy
played), with the Seed and On Play controls; played keys act at their exact moment rather than at the start of the next
audio block.

## Controls (fixed from 0.1.0)

Ids, order, ranges and menus never change; anything new is added at the end.

| # | Name in Logic | Range | Default | Works from |
|---|---|---|---|---|
| 1 | New Progression | button | off | 0.1.0 |
| 2 | Key Root | C to B | C | 0.1.0 |
| 3 | Scale | 28 scales | Major (Ionian) | 0.1.0 |
| 4 | Harmonic Rhythm | 1, 2, 4, 8, 16, 32 beats | 4 beats | 0.1.0 |
| 5 | Cadence Strength | 0 to 100 | 60 | 0.1.0 |
| 6 | Figuration Rate | 1/2, 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/64 | 1/8 | 0.1.0 |
| 7 | Voice Activity | 0 to 100 | 35 | 0.1.0 |
| 8 | Ornamentation Amount | 0 to 100 | 35 | 0.1.0 |
| 9 | Register Spread | 0 to 100 | 50 | 0.1.0 |
| 10 | Output Mode | Single Channel (Merged), 4 Channels (S=1 A=2 T=3 B=4) | Single | 0.1.0 |
| 11 | MIDI Override Target | None, Soprano, Alto, Tenor, Bass | None | 0.1.0 |
| 12 to 31 | for Soprano, Alto, Tenor, Bass in turn: Enabled, Freeze, Velocity Base (1 to 127), Velocity Variance (0 to 30), Gate % (10 to 100) | | on, off; 70/65/62/75; 10/10/10/8; 90/90/88/92 | 0.1.0 |
| 32 | Seed | 1 to 9999 | random for each new copy | 0.1.0 |
| 33 | On Play | From Seed, Carry On | From Seed | 0.1.0 |
| 34 | Cycle Passes | Evolve, Repeat | Evolve | 0.2.0 |
| 35 | Phrase Cadence | Off, every 4, 8, 16 chords | Off | 0.2.0 |
| 36 | Loop Chords | Off, 2, 4, 8, 16 chords | Off | 0.2.0 |
| 37 | Swing | 0 to 75 | 0 | 0.2.0 |
| 38 to 41 | Soprano, Alto, Tenor, Bass Octave | -2 to +2 | 0 | 0.2.0 |

## Later (not planned; only built if asked)

- Factory presets.
- A limit on how far a voice can wander at very high Ornamentation (the script has none).
- An eight-voice version ("Partimento Octet"): best as a separate plugin that starts from a copy of this engine, so this
  plugin and its proofs stay untouched. Needs decisions on how voices 5 to 8 are voiced (octave doubling of the first four,
  or added sevenths and ninths), eight voice ranges, a new panel draft, and a check that its first four voices match this
  plugin note for note. A first try could be a double choir: the second four voices copy the first four an octave apart
  with their own Voice Activity and Ornamentation, on channels 5 to 8. Not designed or built.

## The panel

The "gold sections" look of Anamnesis 0.3.1 (`plugin/Source/Style.h` is a copy under Partimento's namespace; only the panel
size, the title's position and the title text differ): black panel, gold hairline frames and flow lines, cream knob caps on
black skirts, blue lamps as the only colour, Space Grotesk with the title in Marcellus (SIL Open Font License, in
`plugin/Fonts/`). Designed at 960 x 756 units and scaled by the Zoom menu. The fixed artwork and the row of chords are stored
pictures; at most 30 times a second only what has changed is redrawn, and nothing while the window is closed.

## Checks run on every push (a failure turns the build red)

- **Script against engine** (`tools/parity/`): the script runs in a simulated Scripter with beat timing and the same random
  numbers as the plugin. The reference copy is compared with the original (500 scenarios, where the fixes change nothing),
  and the engine with the reference copy (2,000 scenarios with every control, stop and Play, playhead jumps, cycle, played
  keys, New Progression, All Notes Off and Seed changes): every note, channel, time, length and velocity. The first 31
  controls are compared with the script's own list.
- **Engine tests**: each fix; keys at their exact moment; the same music at several sample rates and block sizes; From Seed
  and Carry On; cycle blocks; resets, bypass and held notes; the five extras; with the extras at their defaults, note for
  note the same as a frozen copy of the 0.1.0 engine; stuck-note fuzzes of 1,200,000 blocks.
- **Plugin-layer check** (`check/`): the control list and a saved project of every version; the plugin sends what the engine
  sends, at the same samples, and with the extras at their defaults what the 0.1.0 engine sends; other MIDI passes
  unchanged; Seed, On Play, New Progression, frozen notes and the kept loop through the plugin and saved projects; automation of every control, stop, jump, cycle, reset, All Notes Off and bypass; two stuck-note
  fuzzes through the plugin; the panel (title at five zoom sizes measured in the drawn pixels, every text fits and none
  touches another, no controls overlap, stored pictures used, drawing cost). It uploads pictures of the panel.
- **macOS build**: universal binary (Apple Silicon and Intel), macOS 11, ad-hoc signed, the tests above again on Apple
  Silicon, Apple's `auval -v aumi Prtm Pdot` and pluginval at strictness 5 (AU and VST3), all required to pass, then the
  package.

## Where things are, and what came from where

| Folder | What it is | From |
|---|---|---|
| `engine/` | The quartet, the transport grid and the note keeper. Plain C++. | New: a line-by-line port of the script. Transport, jump and cycle handling as in Wanderline, which follows Fractal-Garden. |
| `engine/frozen010/` | The 0.1.0 engine, kept unchanged and built only for the tests. | Wanderline's pattern. |
| `plugin/` | What Logic sees, the controls and the panel. | Set up as in Continuo and Wanderline; the look from Anamnesis; panel new. |
| `check/` | `PartimentoCheck`. | Continuo's pattern as grown in Wanderline; tests new. |
| `tools/parity/` | Script against engine. | Wanderline's idea; new for this script. |
| `tools/scripter/` | The script: original and reference copy. | Yours. |
| `tools/install/` | The shared installer (unchanged) and INSTALL.txt. | Continuo. |
| `.github/workflows/` | The automatic build. | Wanderline's, which is Continuo's with auval and pluginval made required. |

## Getting the plugin

Actions tab, latest **build** run, **Artifacts**, **Partimento-macOS**. Unzip and follow `INSTALL.txt`.

## Notes

- Test machines: M4 Mac mini (macOS Tahoe, Logic Pro 11.2.2) and an Intel Mac (macOS 12.7.8, Logic Pro 10.7.8).
- Signed ad-hoc only (no Apple Developer account), hence the Terminal line in INSTALL.txt.
- Fixed identifiers (never to be changed): name Partimento, bundle id `com.particledots.partimento`, manufacturer code
  `Pdot`, plugin code `Prtm`, AU type MIDI effect (`aumi`).
