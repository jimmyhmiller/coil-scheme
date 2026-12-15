"use strict";
function operations(a,b) {
    const product = a * b;
    const mod = a % b;
    console.log(product, mod, Object.is(product, -0), Object.is(mod, -0));
}
for (const x of [0,-0,1,-1,67108863,67108864,-67108864,-67108865,0x1fffffffffffff,-0x1fffffffffffff]) {
    for (const y of [-2,-1,-0,0,2,67108863,67108864,-67108864,-67108865]) {
        operations(x,y);
    }
}
const calls = [];
operations({valueOf(){calls.push("a");return -6;}},{valueOf(){calls.push("b");return 3;}});
console.log(calls.join());
