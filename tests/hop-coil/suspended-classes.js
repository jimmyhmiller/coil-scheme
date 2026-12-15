"use strict";
const log=[];
let getName;
class Parent {}
function key(name) {
    return {[Symbol.toPrimitive]() { log.push(name); return name; }};
}
function* define() {
    return class Named extends (yield "heritage") {
        [(getName=()=>Named,key("first"))]() { return Named; }
        get [yield "getter"]() { return this.#x; }
        static [key("second")]=log.push("init");
        #x=3;
        [(yield "method")]() { return this.#x; }
        static has(x) { return #x in x; }
    };
}
const it=define();
console.log(it.next().value,it.next(Parent).value,log.join(","));
try { getName(); } catch (e) { console.log(e.name); }
console.log(it.next(key("get")).value,log.join(","));
const C=it.next("read").value;
const c=new C();
console.log(log.join(","),C.second,c.get,c.read(),C.has(c),c.first()===C,getName()===C);
async function load() {
    class Value {
        static [await Promise.resolve("value")]() { return Value.name; }
        [await Promise.resolve("field")]=5;
    }
    return Value;
}
load().then(v=>console.log(v.value(),new v().field));
