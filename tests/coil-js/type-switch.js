const trace = [];
function key(tag) { trace.push(tag); return tag; }
function classify(x) {
  const tag = typeof x;
  switch (tag) {
    case key('undefined'): return key('u');
    case key('object'): trace.push(x === null); break;
    default: return key('other');
    case key('string'): return key('s');
    case key('boolean'): return key('b');
    case key('string'): throw 'duplicate';
  }
  return 'object';
}
const pair=Proxy.revocable(function(){},{});
pair.revoke();
const data = [null, {}, [], undefined, 0, NaN, -0, 1.25, true, false, 1n,
  Symbol(), 'a', 'ab'.slice(1), function(){}, pair.proxy, new Proxy({}, {})];
for (const value of data) {
  trace.length=0;
  console.log(typeof value, classify(value), trace.join(','));
}
function fallthrough(x) {
  switch (x) {
    case 1: case 2: x += 2;
    default: x += 3; break;
    case 4: return x;
  }
  return x;
}
console.log(fallthrough(0), fallthrough(1), fallthrough(2), fallthrough(4));
let x = 12;
try {
  switch (0) {
    case 0: console.log(typeof x); break;
    default: let x = 'hidden'; break;
  }
} catch(e) { console.log(e.name); }
let y=0;
outer: for(let i=0;i<7;i++) {
  switch (i) {
    case 0: continue outer;
    case 3: break outer;
    default: y += i;
  }
}
console.log(x,y,typeof unboundName,eval('typeof String'));

