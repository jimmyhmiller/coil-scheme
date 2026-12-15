"use strict";
const values=[0,-0,1,1.25,-2.5,9.95,9.995,1.005,0.00000099999999,0.00001,
    0.5,99.5,9.99e-12,1e20,1e21,1e22,Number.MIN_VALUE,Number.MAX_VALUE,NaN,Infinity,-Infinity];
for (const n of values) {
    console.log(n.toPrecision(),n.toExponential());
    for (const d of [0,1,2,16,30,100])
        console.log(n.toFixed(d),n.toPrecision(d||1),n.toExponential(d));
}
function check(f) {
    try {console.log(f());} catch(e) {console.log(e.name);}
}
check(()=>NaN.toPrecision(0));
check(()=>Infinity.toFixed(101));
check(()=>Infinity.toExponential(101));
check(()=>Number.prototype.toPrecision.call("3",2));
check(()=>(1).toPrecision(0));
check(()=>(1).toExponential(-1));
check(()=>(10).toExponential({valueOf(){return 2.5;}}));
class N extends Number {}
const boxed=new N(8.125);
console.log(boxed.toPrecision(3),boxed.toExponential(2),boxed.toFixed(2));
