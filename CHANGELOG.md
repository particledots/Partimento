# Changelog

## 0.1.0 — milestone 1 (built; not yet tested in Logic)

- First build: Baroque Quartet Generator v4 as an AU MIDI effect (and VST3), universal binary, macOS 11 or newer.
- The script's whole behaviour, 31 controls and 28 scales, with a seeded random generator, a Seed control and On Play.
- Fixed (approved): a, the step on Play and at each cycle wrap is played; b, no stale note-offs; c, no out-of-key bass at
  small Spread; d, a note played to a voice while stopped ends with the key; e, controllers, bend, pedal and pressure pass
  through; f, a progression starts on the tonic; g, steps and chords locked to the song position; h, a switched-off voice
  stays silent on take-over; i, 1/2 steps on beats 1 and 3; j, a smaller scale cannot stick the harmony; k, a voice frozen
  early takes the first chord's note; l, New Progression keeps frozen notes, which are saved with the project; m, switching
  a voice off ends its note.
- The panel, and the complete list of 41 controls (milestone 2's eight are dimmed).
