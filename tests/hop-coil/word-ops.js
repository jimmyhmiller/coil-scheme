"use strict";

function words(x,y) {
    console.log(Math.imul(x,y),x&y,x^y,x<<y,x>>y,x>>>y,x>>>0);
}
var numbers=[0,-0,1,-1,-2,2147483647,2147483648,4294967295,
             -4294967299,9007199254740991,-17.9,1e25,Infinity,NaN,"123",true];
for (var i=0;i<numbers.length;i++) {
    words(numbers[i],-1);
    words(numbers[i],32);
    words(numbers[i],65);
    words(numbers[i],4294967295);
}
function product(x,y) { return Math.imul(x,y); }
var left={valueOf:function(){console.log("left");return 17;}};
var right={valueOf:function(){console.log("right");return -5;}};
console.log(product(left,right),product(-0,1),product("0xff",null));
for (var v of [Symbol("x"), BigInt(43)]) {
    try { console.log(product(v,right)); } catch(e) { console.log(e.name); }
    try { console.log(product(left,v)); } catch(e) { console.log(e.name); }
}
var saved=Math.imul;
Math.imul=function(x,y){return this===Math ? x+y : -1;};
console.log(product(5,3));
Math.imul=saved;
console.log(product(5,3));
