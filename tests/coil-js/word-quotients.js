// Integer division followed by a word operation. Exercise the fast
// path, conversion fallback and the abrupt completions of both stages.
function words(a,b) {
  return [a/b|0, a/b>>>0, ~~(a/b), a/b^0xaaaaaaaa, 24 & a/b,
          1 << a/b, a/b >> 9, a/b | b/a, (a/b) & (b/a)];
}
for (let [a,b] of [[15,2],[-8,3],[7,-3],[-1,-2],[0,-5],[-0,2],
    [123,0],[1,-0],[2.2,.3],[Infinity,Infinity],[NaN,1],
    [9007199254740991,1],[9007199254740991,-3],
    [-9007199254740991,7],[0x8000000000000,0x4000000000001],
    ["10", "3"],[null,undefined],[true, false]]) {
  console.log(JSON.stringify(words(a,b)));
}
console.log(String(17n/3n|2n), String(~(16n/2n)), String(3n<<(4n/2n)));
const trace=[];
function term(k, v) {
  trace.push(k);
  return {valueOf(){ trace.push(k + "*"); return v; }};
}
function mix(x) {
  return term(1, x) / term(2, 3) | term(3, 8) / term(4, 4);
}
console.log(mix(17), trace.join());
trace.length = 0;
try { mix(Symbol()); } catch (e) { console.log(e.name, trace.join()); }
for (const f of [() => 1n/0n|0, () => 1n/1n|0, () => 2/1n^3, () => ~(3/1n)]) {
  try { f(); } catch (e) { console.log(e.name); }
}
