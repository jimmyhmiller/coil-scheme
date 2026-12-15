"use strict";
// Invariant numeric bounds, direct calls and independent floating
// accumulators. Reassignments must see exactly the previous values.
const samples=[2,4,7,9,13,14,23,27];
let factor=samples.length/3;
function sample(index) { return samples[index&7]*factor; }
function accumulate(n) {
    let sum=0, prev=-2.5;
    for(let i=0;i<n;i++) {
        const before=sum;
        sum+=sample(i);
        prev=before+prev*0.5;
        sum+=prev;
    }
    return [sum,prev];
}
function twice(n) {
    let sum=0;
    for(let i=0;i<n*2;i++) sum+=sample(i);
    return sum;
}
for(const limit of [0,3,7.5,16.25,33,-0,NaN,-2,"4",true,null]) {
    console.log(accumulate(limit).join(),twice(limit));
}
factor=-0;
console.log(accumulate(5).join(),twice(3));
factor=1.25;
let reads=0;
const count={valueOf(){ reads++; return reads<5?8:0; }};
console.log(accumulate(count).join(),reads);
reads=0;
console.log(twice(count),reads);
Object.defineProperty(samples,2,{get(){factor++;return 19;}});
console.log(accumulate(18).join(),twice(5),factor);
function conditional(data,limit) {
    let total=0;
    for(let i=0;i<=limit;i++) {
        if(data[i]>2) total+=data[i]/3;
    }
    return total;
}
console.log(conditional([1,2,3,4,3,4],5),conditional(new Uint8Array([1,2,3,4]),-0));
// A failed lexical check must fall back before the first body effect.
// An empty loop does not read the binding at all.
function scaled(xs) {
    let sum=0;
    for(let i=0;i<xs.length;i++) sum+=xs[i]*scale;
    return sum;
}
console.log(scaled([]));
try {console.log(scaled([2,3]));}
catch (e) {console.log(e.name);}
let scale=2.5;
console.log(scaled([2,3]));
