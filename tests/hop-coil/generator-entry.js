// Declaration instantiation is eager. The first next starts the body.
// It cannot provide a value to the parameter initializer.
const events = [];
function mark(x) {events.push(x);return x;}
function* collect([a=mark("a"),b=a]=[],c=mark("c")) {
    events.push("body");
    yield a+b+c;
    return 1;
}
const it=collect();
console.log(events.join(","),it.next("ignored").value,events.join(","),it.next().value);
const stopped=collect();
console.log(stopped.return(9).value,events.join(","));
function bad() {throw new TypeError();}
function* throwsNow(x=bad()) {events.push("unreachable");}
try {throwsNow();} catch(e) {console.log(e.name);}
function* simple(source) {yield source;}
const original=simple;
const next=original.prototype.next;
original.prototype={name:"new",next};
const changed=original(12);
console.log(changed.name,changed.next().value,Object.getPrototypeOf(changed)===original.prototype);
const gen = function*(p=(gen.prototype=null)) {yield p;};
const fallback=gen();
console.log(Object.getPrototypeOf(fallback)===Object.getPrototypeOf(gen).prototype,fallback.next().value);
async function* asyncItems({id=mark("async")}={}) {
    events.push("async body");
    yield id;
}
const ai=asyncItems();
console.log(events.join(","));
ai.next().then(result=>console.log(result.value,events.join(",")));
// A resumed body can close over a var declared after the parameters.
let readOuter,readBody;
const outside="outer";
(function*(_=readOuter=function(){return outside;}) {
    var outside="inner";
    readBody=function(){return outside;};
}()).next();
console.log(readOuter(),readBody());
const implicit=function*() {
    (function yield() {});
    yield *
    [3,4];
};
console.log(implicit.name,[...implicit()].join(","));
