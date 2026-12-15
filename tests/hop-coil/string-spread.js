"use strict";
function parts(s) { return [...s]; }
function report(s) {
  const list=parts(s);
  console.log(list.length, list.map(x=>x.length+"-"+x.charCodeAt(0)).join(","));
}
report(""); report("abc"); report("😀a🌍"); report("x\udc00\ud800y"); report("ΩÀβ");
const original=String.prototype[Symbol.iterator];
let at=0;
String.prototype[Symbol.iterator]=function() {
  return {next(){ return at++===0 ? {value:"changed",done:false} : {done:true}; }};
};
report("abc"); console.log(at);
String.prototype[Symbol.iterator]=original;
report("abc");
const proto=Object.getPrototypeOf(original.call("abc")), next=proto.next;
proto.next=function(){return {done:true};};
report("abc");
proto.next=next;
report("abc");
function width(source) { return [...source].length; }
function first(source) { return [...source][0]; }
for(const value of ["","a", "a\ud800","abc\udc00d","🌍z","Àé","a🌍za",[],[true,false], [1,,3]]) {
  const f=first(value);
  console.log(width(value),typeof f,typeof f==="string"?f.length:f);
}
let probes=0;
function once() { probes++; return "b"; }
console.log([...once()].length,[...once()][0],probes);
String.prototype[Symbol.iterator]=function() { return original.call("xy"); };
console.log(width("abc"),first("abc"));
String.prototype[Symbol.iterator]=original;
proto.next=function(){return {done:true};};
console.log(width("abc"),first("abc"));
proto.next=next;
const desc={get(){probes++;return 1;},configurable:true};
const array=[1,2,3];
Object.defineProperty(array,"1",desc);
console.log(width(array),probes);
Object.defineProperty(Array.prototype,"0",desc);
const empty=first("");
delete Array.prototype[0];
console.log(empty,probes);
