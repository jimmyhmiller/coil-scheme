"use strict";
const log=[];
function source(name,fail) {
    const seq={};
    seq[Symbol.iterator]=function() {
        let n=0;
        const iter={
            next:function() {
                log.push("next "+name);
                if(fail==="next"&&n>0) throw "next";
                const result={done:n===3,value:++n};
                if(n===2&&(fail==="done"||fail==="value"))
                    Object.defineProperty(result,fail,{get:function(){ throw fail; }});
                return result;
            },
            return:function() {
                log.push("close "+name);
                if(fail==="return") throw "cleanup";
                if(fail==="primitive") return 7;
                return {};
            }
        };
        return iter;
    };
    return seq;
}
function nested(fail) {
    for(const outer of source("outer")) {
        try {
            for(const inner of source("inner",fail)) {
                if(fail==="body"||fail==="primitive") throw "body throw";
                if(fail==="caught") {
                    try { throw inner; } catch(v) { log.push(v); }
                    continue;
                }
                if(fail==="return"||!fail) return inner;
                if(fail==="break") break;
            }
        } finally { log.push("finally"); }
        if(outer===2) return outer;
    }
}
for(const action of ["","next","done","value","body","return","break","primitive","caught"]) {
    log.length=0;
    try { console.log("result",nested(action)); } catch(e) {console.log("error",e);}
    console.log(log.join(","));
}
function nestedArrays(list) {
    for(const item of list) {
        for(const part of item) {
            if(part===3) return part;
        }
    }
}
const proto=Object.getPrototypeOf([1].values());
const saved=proto.return;
proto.return=function() {
    const step=this.next();
    log.push("array "+step.value);
    return {};
};
log.length=0;
console.log(nestedArrays([[1,2],[3,4],[5]]),log.join(","));
const sparse=[0,1,2];
Object.defineProperty(sparse,"1",{get:function() {throw "index";}});
log.length=0;
try { for(const item of sparse) log.push(item); } catch(e) { log.push(e); }
console.log(log.join(","));
if(saved===undefined) delete proto.return;
else proto.return=saved;
const fns=[];
for(const item of [1,2,3]) fns.push(()=>item);
console.log(fns[0](),fns[1](),fns[2]());

// A catch body is outside its protected extent. A return from it must
// close exactly the loops that the corresponding lexical exit crosses.
function caughtExit(arg) {
    for(const v of source("a")) {
        for(const w of source("b")) {
            try {throw arg;} catch(x) { return [v,w,x]; }
        }
    }
}
for(const value of [null,false,undefined,0,"ok"]) {
    log.length=0;
    console.log(JSON.stringify(caughtExit(value)),log.join(","));
}
function closeFailure(value) {
    for(const a of source("a")) {
        for(const b of source("b",value)) return [a,b];
    }
}
for(const arg of ["return","primitive"]) {
    log.length=0;
    try { closeFailure(arg); } catch(e) { console.log(e.name||e,log.join(",")); }
}
function protectedLoop() {
    for(const item of source("outer")) {
        try {
            for(const v of source("middle","return")) {
                for(const part of source("inner")) return 5;
            }
        } catch(e) {log.push(e);}
        break;
    }
}
log.length=0;
protectedLoop();
console.log(log.join(","));
