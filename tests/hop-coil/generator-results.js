function* values() {yield {v:1}; yield {v:2}; return 3;}
const g = values(), first = g.next(), second = g.next();
console.log(first !== second,first.value.v,second.value.v,g.next().value,g.next().done);
const log = [];
const record = {get value(){log.push("value"); return 7;},get done(){log.push("done");return false;}};
function* outer() {
    yield* {
        [Symbol.iterator]() {return this;},
        next() {return record;},
        return() {log.push("returned");return {};}
    };
}
for (const v of outer()) {log.push(v);break;}
console.log(log.join(","), outer().next()===record);
const a = values(),next = a.next;
a.next = function() { log.push("override"); return next.call(this); };
for(const x of a) {a.next=() => {throw new Error();};log.push(x.v);}
const b = values();
for(const x of b) {b.next=() => {throw new Error();};log.push(x.v);}
const [x,y] = values();
console.log(log.join(","),x.v,y.v);
// A throw from inside the captured next completes the generator and
// unwinds an outer iterator, without calling return on the failed step.
function* throwing() {
    try {yield 10; yield 20; throw new RangeError();}
    finally {log.push("finally");}
}
const failed = throwing();
failed.return = () => {log.push("unexpected close");return {};};
try {
    for (const item of outer()) {
        for (const value of failed) log.push(value);
    }
} catch (err) {log.push(err.name);}
log.push(failed.next().done);
function* reentrant() {
    yield 1;
    try {live.next();}
    catch (err) {log.push(err.name);}
    yield 2;
    yield 3;
    yield 4;
}
const live = reentrant();
for (const n of live) {
    log.push(n);
    if (n===3) {
        live.return = function() {
            log.push("overridden");
            return this.next();
        };
        break;
    }
}
console.log(log.join(","), live.next().done);
