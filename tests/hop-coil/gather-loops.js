"use strict";
function gather(src,dst,n,start) {
    for(let i=0;i<n;i++) {
        start=(start+3)&7;
        dst.push(src[Math.floor(start/8*src.length)]);
    }
    return start;
}
function copy(src,out) {
    for(let i=0;i<src.length;i++) out.push(src[i]);
}
function report(input,n,start) {
    const out=[];
    console.log(gather(input,out,n,start),out.join(),out.length);
}
const obj={toString(){return "obj";}};
const mixed=[obj,"str",true,undefined,false,4,null];
report(mixed,17,7);
report([],3,0);
const large=[{},mixed,3,4,5,6];
const dst=[];
copy(large,dst);
console.log(dst[0]===large[0],dst[1]===mixed,dst.length);
const sparse=["a",,"b"];
const received=[];
copy(sparse,received);
console.log(received.length,1 in received,received[1]);
let hits=0;
Object.defineProperty(sparse,1,{get(){ hits++; return "x"; }});
report(sparse,11,3);
console.log(hits);
const shared=[1,2,3];
console.log(gather(shared,shared,6,0),shared.join());
const floor=Math.floor;
Math.floor=n=>{hits++;return 0;};
report(["x","y","z"],5,4);
Math.floor=floor;
console.log(hits);
const log=[];
const custom={push(value){log.push(value);}};
gather(["a","b"],custom,8,2);
console.log(log.join());
const src=[1,,4],out=[];
Array.prototype[1]=5;
copy(src,out);
delete Array.prototype[1];
console.log(out.join());
