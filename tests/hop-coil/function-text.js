"use strict";
// Offsets after 🌿 differ in source bytes and UTF-16 code units.
function   original /* preserved */ (x = 0) { return x; }
const expression = function named(a, b) {return a+b};
const next = value => value + 1;
const make = (x) => y => (x+y);
async function /* comment */ later(v) {return v;}
function* steps(){ yield 1; }
async function* more(){yield 2;}
const object = {
    compact(a) {return a;},
    get value() {return 1;},
    set value(x) {this.stored = x;}
};
class Parent {
    static /* outside */ get kind() {return "parent";}
    static async label() { return "class"; }
    ["computed"]() { return 4; }
    *values() { yield 4; }
}
class Child extends Parent { constructor(x){super(); this.x = x;} }
const print = fn => console.log(JSON.stringify(Function.prototype.toString.call(fn)));
const value = Object.getOwnPropertyDescriptor(object,"value");
for(const fn of [original,expression,next,make,make(3),later,steps,more,object.compact,value.get,value.set,
                 Parent,Child,Object.getOwnPropertyDescriptor(Parent,"kind").get,Parent.label,
                 Parent.prototype.computed,Parent.prototype.values,Array.isArray,original.bind(null),
                 new Proxy(original,{})]) print(fn);
Object.defineProperty(original,"name",{get(){throw new Error("must not read name");}});
for(let i=0;i<12;i++) original[i]=i;
print(original);
for(let i=0;i<12;i++) delete original[i];
delete original.length;
print(original);
console.log(original(4), Object.getOwnPropertyNames(original).sort().join());
print(Function("x","y", "return x+y;"));
print(new Function("return function  nested () { return 3; }")());
print(eval("(function dynamic /* eval */ () {return 3;})"));
try { print({}); } catch(e) { console.log(e.name); }
