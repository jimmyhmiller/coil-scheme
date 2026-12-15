"use strict";
function errorName(f) {
    try { f(); return "none"; } catch(e) { return e.name; }
}
class Parent {
    get value() { return this.n; }
    set value(v) { this.n=v; }
    method(v) { return this.n+v; }
    static get count() { return this.total; }
    static set count(v) { this.total=v; }
}
class Child extends Parent {
    n=2;
    start=super.value;
    static total=4;
    static initial=super.count;
    static { super.count++; }
    static read() { return super.count; }
    method(key) {
        const a=super.value;
        super.value=3;
        const b=super[key()]++;
        super.value+=2;
        return [a,b,super[key()],super.method(8),this.n];
    }
    read() { return super.value; }
    later() { return ()=>super.value; }
    #get() { return super.method(5); }
    privateRead() { return this.#get(); }
}
const child=new Child();
let calls=0;
console.log(child.start,child.method(()=>{calls++;return "value";}).join(","),calls);
console.log(Child.initial,Child.total,Parent.total,child.privateRead(),child.read.call({n:12}));
const later=child.later();
const replacement={
    get value() { return 3*this.n; },
    get count() { return 4*this.total; },
    method(x) { return this.n*x; }
};
Object.setPrototypeOf(Child.prototype,replacement);
Object.setPrototypeOf(Child,replacement);
console.log(later(),child.read(),Child.read(),child.privateRead());
const literal={n:5,read(){return super.value;},get peek(){return super.value;}};
Object.setPrototypeOf(literal,replacement);
console.log(literal.read(),literal.peek,literal.read.call({n:10}));
const compact={n:6,read(){return super.value;}};
Object.setPrototypeOf(compact,replacement);
console.log(compact.read(),compact.read.call(child));
class Plain {
    static check() {return super.bind===Function.prototype.bind;}
    check() { return super.hasOwnProperty("x"); }
    assign(v) { super.x=v; }
}
const p=new Plain();
p.assign(1);
console.log(p.check(),Plain.check(),p.x,Plain.prototype.x);
Object.setPrototypeOf(Plain.prototype,null);
console.log(errorName(()=>p.check()),errorName(()=>p.assign(2)));
const nil=null;
class Empty extends nil {
    constructor() { return {}; }
    check() {return super.x;}
}
console.log(Object.getPrototypeOf(Empty)===Function.prototype,Object.getPrototypeOf(Empty.prototype)===null);
console.log(errorName(()=>Empty.prototype.check.call({})));

const sequence=[];
class Source {
    get run() {
        sequence.push(this.tag);
        return function(...args){ return [this.tag,...args].join(); };
    }
    static run(...args){return this.tag+":"+args.join();}
}
class Spread extends Source {
    tag="instance";
    static tag="static";
    run(...args){return super.run(...args);}
    later(){return (...xs)=>super[(sequence.push("key"),"run")](1,...(sequence.push("args"),xs));}
    static run(...args){return super.run(...args);}
}
const derived=new Spread();
console.log(derived.run(1,2),derived.later()(2,3),Spread.run(4,5),sequence.join());
const detached=derived.run;
Object.setPrototypeOf(Spread.prototype,{run(...args){return [this.tag,...args].join("-");}});
console.log(detached.call({tag:"other"},"a","b"));
