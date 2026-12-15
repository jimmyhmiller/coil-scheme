// An empty literal can fold the "has first unit" guard at compile time.
console.log(/^/.test(""), /a/.test(""), /./.test(""));
console.log(/^[a-z]+$/.test(""), /[^a]/.test(""), /(?:)/.test(""));
console.log(/a/.exec(""), /^/.exec("")[0], "".search(/a/));
console.log("x".search(/^/), /ä/.test("ä"), /^.$/u.test("😀"));
function run(re) {
  const result = re.test("") ? "hit" : "miss";
  const matched = re.exec("");
  return [result, matched === null ? "empty" : matched[0], re.lastIndex].join(",");
}
for (const re of [/^/, /x/, /a?/, /ab/g, /$/y, /^$/m]) console.log(run(re));
const custom = /unused/;
custom.exec = s => { console.log("custom", s.length); return []; };
console.log(run(custom));
function conditional(x) {
  try { const ok = /foo/.exec(x)?.[0] === "foo"; /^/.test(""); return ok; }
  catch { return false; }
}
console.log(conditional("foo"), conditional("bar"));
