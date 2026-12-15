function remove(a, start, count) {
  const taken = a.splice(start, count);
  console.log(taken.length, Object.keys(taken).join(), taken.join('|'), a.length, Object.keys(a).join(), a.join('|'));
}
remove(['a', , 'c', 'd'], -3, 2);
remove(['a', 'b', 'c'], -222, 100);
remove(['a', 'b', 'c'], 1, -1);
remove(['a', 'b', 'c'], 1, undefined);
let a = ['a', 'b', 'c'];
console.log(a.splice(1).join(), a.join());
remove(['x', 'y'], {valueOf() { console.log('start'); return 0; }}, 1);
class Custom extends Array {
  static get [Symbol.species]() { console.log('species'); return Array; }
}
remove(new Custom(2, 3, 4), 1, 1);
try { remove(Object.seal([1,2,3]), 0, 1); } catch (e) { console.log(e.name); }
function order(values, cmp) {
  const result = values.sort(cmp);
  console.log(result === values, Object.keys(values).join(), values.join('|'));
}
order(['z', '🔎', 'A', '𐀀', '\ue000', 'A', '']);
order(['z', 'r', 'c'], (a, b) => a < b ? 1 : -1);
order(['c', , 'z', undefined, 'a']);
order(['z', {toString() { console.log('convert'); return 'a'; }}]);
try { order(Object.freeze(['b', 'a'])); } catch (e) { console.log(e.name); }
a = ['z', 'b', 'a'];
Object.defineProperty(a, 1, {get() { console.log('read'); return 'b'; }, set(v) { console.log('write', v); }});
order(a);
