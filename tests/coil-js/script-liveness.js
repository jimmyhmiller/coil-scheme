function dormantA(n) {
  return n ? dormantB(n - 1) : "discarded-script-marker";
}
const dormantB = n => dormantA(n);
var quiet = function() { return dormantB(0); };
let noReads = 'unused primitive initializer';
const effect = { get p() { console.log('kept getter'); } }.p;
function read() { return live(3); }
function twice(x) { return 2 * x; }
const live = x => twice(x) + 1;
let overwritten = () => 11;
overwritten = () => 31;
console.log(read(), overwritten());
function text() {
  const local = "retained-by-source-only";
  return live(1);
}
console.log(text.toString().includes("retained-by-source-" + "only"), text());
