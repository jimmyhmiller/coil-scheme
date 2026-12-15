"use strict";
const inputs=[[], "x", new Map(), new Set()];
const iterators=inputs.map(x=>x[Symbol.iterator]());
const protos=iterators.map(x=>Object.getPrototypeOf(x));
const base=Object.getPrototypeOf(protos[0]);
for (const a of iterators) {
    const proto=Object.getPrototypeOf(a);
    console.log(Object.prototype.toString.call(a), Object.getPrototypeOf(proto)===base,
                a[Symbol.iterator]()===a,proto.next.name,proto.next.length);
    for(const b of iterators) if(a!==b) {
        try {console.log(proto.next.call(b).done);} catch(e) {console.log(e.name);}
    }
}
function codes(value) {
    const output=[];
    for (const ch of value) output.push(ch.codePointAt(0));
    return output.join(",");
}
for (const s of ["","abcdef","\u0000\u00ff\u0100","a\udfff\ud800\udbff\udfff\ud800","💛abc😂漢字","\ud800\udc00"]){
    console.log(codes(s),codes(Object(s)),[...s].length);
    const points=[];
    for(let i=-1;i<=s.length;i++) points.push(s.codePointAt(i));
    console.log(points.join(","));
}
console.log([...Array.prototype.values.call("💛")].length,[..."💛"].length);
console.log(codes(Array.prototype.values.call({0:"A",1:"B",length:2})));
console.log([...[,1,,3].keys()].join(),JSON.stringify([...[,1,,3].entries()]));
const next=protos[1].next;
let count=0;
protos[1].next=function() { count++; return next.call(this); };
console.log(codes("A💛"),[..."B🤔"].length,count,codes(["c"]),count);
protos[1].next=next;
function cut(text) {
    for(const c of text) return c.codePointAt(0);
}
console.log(cut("🌅Z"),cut("字Z"));
base.return=function(){console.log("closed",this.next().value); return {};};
console.log(cut("🌅Z"),cut(["A","B"]));
delete base.return;
const old=String.prototype.codePointAt;
String.prototype.codePointAt=function(i) {return 100+i;};
console.log(codes("🤔b"));
String.prototype.codePointAt=old;
