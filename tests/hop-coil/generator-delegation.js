"use strict";
const log=[];
function* wrapper(iter) {
    try {
        const result=yield* iter;
        return result;
    } catch(e) {
        log.push("catch",e instanceof TypeError?"type":e);
        yield "caught";
    } finally {
        log.push("close");
        yield "cleanup";
    }
}
const record={done:false,get value(){log.push("read");return 17;}};
const iter={
    [Symbol.iterator](){return this;},
    get next(){log.push("lookup");return function(x) {
        log.push(arguments.length,x);
        if(x===undefined) return record;
        return {done:true,value:x+1};
    }},
    return(x){log.push("return",arguments.length);return {done:true,value:x};}
};
const a=wrapper(iter);
console.log(a.next(5)===record,log.join());
console.log(JSON.stringify([a.next(6),a.next(),a.next()]),log.join());
const b=wrapper(iter);
b.next();
console.log(JSON.stringify([b.return(10),b.next()]),log.join());
const c=wrapper(iter);
c.next();
console.log(JSON.stringify([c.throw("error"),c.next(),c.next()]),log.join());
const broken=wrapper({[Symbol.iterator](){return {next(){return {get done(){throw "done";}};}};}});
console.log(JSON.stringify([broken.next(),broken.next(),broken.next()]),log.join());
function* nested() {
    try {
        try {yield 1;} catch(e) {log.push("inner catch");}
        finally {yield 2;}
    } finally {yield 3;}
}
const n=nested();
console.log(JSON.stringify([n.next(),n.return(4),n.next(),n.next()]),log.join());
