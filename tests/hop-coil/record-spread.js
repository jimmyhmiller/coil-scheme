"use strict";
// A local record can stay in registers. Copy the old values before
// evaluating any replacement and run duplicate property writes in order.
const log=[];
function track(x) {log.push(x);return x;}
function local(n) {
    let rec={x:1,y:2};
    for(let i=0;i<n;i++) {
        rec=i%2?{...rec,x:track(rec.y),y:rec.x}:{...rec,x:track(rec.x+1),x:rec.x+2};
    }
    return rec.x+":"+rec.y;
}
console.log(local(5),log.join(","));
function throwing() {throw new Error("stop");}
function partial(stop) {
    let pair={a:"left",b:"right"};
    try {pair={...pair,a:"changed",b:stop?throwing():pair.a};}
    catch(e) {log.push(e.message);}
    return [pair.a,pair.b].join(",");
}
console.log(partial(false),partial(true),log.pop());
// Escapes, closure capture, getters, key conversion and shape changes.
function escape(n) {
    let r={x:3,y:6};
    const before=r,read=()=>r;
    for(let i=0;i<n;i++) r={...r,x:r.x+1,y:r.x};
    return [before.x,read().x,r.y,r===before].join();
}
function dynamic(input,key) {
    let r={x:1};
    r={...r,...input,[key]:3};
    return [r.x,r.y,Object.keys(r).join("")].join();
}
console.log(escape(6),dynamic({get x(){log.push("get");return 2;}},
    {toString(){log.push("key");return "y";}}),log.slice(-2).join());
const saved=globalThis.Object;
try {
    globalThis.Object=function(){throw Error("cannot construct");};
    console.log(local(2),({...{a:1}}).a);
    class Fresh {}
    console.log(saved.getPrototypeOf(Fresh.prototype)===saved.prototype);
} finally {globalThis.Object=saved;}
