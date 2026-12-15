"use strict";
let effects=0;
function read(row) { return row.total; }
function define(row, n) {
    Object.defineProperty(row, "total", {
        configurable:true, enumerable:true,
        get:function() { effects++; return this.count + n; }
    });
}
function rowFor(parent,n) {
    const row=Object.create(parent);
    row.count=n;
    return row;
}
const a={}, b={};
define(a,2);
define(b,7);
const x=rowFor(a,30), y=rowFor(b,50);
for(let n=0;n<4;n++) {
    console.log(read(x),read(y),effects);
    define(a,10+n);
    Object.setPrototypeOf(y,n%2===0?a:b);
}
define(x,17);
console.log(read(x),read(y),read(x),effects);
define(x,26);
console.log(read(x),effects);
Object.defineProperty(x,"total",{value:44});
console.log(read(x),read(x),effects);
delete x.total;
Object.defineProperty(a,"total",{get:undefined});
console.log(read(x),effects);
Object.defineProperty(a,"total",{get:function(){
    Object.setPrototypeOf(this,b);
    return read(this)+1;
}});
console.log(read(x),read(x),effects);

function enumerate(row, fn) {
    let seen="";
    for(const key in row) {
        seen+=key+";";
        fn(row,key);
    }
    return seen;
}
const blank=()=>{};
for(let i=0;i<3;i++) {
    const row={a:1,b:2,c:3};
    console.log(enumerate(row,blank));
    console.log(enumerate(row,(r,k)=>{ if(k==="a"){ delete r.b; r.d=4; }}));
    console.log(enumerate(row,blank));
}
const proto=Object.create(null);
Object.defineProperty(proto,"hidden",{value:1});
const row=rowFor(proto,2);
row[10]=1;
row[5]=8;
console.log(enumerate(row,blank));
proto.visible=1;
console.log(enumerate(row,blank));
delete proto.visible;
console.log(enumerate(row,blank));
