"use strict";
const log=[];
function visit(items,x) {
    for(let i=0;i<items.length;i++){
        const item=items[i];
        log.push(item.run(x));
    }
}
function edit(item,f){ item.run=f; }
function update(item,k,f){ item[k]=f; }
function during(items,f) {
    const item=items[0];
    log.push(item.run(f()));
}
function entry(prefix) {
    return {tag:prefix, run(x){ return prefix+":"+this.tag+":"+x; }};
}
const a=entry("a"), b=entry("b"), c=entry("c");
const items=[a,b,c];
const first=a.run;
function next(x) { return x+"!"; }
visit(items,1);
visit(items,2);
edit(b,next);
visit(items,3);
update(b,"run",first);
visit(items,4);
during(items,()=>{a.run=next;return "change";});
visit(items,5);
Object.defineProperty(c,"run", {get(){log.push("getter");return first;},configurable:true});
visit(items,6);
delete c.run;
Object.setPrototypeOf(c,{run:next});
visit(items,7);
a.run=next.bind(b);
visit(items,8);
a.run=function(x,y="fallback"){return y;};
visit(items,9);
a.run=function(...args){return args.length;};
visit(items,10);
a.run=function(x){return arguments.length;};
visit(items,11);
a.run=next;
visit(items,12);
Object.freeze(a);
visit(items,13);
console.log(JSON.stringify(log));
