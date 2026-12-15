"use strict";
function recurrence(a,b,x,y,n) {
    let i=0;
    while (i<n&&x*x+y*y<100) {
        const prev=x;
        x=a*x-y;
        y=b*y+prev;
        i++;
    }
    return [x,y,i,1/x,1/y].join();
}
function decay(x,scale,n) {
    for (let i=0;i<n;i++) x=x*scale+1;
    return x;
}
function ratio(x,q,n) {
    while(n>0) {
        x=x/q;
        --n;
    }
    return [x,1/x,n].join();
}
const calls=[];
for (const x of [0,-0,1,4,1.125,-2.4,NaN,Infinity,-Infinity,1e300,1e-311,"1",null,
                 {valueOf(){calls.push("x");return 1;}}]) {
    for (const n of [-1,0,1,7,13.5]) {
        console.log(recurrence(-1,0.75,x,0,n),String(decay(x,-1.25,n)),ratio(x,0,n),ratio(x,-2,n));
    }
}
console.log(calls.join());
try {decay(2n,1n,2);} catch(e) {console.log(e.name);}
const side=[];
let total=0;
function invoke(x) {
    let i=0;
    while(i<3) {
        total=x*total+1;
        i++;
    }
}
invoke({valueOf(){side.push(total);return 2;}});
console.log(total,side.join());
