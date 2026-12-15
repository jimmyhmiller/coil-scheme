"use strict";
const log=[];
function items(fail) {
    let n=0;
    const it={
        [Symbol.iterator](){log.push("open "+arguments.length);return this;},
        get next(){
            log.push("get next");
            return function(){
                log.push("next "+(it===this)+" "+arguments.length);
                Object.defineProperty(it,"next",{value(){throw "changed";},configurable:true});
                n++;
                if(fail==="next"&&n===2) throw "next";
                return {
                    get done(){if(fail==="done"&&n===2) throw "done";return n>3;},
                    get value(){if(fail==="value"&&n===2) throw "value";return n;}
                };
            };
        },
        return(){
            log.push("close "+(this===it)+" "+arguments.length);
            if(fail==="close") throw "cleanup";
            if(fail==="primitive") return 1;
            return {};
        }
    };
    return it;
}
function* each(source,mode) {
    for(const x of source) {
        if(mode==="skip"&&x===2) continue;
        yield x;
        if(mode==="break") break;
        if(mode==="return") return x+3;
        if(mode==="throw") throw "body";
    }
    yield "after";
}
function test(mode,fail) {
    log.length=0;
    const g=each(items(fail),mode);
    try {
        log.push(g.next().value);
        if(mode==="cancel") log.push(g.return(17).value);
        else if(mode==="send") g.throw(18);
        else for(let step=g.next();!step.done;step=g.next())log.push(step.value);
    } catch(e){log.push("error "+(e instanceof TypeError?"type":e));}
    console.log(log.join(","));
}
for(const mode of ["skip","break","return","throw","cancel","send"]) test(mode);
for(const fail of ["next","done","value","close","primitive"]) test("",fail);
test("cancel","close");
test("return","primitive");
test("throw","close");
test("send","close");
// The direct resume path must run return methods inside out when an
// inner or outer consumer throws. A failed close preserves the throw.
function* nested(fail) {
    for (const x of items()) {
        for (const y of items("close")) {
            yield x+y;
            if (fail) throw new RangeError("body");
        }
    }
}
for (const fail of [false,true]) {
    log.length=0;
    const g=nested(fail);
    try {
        for(const v of g) {
            log.push(v);
            if (!fail) break;
        }
    } catch(e) {log.push(e instanceof RangeError ? "range" : String(e));}
    console.log(log.join(","),g.next().done);
}
