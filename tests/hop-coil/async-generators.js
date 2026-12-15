"use strict";
const log=[];
async function* source() {
    try {
        log.push("start");
        const a=await Promise.resolve(2);
        const b=yield Promise.resolve(a+1);
        yield b;
        return Promise.reject("rejected return");
    } catch(e) {
        log.push(e);
        yield "caught";
        return Promise.resolve(9);
    } finally {
        log.push("cleanup");
        yield "finally";
    }
}
async function* delegate(iter) {
    try {
        return yield* iter;
    } catch(e) {
        yield "error "+e;
    }
}
const obj={
    n:4,
    async *[Symbol.asyncIterator]() {
        yield this.n;
        yield* [Promise.resolve(5),6];
        return Promise.resolve(7);
    },
    async read(){return await this.n;}
};
async function run() {
    const tag=Object.prototype.toString;
    const gen=source();
    console.log(tag.call(gen),tag.call(source),tag.call(run),tag.call(async()=>42),gen[Symbol.asyncIterator]()===gen);
    const queue=[gen.next(),gen.next(8),gen.next(),gen.next(),gen.next(),gen.next()];
    console.log(log.join(),JSON.stringify(await Promise.all(queue)),log.join());
    const early=source();
    console.log(JSON.stringify(await Promise.all([early.next(),early.return(Promise.resolve(11)),early.next()])));
    const thrown=source();
    console.log(JSON.stringify(await Promise.all([thrown.next(),thrown.throw("injected"),thrown.next(),thrown.next()])),log.join());
    const nested=delegate(obj);
    console.log(await obj.read(),JSON.stringify(await Promise.all([nested.next(),nested.next(),nested.next(),nested.next()])));
    const failed=delegate([Promise.reject("bad item")]);
    console.log(JSON.stringify(await failed.next()));
    const it=Object.getPrototypeOf(Object.getPrototypeOf((function*(){})()));
    const next=it.next;
    it.next=()=>{throw "observable";};
    const value=await obj.read();
    it.next=next;
    console.log(value);
    const poisoned=Promise.resolve(42);
    Object.defineProperty(poisoned,"constructor",{get(){throw "constructor";}});
    try {await poisoned;} catch(e) {console.log(e);}
}
run();
