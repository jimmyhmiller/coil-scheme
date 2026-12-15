"use strict";
function floorValue(n) {return Math.floor(n);}
for(const n of [0,-0,1,-1,1.8,-1.8,0.25,-0.25,Number.MIN_VALUE,-Number.MIN_VALUE,
                2**52-0.5,-(2**52-0.5),2**53,-(2**53),Number.MAX_VALUE,-Number.MAX_VALUE,
                NaN,Infinity,-Infinity,"-0.3",{valueOf(){return 7.6;}}]) {
    const result=floorValue(n);
    console.log(result,Object.is(result,-0));
}
const floor=Math.floor;
Math.floor=x=>x;
console.log(floorValue(-1.7));
Math.floor=floor;
function change() {
    let value="first";
    const object={get exec() {
        value="second";
        return x=>x;
    }};
    return object.exec(value);
}
function read(x) {
    let arg="zero";
    arg="one";
    const result=x.exec(arg);
    arg="two";
    return result;
}
console.log(change(),read({get exec(){return value=>value.toUpperCase();}}));
