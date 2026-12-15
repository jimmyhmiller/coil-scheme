"use strict";
function test(s,i) {
    return [s.charAt(i)==="0","x"===s.charAt(i),s.charAt(i)==="\u03bb",
        s.charAt(i)==="\ud83d",s.charCodeAt(i)===120,48===s.charCodeAt(i),
        s.charCodeAt(i)===0,s.charAt(i)==="",s.charAt(i)==="\ud83d\ude00"];
}
const text="x0\u03bb\ud83d\ude00\x00";
for(const i of [-1,0,1,2,3,4,5,6,0.5,"1",Infinity,undefined,NaN]) console.log(JSON.stringify(test(text,i)));
const saved=String.prototype.charAt;
String.prototype.charAt=function(i){return i===0?0:"x";};
console.log(JSON.stringify(test(text,0)));
console.log(JSON.stringify(test(text,20)));
String.prototype.charAt=saved;
const trace=[];
const obj={
    get charAt(){trace.push("lookup");return function(n){trace.push("call");return n==="0"?"0":"x";};},
    charCodeAt(n){trace.push("code");return n;}
};
console.log(JSON.stringify(test(obj,"0")),trace.join(","));
let count=0;
function next(){return text.charAt(count++)==="x";}
console.log(next(),next(),count);
