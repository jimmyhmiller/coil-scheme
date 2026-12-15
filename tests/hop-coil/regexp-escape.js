"use strict";
for(const part of ["", "a1z", "13", "_x", "^$\\.*+?()[]{}|/", ",-=<>#&!%:;@~'`\"",
                   "\t\n\v\f\r", " \xa0\u2009\u2028\u2029\ufeff", "\ud800\ud83d\ude42\udc00",
                   "\x00\b\x1f", "éσ", "🌿/"]) {
    const escaped = RegExp.escape(part);
    console.log(JSON.stringify(escaped), new RegExp("^" + escaped + "$", "u").test(part));
}
console.log(RegExp.escape.length, RegExp.escape.name, JSON.stringify(Object.keys(RegExp)));
let conversions = 0;
for(const value of [1, null, undefined, new String("x"), {toString(){ ++conversions; return "abc"; }}]) {
    try { RegExp.escape(value); } catch(e) { console.log(e.name); }
}
console.log(conversions);
for(const line of ["\n", "\r", "\u2028", "\u2029"]) {
    console.log(new RegExp("\\"+line).source, new RegExp("[\\"+line+"]").source);
}
