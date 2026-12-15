"use strict";
function check(s,rx) {
    const parts=s.split(rx);
    const all=s.match(rx);
    console.log(JSON.stringify([parts,all,all&&all.index,rx.lastIndex,s.split(rx,3),s.split(rx,-1)]));
}
for(const s of ["","β", "x-ß--y","x0123456789.","😀ab😀","01234.".repeat(30)]) {
    check(s,/(-)|([.])/g);
    check(s,/(?:)/gu);
    check(s,/x(y)?(?=.)/);
    check(s,/(.)/y);
    console.log(JSON.stringify([s.split(),s.split("",0),s.split(""),s.split("--",undefined),s.split(".",3)]));
}
const sep=/(.)/;
const before=Object.getOwnPropertyDescriptor(RegExp,Symbol.species);
let lookups=0;
Object.defineProperty(RegExp,Symbol.species,{configurable:true,get(){lookups++;return RegExp;}});
check("a-b",sep);
Object.defineProperty(RegExp,Symbol.species,before);
console.log(lookups);
const hook=RegExp.prototype[Symbol.match];
RegExp.prototype[Symbol.match]=function(s){return [s+this.source];};
check("a-b",sep);
RegExp.prototype[Symbol.match]=hook;
const rx=/x/g;
rx.lastIndex=7;
console.log("abc".match(rx),rx.lastIndex);
// Each evaluation produces an independent object, even at the same site.
const literals=[];
for(let i=0;i<3;i++) {
    const literal=/x/g;
    console.log(literal.lastIndex,literal.extra,literal===literals[0]);
    literal.lastIndex=3;
    literal.extra=i;
    literals.push(literal);
}
function build() { return /y/iy; }
const first=build();
first.lastIndex=1;
console.log(first===build(),build().lastIndex);
const stored=[];
const test=RegExp.prototype.test;
RegExp.prototype.test=function(s){stored.push(this);return test.call(this,s);};
for(const value of ["ab","bc","cd"]) console.log(/b/.test(value));
RegExp.prototype.test=test;
console.log(stored[0]===stored[1],stored[1]===stored[2]);
