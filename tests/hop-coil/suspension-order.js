"use strict";
const history=[];
let current;
function before(x) {history.push(x); return x;}
function* test() {
    let receiver={
        id:"first",count:8,
        get method() {
            history.push("get");
            return function(a,b,c) { history.push(this.id,a,b,c); return this.id; };
        }
    };
    current=receiver;
    let result=current.method(before(3),yield 4,before(5));
    history.push(result);
    current.count+=yield "delta";
    history.push(receiver.count,current.count);
    const sum=current.count+(yield "add");
    const prop=current[yield "key"];
    const seq=(before(2),yield 6);
    const list=[before(1),yield 2,before(3)];
    return [sum,prop,seq,list];
}
const it=test();
let step=it.next();
console.log(step.value,history.join());
const first=current;
current={id:"second",count:12};
console.log(it.next(44).value,history.join());
current.count=90;
current=first;
console.log(it.next(7).value,history.join());
current.count=35;
console.log(it.next(2).value,history.join());
current={count:40};
console.log(it.next("count").value,history.join());
console.log(it.next(12).value,history.join());
console.log(JSON.stringify(it.next(20)),history.join());
function* choose(a) {
    return [a && (yield "and"),a || (yield "or"),a ?? (yield "nullish")];
}
for (const key of [null,0,3]) {
    const c=choose(key);
    console.log(JSON.stringify([c.next(),c.next(1),c.next(2)]));
}
function* spread(items) {
    return [...items,yield 4,...items];
}
const list=[11,12];
const gen=spread(list);
gen.next();
list[1]=22;
console.log(JSON.stringify(gen.next(33)));
