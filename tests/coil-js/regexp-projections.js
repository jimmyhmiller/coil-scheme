"use strict";
function sizes(regex, string) {
  const match = regex.exec(string);
  if (match === null) return -1;
  const group = match[1] !== void 0 ? match[1].length : 0;
  return match[0].length + group + match.length;
}
function grab(regex, string) {
  const match = regex.exec(string);
  return null === match ? undefined : [match[0], match[1], match.length];
}
function mutate(regex, string) {
  const match = regex.exec(string);
  if (match === null) return;
  match[1] = { length: 6 };
  delete match[0];
  return [match[1].length, match[0], match.input, match.length];
}
function capture(regex, string) {
  const match = regex.exec(string);
  return () => match === null ? null : match[1].length;
}
function aliases(regex, string) {
  const match = regex.exec(string);
  const second = { match };
  second.match[1] = { length: 8 };
  return match[1].length;
}
const proxy = { exec: () => ({get 0() { return "foo"; }, get 1() { return "z"; }, length: 3}) };
for (const input of ["", "x", "x🪐", "x🪐🪐"]) {
  const pattern = /x(🪐+)?/du;
  console.log(sizes(pattern,input), sizes(proxy,input), JSON.stringify(grab(pattern,input)));
  console.log(JSON.stringify(mutate(pattern,input)));
}
console.log(capture(/(b)/,"abc")(), aliases(/(b)/,"abc"));
const withMethod = {exec() { return {key: 23, 1() { return this.key; }}; }};
function readMethod(rule) { const m = rule.exec("a"); return m[1](); }
console.log(readMethod(withMethod));
