function select(key) {
  return obj => obj[key];
}
const x = select("x"), y = select("y");
const a = {x:1, y:2}, b = {y:3, x:4};
for (const obj of [a,a,b,a,b,b]) console.log(x(obj), y(obj));
a.x = 50;
console.log(x(a));
delete a.x;
Object.setPrototypeOf(a, {x:61});
console.log(x(a));
let seen = 0;
Object.defineProperty(b, "x", {get() { return this.y + ++seen; }});
console.log(x(b), x(b), x(new Proxy(a,{get(t,k){ return 'proxy '+k; }})));
const toKey = select({ [Symbol.toPrimitive]() { ++seen; return seen % 2 ? 'x' : 'y'; } });
console.log(toKey(a), toKey(a), seen);
console.log(select(1)(['no','yes']), select(1)('xy'), select('length')('x'));
const sym = Symbol('p');
console.log(select(sym)({[sym]:42}));
function outer(key) {
  const read = o => o[key];
  return [read, v => arguments[0] = v];
}
const [lookup, change] = outer('x');
console.log(lookup(a));
change('y');
console.log(lookup(a));
