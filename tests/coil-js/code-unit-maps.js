function escape(s, out) {
  for (let i = 0; i < s.length; i++) {
    const unit = s[i];
    out += unit === "<" ? "&lt;" : unit === ">" ? "&gt;" : unit === "&" ? "&amp;" : unit;
  }
  return out;
}
function mask(s) {
  let out = "";
  for (let i = 1; i < s.length; ++i)
    out = out + (s[i] !== "a" && "π" != s[i] ? "_" : s[i]);
  return out;
}
function alternate(s) {
  let out = "/";
  for (let i = 0; i < s.length; i += 1) {
    let ch = s[i];
    out += !(ch == "\u0000" || ch === "\x62") ? "q" == ch ? "r" : ch : "";
  }
  return out;
}
for (const input of ["", "z", "πa<b\u0000qπ", "😀&>", "\ud800>\udc00", "\u0000", "a".repeat(400)]) {
  console.log(JSON.stringify(escape(input, "-")), JSON.stringify(mask(input)), JSON.stringify(alternate(input)));
}
console.log(escape("<<", 1), mask(null ?? ""), escape(["<", "x", ">"], ":"));
const calls = [];
const spy = new Proxy({ length: 2, 0: ">", 1: "&" }, {
  get(t, k) { calls.push(String(k)); return t[k]; }
});
console.log(escape(spy, "prefix:"), calls.join());
function aliases(out) {
  for (let i = 1; i < out.length; i++) out += out[i] === "a" ? "" : "a";
  return out;
}
console.log(aliases("0xaa"));
function shadow(s) {
  let out = "";
  for (let i = 0; i < s.length; i++) {
    const s = s[i];
    out += s;
  }
  return out;
}
try { shadow("abc"); } catch (e) { console.log(e.name); }
function bad(s) {
  for (let i = 0; i < s.length; i++) out += s[i];
  let out = 1;
  return out;
}
try { bad("x"); } catch (e) { console.log(e.name); }
console.log(bad(""));
