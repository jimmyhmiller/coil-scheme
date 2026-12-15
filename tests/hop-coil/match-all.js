"use strict";
const rx = /(a)(.)?/g;
rx.lastIndex = 1;
const iter = "aab a".matchAll(rx);
rx.lastIndex = 0;
console.log(Object.prototype.toString.call(iter), iter[Symbol.iterator]() === iter);
for (const m of iter) console.log(m.index, m[0], m[1], m[2], m.input);
console.log(iter.next().done, rx.lastIndex, iter.next().done);
for (const reg of [/(?:)/gu, /(?:)/g, ""]) {
    console.log(Array.from("🌞b".matchAll(reg), m => m.index).join());
}
const single = /ab/[Symbol.matchAll]("abab");
console.log(single.next().value.index, single.next().done);
try { "ab".matchAll(/ab/); } catch(e) { console.log(e.name); }
const tag = {toString() { throw Error(); }};
const hook = {[Symbol.matchAll](s) { return [s === tag,this === hook]; }};
console.log(String.prototype.matchAll.call(tag,hook).join());
const log = [];
let clone;
const pattern = {
    get flags() { log.push("flags"); return "gu"; },
    get lastIndex() { log.push("read"); return 0.75; },
    get constructor() {
        log.push("ctor");
        return { [Symbol.species]: function(r, f) {
            log.push([r === pattern, f].join());
            return clone = {
                set lastIndex(n) { log.push("index " + n); this.i=n; },
                get lastIndex() { return this.i; },
                get exec() { log.push("exec"); return function(s) {
                    return this.i === 0 ? {0:"",input:s} : null;
                }; }
            };
        }};
    }
};
const it = RegExp.prototype[Symbol.matchAll].call(pattern, "🌞");
console.log(log.join("|"));
console.log(it.next().value.input, clone.i, it.next().done, it.next().done, log.join("|"));
try { it.next.call({}); } catch (e) { console.log(e.name); }
const custom = { get [Symbol.match]() { log.push("match"); return true; }, source: "xyz", flags:"i" };
console.log(new RegExp(custom).test("XYZ"), log.pop());
const orig = RegExp.prototype[Symbol.match];
RegExp.prototype[Symbol.match] = function(s) { return s+"!"; };
console.log("abc".match("b"), "abc".match(/b/));
RegExp.prototype[Symbol.match] = orig;
