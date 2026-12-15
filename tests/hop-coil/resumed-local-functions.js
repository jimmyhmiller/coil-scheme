function* makeModule() {
  function build(n) { return n ? build(n-1)+1 : 0; }
  function get() { return size * 2; }
  yield { get };
  const size = build(21);
  yield get();
}
const first = makeModule();
const second = makeModule();
const { get } = first.next().value;
second.next();
try { get(); } catch (error) { console.log(error.name); }
console.log(first.next().value,get(),second.next().value);
const before = process.exit;
process.exit = n => console.log('exit',n);
process.exit(7);
process.exit = before;

function* exportedBindings(n) {
  yield () => make;
  class Result { constructor(x) { this.value = x; } }
  const size = n;
  function make() { return new Result(size * 2); }
  return make;
}
const instance = exportedBindings(10);
const getter = instance.next().value;
const make = instance.next().value;
console.log(getter() === make, make().value);
