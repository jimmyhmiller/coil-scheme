'use strict';
function values(offset) {
  const closures = [];
  for (let i = 0; i < 320; i++) {
    const source = '() => [' + i + ' + offset, "s' + i + '", ' + i + 'n, /x' + i + '/g]';
    closures.push(eval(source));
  }
  return closures;
}
const first = values(3);
const second = values(10);
for (const [list, n] of [[first, 3], [second, 10]]) {
  for (let i = 0; i < list.length; i++) {
    const [number, text, big, rx] = list[i]();
    if (number !== i + n || text !== 's'+i || big !== BigInt(i) ||
        rx.source !== 'x'+i || !rx.global ||
        !list[i].toString().includes('/x'+i+'/g')) throw Error('wrong data at '+i);
    rx.lastIndex = 8;
    if (list[i]()[3].lastIndex !== 0) throw Error('shared identity');
  }
}
const orig = globalThis.RegExp;
globalThis.RegExp = function() { throw Error('literal called global constructor'); };
try {
  for (const pattern of ['x', 'λ', '\ud800', '\udfff', '𝌆', '\\ud800']) {
    const literal = (0,eval)('/' + pattern + '/g');
    if (!(literal instanceof orig) || literal.source !== pattern) throw Error('wrong source');
  }
} finally {
  globalThis.RegExp = orig;
}
const bodies = ['return 1234;', 'return 8765;', 'return "a";', 'return "λ";'];
for (const body of bodies) console.log(new Function(body)());
console.log('ok', first.length, second.length);
