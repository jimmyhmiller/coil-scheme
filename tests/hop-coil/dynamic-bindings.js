// Sloppy eval creates function-local bindings when execution reaches it.
// A closure can be created before the binding exists.
let outside=40;
function injected(doEval) {
    const read=()=>outside;
    console.log(read(),typeof later);
    if(doEval) eval("var outside=3; function later(){'use strict'; return this;}");
    console.log(read(),typeof later);
    if(doEval) console.log(later()===undefined, eval("outside+=10"),read());
}
injected(false);
injected(true);
console.log(outside,typeof later);
function local(eval) {
    let original=3;
    return eval("original+2",8);
}
console.log(local(eval),local(function(code,arg){return code+' '+arg+' '+arguments.length;}));
function checkTarget() {
    console.log(eval('new.target')===checkTarget);
}
checkTarget();
new checkTarget();
const obj={method(){return eval('super.value');}};
Object.setPrototypeOf(obj,{value:9});
console.log(obj.method());
let sideEffects=0;
try {eval("super.prop",++sideEffects);} catch(e) {console.log(e.name,sideEffects);}
function lookup(base) {
    let k=1;
    with(base) {
        console.log(eval("k"),eval("let k=21; k;"));
        let m=4;
        with({}) console.log(m);
    }
}
lookup({k:3,m:12});
lookup({k:3,m:12,eval(code){return this.k+' '+code;}});
lookup({k:3,m:12,[Symbol.unscopables]:{eval:true,k:true},eval(){throw 3;}});
function clear(flag) {
    if(flag) eval("var newName = 7");
    console.log(typeof newName==="undefined",delete newName,typeof newName);
}
clear(false);
clear(true);
