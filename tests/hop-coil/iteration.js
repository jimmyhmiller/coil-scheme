"use strict";
var items=[1,2], seen=[];
for(const item of items) {
    if(item===1) items.push(3);
    seen.push(item);
}
console.log(seen.join(","));
var iterable={}, opens=0, closes=0, advances=0;
iterable[Symbol.iterator]=function() {
    var i=0;
    opens++;
    return {
        next:function() { advances++; i++; return {value:i,done:i>3}; },
        return:function(){ closes++; return {done:true}; }
    };
};
function first(values) {
    for(const v of values) return v;
}
function skip(values) {
    var n=0;
    for(const v of values) {
        if(v===1)continue;
        n+=v;
        if(n>=2)break;
    }
    return n;
}
function entries(values) {
    const list=[];
    for(const v of values) list.push(v);
    return list.join(",");
}
console.log(first(iterable), skip(iterable), entries(iterable), opens,closes,advances);
const [a,b]=iterable;
console.log(a,b,opens,closes,advances);
try {for (const n of iterable) {throw n;}} catch (n) {console.log(n,closes,advances);}
var custom=[2,3];
custom[Symbol.iterator]=iterable[Symbol.iterator];
console.log(entries(custom),opens,closes,advances);
console.log(entries("X\uD83D\uDE00Y"));
function count(f) {return [f.length,f(1),f(1,2,3)];}
var fn=(x,y=5)=>x+y;
console.log(JSON.stringify(count(fn)),fn.prototype);
var rest=(x,...args)=>args.length+x;
console.log(JSON.stringify(count(rest)));
const [,second]=iterable;
console.log(second,opens,closes,advances);
const [head,...tail]=iterable;
console.log(head,tail.join("-"),opens,closes,advances);

// Capture next on entry. IteratorClose must see return installed in the body.
var proto=Object.getPrototypeOf([1].values());
var oldNext=proto.next, countNext=0, closedAt=0;
function replacement(){countNext++; return oldNext.call(this);}
function stopEarly(seq) {
    for(const v of seq) {
        if(v===7) {
            proto.next=replacement;
            proto.return=function() {
                closedAt=this.next().value;
                return {done:true};
            };
        }
        if(v===8) break;
    }
}
stopEarly([7,8,9]);
console.log(closedAt,countNext);
delete proto.return;
console.log(entries([4,5]),countNext);
proto.next=oldNext;
var before=Array.prototype[Symbol.iterator];
Array.prototype[Symbol.iterator]=function(){return before.call([11,12]);};
var replaced=entries([0]);
Array.prototype[Symbol.iterator]=before;
console.log(replaced);
var sparse=[1,2,3];
delete sparse[1];
var copy=[...sparse];
console.log(entries(sparse),entries(copy),1 in sparse,1 in copy);
