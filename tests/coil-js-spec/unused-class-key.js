// DefineField calls the initializer before CreateDataPropertyOrThrow.
// The receiver's own "prototype" property is non-configurable.
let trace = '';
let caught = false;
try {
  class Unused {
    static { trace += 'block '; }
    static ['prototype'] = (trace += 'init ');
    static [(trace += 'key ', 'ok')] = (trace += 'late ');
  }
} catch (error) {
  caught = error instanceof TypeError;
}
if (!caught || trace !== 'key block init ') throw new Error('class evaluation order: ' + trace);
console.log('pass');
