var steps = [];
function mark(x){ steps.push(x); return x; }
function run(fn, n){
    var payload = {n:n};
    var result = fn(payload, mark(1), mark(2), mark(3));
    return JSON.stringify([result,payload.n,steps.length]);
}
console.log(run(function(){return "none";},1));
console.log(run(function(p){return ++p.n;},20));
console.log(run(function(p,a){return a+p.n;},30));
console.log(run(function(p,a,b){return [p,a,b];},40));
console.log(run(function(p,a,b,c){return [p,a,b,c];},50));
console.log(run(function(){return Array.prototype.slice.call(arguments);},60));
var o={x:7,add:function(a,b){return [this.x,a,b];}};
console.log(JSON.stringify(o.add(4)),JSON.stringify(o.add()),JSON.stringify(o.add(3,2,1)));
console.log(steps.join(""));
function callSome(f){return f(1);}
try { callSome(function(a) {throw {v:a+1};}); } catch(e) { console.log(e.v); }

// Projection bodies need no stack frame. All argument expressions and
// method lookup must still happen once and in source order.
function select(fn) {
    const self={flag:"receiver",fn:fn};
    let i=0;
    const x=self.fn(i++,i++,i++,i++);
    console.log(x===self?"self":String(x),i,String(fn()),fn.length);
}
for(const fn of [()=>{},(a,b,c,d)=>a,(a,b,c,d)=>b,(a,b,c,d)=>c,(a,b,c,d)=>d,
                 ()=>true,()=>false,()=>null,()=>undefined]) select(fn);
const selfOnly={check:function(){return this;}};
console.log(selfOnly.check()===selfOnly,Reflect.apply(selfOnly.check,selfOnly,[])===selfOnly);
function ReturnArg(v) {return v;}
const receiver={};
console.log(new ReturnArg(receiver)===receiver,new ReturnArg(12) instanceof ReturnArg);
let defaults=0;
select((a=++defaults)=>a);
console.log(defaults);
