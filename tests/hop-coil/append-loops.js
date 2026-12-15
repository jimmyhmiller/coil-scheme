"use strict";
function produce(out,scale,value) {
    for(let i=0;i<Math.floor(4*scale);i++) {
        value=(Math.imul(value,17)+1)&65535;
        out.push(value%17);
    }
    return value;
}
let values=[-1];
console.log(produce(values,3.7,25),values.join());
console.log(produce(values,-1,5),values.length);
let calls=0;
const alias=[];
alias.push=function(x){calls++;Array.prototype.push.call(this,x,x);};
console.log(produce(alias,2,2),calls,alias.join());
const overridden=Math.floor;
Math.floor=function(x){calls++;return 3;};
const result=[];
console.log(produce(result,2,4),calls,result.join());
Math.floor=overridden;
console.log(produce(result,{valueOf(){calls++;return 1;}},3),calls,result.join());
function save(xs,out) {
    for(let i=0;i<xs.length;i++) out.push(xs[i]*5+2);
}
const fresh=[8,9];
save([1,2,11],fresh);
console.log(fresh.join());
function other(xs,out) {
    for(let i=0;i<4;i++) out.push(xs[i]&15);
}
other(fresh,fresh);
console.log(fresh.join());
function conditional(xs) {
    for(let i=0;i<10;i++) if(i<3) xs.push(i*2);
}
conditional(fresh);
console.log(fresh.join());
let last=-1;
const withSetter=[];
Object.defineProperty(Array.prototype,"2",{configurable:true,set(v){last=v;}});
produce(withSetter,1,8);
delete Array.prototype[2];
console.log(last,withSetter.join(),withSetter.length);
function convert(xs,ys) {
    for(let i=0;i<xs.length;i++) ys[i]=xs[i]/3;
}
const data=new Float64Array(3);
convert([9,4,3],data);
console.log(data.join());
convert([10,{valueOf(){console.log("prior",data[0],data[1]);return 12;}},25],data);
console.log(data.join());

// Records that escape through the output must keep distinct identity.
// Opaque inputs may include references, holes and primitive strings.
function buildRows(out,source,owner,n,value) {
    for(let i=0;i<n;i++) {
        value=(value*123456789+465)&65535;
        out.push({id:i,owner,entry:source[value%4],value:value%100});
    }
    return value;
}
const shared={};
const table=["one", shared, , false];
const rows=[];
console.log(buildRows(rows,table,shared,31,1),rows.length);
console.log(rows.every(r=>r.owner===shared),rows[1]===rows[5]);
console.log(rows.map(r=>r.id+" "+String(r.entry)+" "+r.value).join());
rows[1].value="new";
console.log(rows[5].value);
const oldLength=rows.length;
console.log(buildRows(rows,rows,shared,3,10),rows.length-oldLength,
            rows.slice(oldLength).map(r=>r.entry.id).join());
let reads=0;
Object.defineProperty(table,"2",{get(){reads++;return "inherited";}});
console.log(buildRows([],table,shared,15,0),reads);
const received={push(r){reads+=r.id;}};
console.log(buildRows(received,table,shared,15,0),reads);
function squares(a,out) {
    for(let i=0;i<a.length;i++) out.push(a[i]*a[i]/2);
}
const sq=[];
squares([-0,0,1.75,Infinity,NaN],sq);
console.log(sq.join());
