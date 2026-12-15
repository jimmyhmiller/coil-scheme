"use strict";
function errorName(f) {
    try { f(); return "none"; }
    catch (e) { return e.name; }
}
function counter(start) {
    return class Counter {
        #n=start;
        #next=this.#inc;
        #inc(by) { this.#n+=by; }
        get #value() { return this.#n; }
        set #value(n) { this.#n=n; }
        static #brand=Counter;
        static check(obj) { return #n in obj && #inc in obj && #value in obj; }
        static id() { return this.#brand; }
        advance(by) { this.#next(by); this.#value++; }
        read(other) { return other.#value; }
        name() { return this.#inc.name; }
        changeMethod() { this.#inc=1; }
        nested() {
            const outer=this;
            return class Inner {
                #n=99;
                read() { return this.#n+outer.#value; }
                check(obj) { return #n in obj; }
            };
        }
    };
}
const A=counter(1), B=counter(9), a=new A(), b=new B();
class D extends A {}
a["#n"]=50;
Object.freeze(a);
a.advance(5);
console.log(a.read(a),a.name(),a["#n"],Reflect.ownKeys(a).join(","));
console.log(A.check(a),A.check(b),A.check(new D()),A.id()===A,B.id()===B);
const proxy=new Proxy(a,{has() { throw "has"; }, get() { throw "get"; }});
console.log(A.check(proxy),A.check(Object.create(a)),errorName(()=>a.read(proxy)));
console.log(errorName(()=>a.read(b)),errorName(()=>a.changeMethod()),errorName(()=>D.id()));
console.log(errorName(()=>A.check(null)),errorName(()=>A.check(42)));
const Inner=a.nested(), i=new Inner();
console.log(i.read(),i.check(i),i.check(a));
class Stamp extends class { constructor(obj) { return obj; } } {
    #self=this;
    static get(obj) { return obj.#self; }
}
const sealed=Object.freeze({});
console.log(new Stamp(sealed)===sealed,Stamp.get(sealed)===sealed,errorName(()=>new Stamp(sealed)));
const records=[];
for (let j=0;j<50;j++) records.push(new Stamp({j}));
let total=0;
for (const rec of records) total+=Stamp.get(rec).j;
console.log(total,Stamp.get(sealed)===sealed,a.read(a));
const events=[];
class Fields {
    #a;
    #b;
    test=events.push(#a in this,#b in this,#c in this,#d in this);
    #c;
    #d;
    static #i;
    static #j;
    static { events.push(#i in Fields,#j in Fields); }
    check(){return #c in this && this.#d===undefined;}
}
console.log(new Fields().check(),events.join(","));
class Optional {
    #name="ok";
    get(obj) { return obj?.#name; }
}
const opt=new Optional();
console.log(opt.get(opt),opt.get(null),opt.get(undefined),errorName(()=>opt.get({})));

class Brand {
    #field;
    #method() {}
    get #read() { return this.#field; }
    set #write(x) { this.#field=x; }
    static #method2() {}
    static check(obj) {
        for(const f of [()=>obj.#field,()=>obj.#field=1,()=>obj.#method,
                ()=>obj.#method=1,()=>obj.#read=2,()=>obj.#write,()=>obj.#method2]) {
            try { f(); } catch(e) { console.log(e.name, e.message); }
        }
    }
}
Brand.check(new Brand());
Brand.check(new Proxy({}, {get() { throw 42; }}));
console.log(String.prototype.trimLeft === String.prototype.trimStart,
            String.prototype.trimRight === String.prototype.trimEnd);
