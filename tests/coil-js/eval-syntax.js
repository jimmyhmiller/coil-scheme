// A failed literal translation is conditional on the callee's identity.
// It must not throw while the script is initialized or before arguments.
const log = [];
function fail() { throw new Error('argument'); }
function check(f) {
  try { f(); } catch (e) { log.push(e.name + ' ' + e.message); }
}
check(() => eval("import 'nonexistent';", log.push(1)));
check(() => eval("import.meta.url"));
check(() => eval("export const n=0"));
check(() => eval("import 'other';", fail()));
function shadow(eval) { return eval("import 'other';", 42); }
log.push(shadow((...values) => values.join('|')));
log.push(eval("1 + 2 + 3;"));
console.log(log.join('\n'));
