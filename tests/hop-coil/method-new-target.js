"use strict";
class C {
    #target=new.target;
    target() { return this.#target; }
    method() { return new.target; }
    nested() { return function Inner(){ this.actual=()=>new.target; }; }
    *seq() { yield new.target; }
    async #go() { return async ()=>new.target; }
    async go() { return this.#go(); }
}
const c=new C(), Inner=c.nested();
console.log(c.target(),c.method(),c.seq().next().value,new Inner().actual()===Inner);
c.go().then(f=>f()).then(x=>console.log(x));
