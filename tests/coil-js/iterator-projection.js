function lengths(x) {
  return [Array.from(x).length, [...x].length, Array.from(x)[0], [...x][0]];
}
for (const s of ["", "abc", "h€", "😀x", "a\ud800b\udc00", "\ud800\udc00", "a".repeat(5000),
                 "prefix😀foo".slice(6), [], [false,,true], new Set([3,5,7])]) {
  console.log(JSON.stringify(lengths(s)));
}
const a = [,2,,4], b = [...a], c = [...b];
b[1] = "hi";
console.log(0 in b, 0 in c, a[1], b[1], c[1], a !== b, b !== c, [...a, 5, ...a].length);
let trace = "";
function source() { trace += "s"; return "xy"; }
const fake = {
  get from() {
    trace += "g";
    return function(x) {
      trace += this === fake ? "c" : "?";
      return {get length() { trace += "l"; return x+"!"; }};
    }
  }
};
console.log(fake.from(source()).length, trace);
const from = Array.from;
Array.from = function(x) { return {length:17,0:x}; };
console.log(Array.from("abc").length, Array.from("xyz")[0]);
Array.from = from;
class Custom extends Array {}
Custom.prototype.build = 12;
console.log(Custom.from("xyz").length, Custom.from("abc")[0]);
let reads = 0;
const measured = [1,2,3];
Object.defineProperty(measured, "2", { get() { ++reads; return 4; } });
console.log(JSON.stringify(lengths(measured)), reads);
const original = String.prototype[Symbol.iterator];
String.prototype[Symbol.iterator] = function* () { yield "only"; };
const changed = lengths("xyz");
String.prototype[Symbol.iterator] = original;
console.log(JSON.stringify(changed));
const proto = Object.getPrototypeOf("abc"[Symbol.iterator]()), next = proto.next;
proto.next = function() { return {done: true}; };
const empty = lengths("unsafe");
proto.next = next;
console.log(JSON.stringify(empty));
const arrayIterator = Array.prototype[Symbol.iterator];
Array.prototype[Symbol.iterator] = function() { return original.call("some"); };
const fromArray = lengths([1]);
Array.prototype[Symbol.iterator] = arrayIterator;
console.log(JSON.stringify(fromArray));
Array.prototype[0] = 34;
const inherited = lengths("");
delete Array.prototype[0];
console.log(JSON.stringify(inherited));
let got = 0;
const iterable = { [Symbol.iterator]() { let i=0; return {
  next() { ++got; if (++i > 1) throw new RangeError("after first"); return {value: 1, done: false}; }
}; }};
try { console.log([...iterable][0]); } catch(e) { console.log(e.message, got); }
try { console.log(Array.from(iterable)[0]); } catch(e) { console.log(e.message, got); }
const old = Array.from;
console.log(Array.from((Array.from = () => [1], "123")).length);
Array.from = old;
