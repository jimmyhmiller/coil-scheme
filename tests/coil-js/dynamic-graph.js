import * as counter from "./fixtures/shared-counter.mjs";

function load(name) {
  return import("./fixtures/" + name + ".mjs");
}
async function run() {
  counter.increment();
  const [a, b] = await Promise.all([load("live-reader"), load("./live-reader")]);
  console.log(a === b, a.shared === counter, a.read(), a.value);
  b.increment();
  console.log(counter.value, a.value, a.read());
  const c = await a.nested();
  const d = await load("counter-consumer");
  console.log(c === d, c.start, c.end, b.read());
  for (const name of ["bad-syntax", "bad-link", "transitive"]) {
    try { await load(name); }
    catch (e) { console.log(name, e instanceof SyntaxError); }
  }
  console.log((await load("shared-counter")) === counter);
}
run();
