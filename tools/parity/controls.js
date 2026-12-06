// The script's controls against the plugin's shipped control list: the first 31 must be the script's, in its order, with
// its names, ranges, menu lists and defaults.
//   node tools/parity/controls.js check/golden/layout-0.1.0.txt
const fs = require ('fs'), { load } = require ('./script.js');
const lines = fs.readFileSync (process.argv[2], 'utf8').split (/\r?\n/).filter (Boolean);
const script = load ('original').ctx.PluginParameters;
let failures = 0;
const fail = m => { ++failures; console.log ('FAIL ' + m); };
script.forEach ((p, i) => {
    const parts = (lines[i] || '').split (' | ');
    const name = parts[1], range = /range (\S+)\.\.(\S+)/.exec (lines[i] || ''), def = /default (\S+)/.exec (lines[i] || '');
    const choices = /choices (.*?)(?: \||$)/.exec (lines[i] || '');
    if (name !== p.name) return fail (`control ${i}: "${name}" is not the script's "${p.name}"`);
    const [lo, hi] = p.type === 'menu' ? [0, p.valueStrings.length - 1] : p.type === 'lin' ? [p.minValue, p.maxValue] : [0, 1];
    if (Number (range[1]) !== lo || Number (range[2]) !== hi) fail (`${p.name}: range ${range[1]}..${range[2]}, script ${lo}..${hi}`);
    if (Number (def[1]) !== p.defaultValue) fail (`${p.name}: default ${def[1]}, script ${p.defaultValue}`);
    if (p.type === 'menu' && (! choices || choices[1] !== p.valueStrings.join (';'))) fail (`${p.name}: menu list differs`);
});
const scales = script.find (p => p.name === 'Scale').valueStrings.length;
if (script.length !== 31 || scales !== 28) fail (`${script.length} script controls, ${scales} scales`);
console.log (`parity controls: ${script.length} script controls (names, order, ranges, defaults, menus; ${scales} scales) against ${process.argv[2]}: ${failures} differences`);
process.exit (failures ? 1 : 0);
