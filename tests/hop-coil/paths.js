"use strict";
const log=[];
function read(o) {return o.root.left.middle.item.value;}
function check(o) {
    try {log.push(read(o));} catch(e){log.push(e.name);}
}
function leaf(value) {return {middle:{item:{value}}};}
function object(value) {return {root:{left:leaf(value)}};}
const a=object(1);
const b=object(2);
check(a);
check(b);
const first=a.root.left;
for(let i=0;i<16;++i) first["f"+i]=i;
check(a);
for(let i=0;i<16;++i) delete first["f"+i];
check(a);
first.middle.item.value=44;
check(a);
const parent={get middle(){log.push("inherited");return this.other;}};
const inherited=Object.create(parent);
inherited.other=first.middle;
a.root.left=inherited;
check(a);
check(b);
Object.defineProperty(a.root,"left",{
    configurable:true,
    get(){
        log.push("get");
        this.changed=true;
        check(b);
        return leaf(9);
    }
});
check(a);
check(a);
Object.defineProperty(a.root,"left",{get(){log.push("fail");throw new Error("oops");}});
check(a);
check(b);
for(const v of [null,undefined,4,"x",{root:{left:null}}]) check(v);
let calls=0;
function source() {calls++;return b;}
log.push(source().root.left.middle.item.value,calls);
function width(v) {return v.info.text.length;}
log.push(width({info:{text:"xyz"}}),width({info:{text:[1,2,3,4]}}));
console.log(JSON.stringify(log));
