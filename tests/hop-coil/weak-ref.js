"use strict";
const local=Symbol("local"),other=Symbol("local"),target={};
const index=new WeakMap([[local,4],[target,8]]);
const refs=[new WeakRef(local),new WeakRef(other),new WeakRef(target),new WeakRef(Symbol.iterator)];
const object={[local]:"key"};
console.log(object[refs[0].deref()],object[refs[1].deref()],index.get(refs[2].deref()));
console.log(index.get(local),Symbol.keyFor(local),refs[3].deref()===Symbol.iterator);
const kept=new WeakRef({value:57});
for(let i=0;i<30;i++) new WeakRef({i});
Promise.resolve().then(()=>console.log(kept.deref().value,kept.deref()===kept.deref()));
for(const key of [undefined,null,32,"string",true,0n,Symbol.for("a")]) {
    try {new WeakRef(key);} catch(e) {console.log(e.name);}
}
try {WeakRef.prototype.deref.call({});} catch(e) {console.log(e.name);}
