"use strict";
function samples(a, b) {
    for (let i = 0; i < a.length; ++i) {
        a[i] = Math.sin(i / 97);
        b[i] = Math.cos(i / 13) + Math.atan(i / 7);
    }
}
const a = new Float64Array(13), b = new Float64Array(13);
samples(a, b);
function report() {
    console.log(Array.from(a, x=>x.toFixed(8)).join(), Array.from(b, x=>x.toFixed(8)).join());
}
report();
const sin = Math.sin;
let calls = 0;
Math.sin = x=>x + ++calls;
samples(a, b);
report();
Object.defineProperty(Math, "sin", {configurable:true,get(){ ++calls; return x=>x-calls; }});
samples(a, b);
report();
Object.defineProperty(Math, "sin", {configurable:true, value:sin, writable:true});
console.log(calls);
const order = [];
const cos = Math.cos;
Object.defineProperty(Math, "cos", {
    configurable: true,
    get() { order.push("get"); return function(x){order.push(this===Math);return x;}; }
});
function arg() {
    order.push("arg");
    Object.defineProperty(Math, "cos", {configurable:true, writable:true, value:cos});
    return 9;
}
console.log(Math.cos(arg()),order.join());
const x = {valueOf(){order.push("value"); return 0;}};
console.log(Math.hypot(NaN,Infinity,x),Math.hypot(3,4,12),order.join());
console.log(Math.pow(1,NaN), 1**NaN, (-1)**Infinity, Math.pow(NaN,0));
console.log(Math.atan2(-0,-0),1/Math.sign(-0),1/Math.f16round(-1e-300),Math.clz32(-1),Math.clz32(0));
console.log(Math.log2(8),Math.log10(100),Math.log1p(0),Math.sinh(0),Math.cosh(0),Math.atanh(-1),Math.cbrt(-8).toFixed(3));
console.log(Math.E,Math.LN2,Math.LOG2E,Math.LOG10E,Math.LN10,Math.SQRT2,Math.SQRT1_2);
for (let i=0;i<100;i++) {
    const r=Math.random();
    if (!(r>=0&&r<1)) throw new Error("Math.random outside range");
}
for(let i=-10;i<=10;i++) {
    const x=i/10;
    console.log(1/Math.ceil(x),1/-Math.floor(-x),1/-Math.round(x),1/-Math.abs(x));
}
