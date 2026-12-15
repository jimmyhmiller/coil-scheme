function sample(n) {
  // Neither arm of this mutually recursive component is externally reachable.
  function forgotten(n) { return n ? back(n - 1) : "discarded-function-marker"; }
  const back = k => forgotten(k);
  var alsoForgotten = function named() { return back(23); };
  const unused = "discarded-literal-marker";
  let sound = "alive";
  const pair = () => record(n) + sound;
  function record(k) { return k ? pairValue(k-1) : ""; }
  const pairValue = n => n ? record(n-1) : "value ";
  const effect = console.log("side effect", n);
  const read = { get name() { console.log("getter"); } }.name;
  const { tag } = { get tag() { console.log("destructured"); } };
  class StaticEffects { static { console.log("static block"); } }
  return pair();
}
console.log(sample(5));
function capture(initial) {
  let original = () => initial;
  const save = () => original();
  return save;
}
console.log(capture("returned")());
function block(x) {
  if (x) { function annex() { return x; } }
  return typeof annex === "function" && annex();
}
console.log(block(41), block(0));
function* generator(step) {
  function unusedGeneratorLocal() { return "discarded-generator-marker"; }
  const leaf = () => step;
  yield leaf();
  const never = () => unusedGeneratorLocal();
  yield step + 1;
}
console.log(Array.from(generator(17)).join(","));
async function asyncSample() {
  const live = () => "async";
  const dead = () => "discarded-async-marker";
  await 0;
  return live();
}
asyncSample().then(x => console.log(x));
