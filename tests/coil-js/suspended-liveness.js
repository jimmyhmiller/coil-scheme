function* values(n) {
  yield n;
  class Hidden {
    constructor() { throw Error("never instantiated"); }
    method() { return eval("unused-suspended-method"); }
  }
  class SideEffect { static x = console.log("effect", n); }
  class Retained { read() { return n + 1; } }
  yield* [new Retained().read()];
  return n + 2;
}
const seq = values(20);
console.log(seq.next().value, seq.next().value, seq.next().value);
async function another(n) {
  await null;
  class Unused { method() { return "unused-async-method"; } }
  class Live { static get x() { return n + 1; } }
  return Live.x;
}
another(41).then(x => console.log("async", x));
