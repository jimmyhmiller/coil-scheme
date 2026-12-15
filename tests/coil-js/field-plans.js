function Record(text, at) {
  this.text = text;
  this.at = at;
  this.line = 7;
  this.sum = 0;
}
function scan(s, change) {
  const first = s.text.charCodeAt(s.at);
  const second = s.text.charCodeAt(++s.at);
  const third = s.text.charCodeAt(s.at++), fourth = s.text.charCodeAt(s.at - 1);
  s.sum += first + second + third + fourth;
  const previous = s.line++;
  change(s);
  const after = s.text.charCodeAt(s.at + 1);
  s.sum += after;
  return [s.text, s.at, previous, --s.line, s.sum, after].join("|");
}
function empty() {}
const normal = () => new Record("aβ𠮷xx", 0);
console.log(scan(normal(), empty));
console.log(scan(new Record("x", -1), empty));
console.log(scan({ line: 2, text: "wrong order", at: 1, sum: 0 }, empty));
console.log(scan(new Record("hello", "1"), empty));
const events = [];
function install(s) {
  Object.defineProperty(s, "line", {
    get() { events.push("read"); return 41; },
    set(v) { events.push("write:" + v); },
  });
  Object.defineProperty(s, "text", { get() { events.push("source"); return "replacement"; } });
}
console.log(scan(normal(), install), events.join());
function recurse(s) {
  console.log(scan({ line: 1, sum: 2, text: "abcde", at: 1 }, empty));
  console.log(scan(normal(), empty));
  for (let i = 0; i < 70; i++) s[i] = "many";
  delete s.at;
  s.at = 1;
}
console.log(scan(normal(), recurse));
const p = new Proxy(normal(), {
  get(t, k, r) { events.push("get:" + k); return Reflect.get(t, k, r); },
  set(t, k, v, r) { events.push("set:" + k); return Reflect.set(t, k, v, r); },
});
events.length = 0;
console.log(scan(p, empty), events.join());
const f = normal();
Object.defineProperty(f, "line", { value: 8, writable: false });
console.log(scan(f, empty), f.line);
const orig = String.prototype.charCodeAt;
String.prototype.charCodeAt = function(n) { return 200 + n; };
const overridden = scan(normal(), empty);
String.prototype.charCodeAt = orig;
console.log(overridden, scan(normal(), empty));
function mapped(s) {
  const before = s.text.charCodeAt(s.at) + s.line + s.sum;
  arguments[0] = { line: 1, sum: 0, at: 1, text: "changed" };
  return before + s.text.charCodeAt(s.at) + s.line + s.sum;
}
console.log(mapped(normal()));
function rebind(s) {
  const first = s.text.charCodeAt(s.at) + s.line;
  s = { sum: 1, text: "new", at: 0 };
  return first + s.text.charCodeAt(s.at) + s.sum;
}
console.log(rebind(normal()));
function literal(o) {
  const before = o.a + o.b + o.c;
  o.a++;
  o.b = o.c;
  return before + o.a + o.b;
}
console.log(literal({ a: 8, b: 29, c: 3 }), literal({ a: 21, b: 0, c: 7, d: 2 }));
