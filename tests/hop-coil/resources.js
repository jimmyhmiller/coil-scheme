"use strict";
const events=[];
function resource(label,fail=false) {
    return {
        label,
        get [Symbol.dispose]() {
            events.push("acquire "+label);
            return function() {
                events.push("release "+this.label);
                if(fail) throw this.label;
            };
        }
    };
}
function early() {
    using a=resource("first"), b=resource("second");
    Object.defineProperty(b,Symbol.dispose,{value(){throw "changed";}});
    return a.label+b.label;
}
events.push(early());
try {
    using a=resource("outer",true);
    using b=resource("inner",true);
    throw undefined;
} catch(e) {
    console.log(e instanceof SuppressedError,e.error,e.suppressed.error,e.suppressed.suppressed);
}
try {
    using x=resource("acquired"), y={};
} catch(e) { events.push(e.name); }
const captures=[];
for(using item of [resource("one"),resource("two"),resource("three")]) {
    captures.push(()=>item.label);
    if(item.label==="one") continue;
    break;
}
console.log(captures.map(f=>f()).join(","));
for(using hold=resource("hold");;) {
    events.push(hold.label);
    break;
}
const stack=new DisposableStack();
stack.adopt("adopted",s=>events.push(s));
stack.defer(()=>events.push("deferred"));
stack.use(resource("moved"));
const moved=stack.move();
console.log(stack.disposed,moved.disposed);
moved[Symbol.dispose]();
moved.dispose();
try {stack.defer(()=>{});} catch(e) {events.push(e.name);}
function* suspended() {
    using r=resource("generator");
    yield r.label;
}
const it=suspended();
events.push(it.next().value);
it.return();
console.log(events.join(","));
events.length=0;
async function main() {
    {
        await using s=new AsyncDisposableStack();
        s.defer(async()=>{ await 0; events.push("defer"); });
        s.use(resource("async fallback"));
        s.adopt(3,async n=>events.push(n));
        await using another={async [Symbol.asyncDispose]() {
            events.push("start"); await 0; events.push("end");
        }};
        events.push("body");
    }
    for(await using x of [resource("next"),null]) events.push(x?.label||"none");
    try {
        await using a=resource("sync failure",true);
        await using b={[Symbol.asyncDispose](){ return Promise.reject("async failure"); }};
        throw "body failure";
    } catch(e) {
        console.log(e instanceof SuppressedError,e.error,e.suppressed.error,e.suppressed.suppressed);
    }
    console.log(events.join(","));
}
main().catch(e=>console.log("unexpected",e));

// Labels target the loop inside the cleanup scope.
{
    const events=[];
    function acquire(n){return {[Symbol.dispose](){ events.push(n); }}}
    let a=0;
    outer: for(using item=acquire("first");a<3;a++) {
        events.push(a);
        if(a<2) continue outer;
        break outer;
    }
    events.push("end");
    again: inner: for(using item=acquire("again");a<5;a++){
        for(let j=0;j<1;j++){events.push(a); continue again;}
    }
    console.log(events.join());
}
