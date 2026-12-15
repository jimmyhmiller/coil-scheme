"use strict";
function size(values) { return Array.from(values).length; }
const seen=[];
function Target(n) {
    seen.push(arguments.length,n);
}
const a=Array.from.call(Target,[1,2,3],function(x,i){return this.n+x+i;},{n:4});
const b=Array.from.call(Target,{1:"ok",length:2});
const c=Array.of.call(Target,3,2,1);
console.log(seen.join(),a[1],a.length,b[1],b.length,c[2],c.length);
const sparse=[1,,3];
console.log(Object.keys(Array.from(sparse)).join(),size(sparse),size("🙂ABC"),size(new Set(["x", "x"])));
const orig=Array.from;
Array.from=function(x) {seen.push(x);return {length:19};};
console.log(size("x"),seen.join());
Array.from=orig;
const iter=String.prototype[Symbol.iterator];
String.prototype[Symbol.iterator]=function() { return [2,3][Symbol.iterator](); };
console.log(size("abc"));
String.prototype[Symbol.iterator]=iter;
function stream() {
    let i=0;
    return {
        get [Symbol.iterator]() {
            seen.push("method");
            return function() { seen.push("called");return this; };
        },
        next() {seen.push("next"); return {done:i===2,value:i++};},
        return() {seen.push("return");throw new Error("close");}
    };
}
function fail() { throw new Error("mapper"); }
function run(fn) {
    seen.length=0;
    try {console.log(fn(stream()));} catch(e) {console.log(e.name,e.message==="mapper");}
    console.log(seen.join());
}
run(size);
run(s=>Array.from(s,fail));
run(s=>new Map(s));
run(s=>Array.from.call(function(){return Object.freeze({});},s));
run(s=>Array.from.call(function(){throw new Error("ctor");},s));
console.log([].concat([1,2]).join(),[1].concat([2]).join(),[].concat().length);
