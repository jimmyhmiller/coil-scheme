"use strict";
console.log([1,2,3].at(-1),[1].at(-2),Array.prototype.at.call("ABC",1));
console.log(new Array(4).fill(5).fill(3,-3,-1).join());
var a={length:4};
console.log(Array.prototype.fill.call(a,2,1,3)===a,a[0],a[1],a[2],a[3]);
var o={get a(){ delete this.b; Object.defineProperty(this,"c",{enumerable:true});return 5;},b:1};
Object.defineProperty(o,"c",{value:4,configurable:true});
console.log(JSON.stringify(Object.entries(o)),Object.values(o).join(),Object.values("xyz").join());
console.log(JSON.stringify([1,,3].flatMap(function(x,i,src){return [this.v,,[x,i,src.length]];},{v:2})));
console.log("x".padStart(6,"ab"),"0".padEnd(4,""),"ABC".padEnd(7,"123"));
var filler={toString(){console.log("coerce filler");return "<>";}};
console.log("long".padStart(0,filler),"z".padEnd(5,filler));
for (const s of ["","exaMPLE","éßKİ","ΟΣ","🙂"]) {
    console.log(s.toUpperCase(),s.toLowerCase(),s.padStart(5),s.padEnd(9,"ab"));
    for (const pos of [undefined,-2,0,1,10,NaN,Infinity]) {
        console.log(s.startsWith("e",pos),s.endsWith("E",pos),
            s.lastIndexOf("",pos),s.lastIndexOf("L",pos));
    }
    // Padding can truncate a pair between its UTF-16 code units.
    console.log(s.padStart(s.length+3,"🙂").charCodeAt(2));
}
console.log("".padEnd(400,"ab").length,"x".padStart(3,"12345"));
const order=[];
const p={valueOf(){order.push("length");return 4;}};
const fill={toString(){order.push("fill");return "ab";}};
console.log("z".padStart(p,fill),order.join());
const originalCase=String.prototype.toUpperCase;
function convert(value){return value.toUpperCase();}
console.log(convert("hello"));
String.prototype.toUpperCase=function(){return "changed";};
console.log(convert("hello"));
String.prototype.toUpperCase=originalCase;
console.log(convert({toUpperCase(){return 42;}}),convert("hello"));
try { "a".startsWith(/a/); } catch(e) { console.log(e.name); }
function halve(n){return Math.floor(n / 2);}
console.log(halve(-3), halve(3.75), halve(-0), halve("21"));
var floor=Math.floor;
Math.floor=function(x){return x;};
console.log(halve(9));
Math.floor=floor;
console.log([[1,2],[3,4]].map(([k,v])=>k+v).join());
var f=([a,,b],c)=>a+":"+b+":"+c;
console.log(f(new Set([7,8,9]),12));
