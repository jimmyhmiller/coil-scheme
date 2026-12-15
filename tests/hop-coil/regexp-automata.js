"use strict";
function test(rx,s) {return rx.test(s);}
function search(rx,s) {return s.search(rx);}
function show(rx,s) {console.log(test(rx,s),search(rx,s),rx.lastIndex);}
const whole=/^([A-Z]+)(\d+)?$/i;
const one=/a/i;
for(const r of [whole,one,/\0/,/[.#]/,/\|/,/^([a-z]+)(a*)$/,/^([a-z]*)a$/,/^(?:a|b*)$/,/(?:x|y)/,/^([\s\S]*)$/,/a/g,/a/y]) {
    for(const v of ["","a","ba","ab","A149","aa","A\u03bb","\ud800","x|",".","\u0000","a#"]) show(r,v);
}
const original=RegExp.prototype.exec;
RegExp.prototype.exec=function(s) { return s==="ok"?{index:11}:null; };
show(whole,"ok");
show(one,"ok");
show(whole,"ab");
show(one,"ab");
RegExp.prototype.exec=original;
show(whole,"ab");
show(one,"ab");
const previous=RegExp.prototype[Symbol.search];
RegExp.prototype[Symbol.search]=function(){return 33;};
show(one,"ab");
RegExp.prototype[Symbol.search]=previous;
let seen=0;
whole.lastIndex={valueOf(){seen++;return 2;}};
console.log(test(whole,"abc"),seen);
whole.lastIndex=0;
one.lastIndex=5;
show(one,"ab");
one.lastIndex=0;
for(let i=0;i<530;i++) new RegExp("^x"+i+"$");
show(whole,"ab");
show(one,"ab");
Object.freeze(whole);
show(whole,"ab");
