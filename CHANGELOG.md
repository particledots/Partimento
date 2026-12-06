# Changelog

## 0.2.0 — milestone 2 (built and tested in Logic 2026-12-05)

- Logic test result (Bryn, Intel Mac with Logic 10.7.8; "everything worked as described"): all eight test steps worked: a
  0.1.0 project restored; Cycle Passes; Phrase Cadence; Loop Chords, also after save and reopen; Swing and its dimming at
  1/8T; Octave and a played key; nothing left ringing after Stop. CI (run 47597655229), all jobs passed: engine tests
  3,572,749 checks, defaults against the frozen 0.1.0 engine 450,665 notes none different, script comparison 445,542 notes
  none different, plugin-layer check 5,806,219 checks, auval succeeded (aumi), pluginval level 5 passed (AU and VST3).

- The five extras, whose controls were already in the list from 0.1.0: **Cycle Passes** (Evolve or Repeat), **Phrase
  Cadence** (every 4, 8 or 16 chords, dominant then tonic), **Loop Chords** (the last 2 to 16 chords go round), **Swing**
  (0 to 75 %, not on triplet rates) and **Octave** for each voice (-2 to +2).
- The panel: the Milestone 2 section is now **Extras**, with a line under the first three saying what each is doing.
- The Loop Chords loop is saved with the project.
- With the extras at their defaults the plugin plays exactly what 0.1.0 plays (checked against a frozen copy of the 0.1.0
  engine), and projects saved by 0.1.0 restore. No control renamed, reordered or re-ranged.

## 0.1.0 — milestone 1 (built and tested in Logic 2026-12-05)

- Logic test result (Bryn, M4 Mac mini with Logic 11.2.2 and Intel Mac with Logic 10.7.8): all eight test steps worked on
  both Macs: load, panel and Zoom; notes and display on Play; same music for the same Seed; cycle; no hanging notes with
  settings changes, playhead moves, bypass and Stop; Freeze with New Progression; playing a voice and starting a new
  progression from keys; save and reopen. CI (run 47589476171), all jobs passed: script comparison 445,542 notes with none
  different, engine tests 871,810 checks, plugin-layer check 5,676,955 checks, auval succeeded (aumi), pluginval level 5
  passed (AU and VST3).

- First build: Baroque Quartet Generator v4 as an AU MIDI effect (and VST3), universal binary, macOS 11 or newer.
- The script's whole behaviour, 31 controls and 28 scales, with a seeded random generator, a Seed control and On Play.
- Fixed (approved): a, the step on Play and at each cycle wrap is played; b, no stale note-offs; c, no out-of-key bass at
  small Spread; d, a note played to a voice while stopped ends with the key; e, controllers, bend, pedal and pressure pass
  through; f, a progression starts on the tonic; g, steps and chords locked to the song position; h, a switched-off voice
  stays silent on take-over; i, 1/2 steps on beats 1 and 3; j, a smaller scale cannot stick the harmony; k, a voice frozen
  early takes the first chord's note; l, New Progression keeps frozen notes, which are saved with the project; m, switching
  a voice off ends its note.
- The panel, and the complete list of 41 controls (milestone 2's eight are dimmed).
