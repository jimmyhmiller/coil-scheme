"use strict";
const events=[];
function pair(x,y) {return [x,y];}
function run(x,y) {
    const [a,b]=pair(x,y);
    return a+":"+b;
}
console.log(run(1,2));
const proto=Object.getPrototypeOf([][Symbol.iterator]());
const base=Object.getPrototypeOf(proto);
const next=proto.next,iterator=Array.prototype[Symbol.iterator];
function closing() {events.push("closed");return {};}
base.return=closing;
console.log(run("a","b"),events.join());
delete base.return;
proto.next=function() {events.push("next");return next.call(this);};
const r=run(5,6);
proto.next=next;
console.log(r,events.join());
function install() {
    events.push("install");
    Array.prototype[Symbol.iterator]=function() {
        events.push("override");
        return iterator.call([this[1],this[0]]);
    };
    return 4;
}
function change() {
    const [a,b]=[3,install()];
    return a+":"+b;
}
const reversed=change();
Array.prototype[Symbol.iterator]=iterator;
console.log(reversed,events.join());
function sparse() {const [a,b]=[,4];return a+":"+b;}
Array.prototype[0]="inherited";
const s=sparse();
delete Array.prototype[0];
console.log(s);
function inspect(values) {
    const [first,,last]=values;
    return first+":"+last;
}
console.log(inspect([1,2,3]),inspect([2]),inspect("αβγ"));
console.log(inspect(new Set([4,5,6])));
const hole=[4,,6];
Object.defineProperty(hole,1,{get() {this[2]=8;}});
console.log(inspect(hole));
const override=[1,2,3];
const proto2=Object.create(Array.prototype);
proto2[Symbol.iterator]=function() {return iterator.call([7,8,9]);};
Object.setPrototypeOf(override,proto2);
console.log(inspect(override));
let log="";
const proxy=new Proxy([4,5,6],{get(target,key,receiver) {
    log+=String(key)+",";
    return Reflect.get(target,key,receiver);
}});
console.log(inspect(proxy),log);
base.return=closing;
console.log(inspect([1,2,3]),events.length);
delete base.return;
