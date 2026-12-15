"use strict";
const trace=[];
function make(kind) {
    let i=0;
    const it={
        [Symbol.asyncIterator](){trace.push("open");return this;},
        get next(){trace.push("get next");return function(){
            trace.push(this===it,arguments.length);
            if(kind==="next") return Promise.reject("advance");
            if(i===3) return {done:true};
            if(kind==="value") return {get value(){throw "value";}};
            return Promise.resolve({value:Promise.resolve(++i)});
        };},
        return(){
            trace.push("close",this===it,arguments.length);
            if(kind==="bad") return Promise.reject("failed");
            if(kind==="primitive") return 3;
            return {then(resolve){trace.push("cleanup");resolve({done:true});}};
        }
    };
    return it;
}
async function visit(kind) {
    for await (const x of make(kind)) {
        trace.push(x instanceof Promise,await x);
        if(kind==="throw"||kind==="bad") throw "body";
        if(kind==="break"||kind==="primitive") break;
        if(kind==="return") return 42;
    }
    return 88;
}
async function* generate() {
    try {for await(const item of [Promise.resolve(4),6,8]) {if(item===6) continue; yield item+1;}}
    finally {trace.push("finally");}
}
async function run() {
    for(const kind of ["normal","next","return","value","break","throw","bad","primitive"]) {
        trace.length=0;
        try {const v=await visit(kind);trace.push(v);}
        catch(e){trace.push(e instanceof TypeError?"type":e);}
        console.log(kind,trace.join(","));
    }
    trace.length=0;
    for await (const n of generate()) trace.push(n);
    console.log(trace.join(","));
}
run();
