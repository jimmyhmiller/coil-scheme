// Preserve abrupt completions crossing a protected thunk. A return
// entirely outside its try/catch can stay lexical.
const seen = [];
function plain(x) {
  if (x < 0) return 'early';
  try {
    if (!x) throw x;
    x = (function inner(v) { return v * v; })(x);
  } catch (e) {
    x = 31;
  } finally {
    seen.push(x);
  }
  return x;
}
function paths(x) {
  try {
    if (x & 1) return x + 10;
    throw x + 20;
  } catch (e) {
    return -e;
  } finally {
    if (x & 2) return 'replace';
    seen.push(x + 30);
  }
}
function jumps() {
  outer: for (let i = 0; i < 5; i++) {
    try {
      for (let j = 0; j < 4; j++) {
        if (j === i) continue outer;
        if (j === 2) break outer;
        seen.push(10 * i + j);
      }
    } finally {
      seen.push('end' + i);
    }
  }
  return 27;
}
function nested(x) {
  try {
    try { if (x) throw 'x'; }
    finally { seen.push('inner'); }
    return 42;
  } catch (v) { return v; }
  finally { seen.push('outer'); }
}
for (let i = -1; i < 5; i++) console.log(plain(i), paths(i));
console.log(jumps(), nested(false), nested(true), JSON.stringify(seen));
