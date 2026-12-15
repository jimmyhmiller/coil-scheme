"use strict";
const prefix="(class Box { #x=123; read(o){return o.#x;} })";
function direct(){return new (eval(prefix));}
function indirect(invoke){return new (invoke(prefix));}
const body="return "+prefix;
function ctor(){return new (Function(body)());}
for(const run of [direct,()=>indirect(eval),ctor]) {
    const a=run(),b=run();
    console.log(a.read(a),b.read(b));
    try {a.read(b);} catch(e) {console.log(e.name);}
}
function captured(arg) {
    let code=`arg * 7`;
    const f=()=>eval(code);
    console.log(f());
    code=17;
    console.log(f());
    code=null;
    console.log(f());
    code="arg * 7";
    console.log(f());
}
captured(9);
const orig=eval;
try {
    globalThis.eval=function(s,v) {return [s,v,arguments.length].join();};
    let source="++n",n=0;
    console.log(eval(source,++n),n);
    source="n = 10";
    console.log(eval(source,++n),n);
} finally {globalThis.eval=orig;}
function early() {
    try {eval(script);} catch(e) {console.log(e.name);}
    const script="40+2";
    return eval(script);
}
console.log(early());
