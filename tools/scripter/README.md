# The script

Baroque Quartet Generator v4, the specification Partimento is built from. A Logic Pro Scripter (MIDI FX) script: put a
Scripter in a MIDI FX slot, choose "Open Script in Editor", paste a file in, press "Run Script".

| File | What it is |
|---|---|
| `baroque_quartet_generator_v4.js` | The original, untouched. (Typed back from the copy in the Claude Project, as no file copy of it could be downloaded; its comments and code are the same, its spacing may not be byte for byte.) |
| `baroque_quartet_generator_v4_reference.js` | The reference copy: the original with only the approved fixes a to m, each marked "FIX". |

`tools/parity/` runs both in a simulated Scripter with beat timing and compares them with the plugin's engine on every
build.
