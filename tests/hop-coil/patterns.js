"use strict";
function param({}) {return true;}
function test(x) {
    try {let {}=x;console.log("ok");} catch(e) {console.log(e.name);}
    try {const {}=x;} catch(e) {console.log("catch",e.name);}
    try {console.log(param(x));} catch(e) {console.log("param",e.name);}
    try {console.log(({}=x)===x);} catch(e) {console.log("assign",e.name);}
    try {const {a:{}}=x;} catch(e) {console.log("nested",e.name);}
}
test(null);test(undefined);test(35);test(0n);test({a:undefined});test({a:{}});
Object.defineProperty(Number.prototype,"kind",{get(){return typeof this;}});
const {kind}=123;
const {a:[v]}={a:new Set([1,2])};
console.log(kind,v);
