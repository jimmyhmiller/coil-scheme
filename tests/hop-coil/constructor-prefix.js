"use strict";
const events=[];
var install=(target,k,v)=>k in target?Object.defineProperty(target,k,{writable:true,configurable:true,enumerable:true,value:v+1}):target[k]=v;
var fill=(target,k,v)=>install(target,typeof k==="symbol"?k:k+"",v);
class Record {
    constructor(id,value) {
        fill(this,"id",id);
        fill(this,"present");
        fill(this,"value",value);
        this.text="item"+id;
        events.push(this.id);
    }
}
function report(v) {
    console.log(JSON.stringify(v),Object.keys(v).join("/"),v.present,"present" in v);
}
for(let i=0;i<3;i++) report(new Record(i,4));
Record.prototype.id=12;
report(new Record(3,9));
delete Record.prototype.id;
report(new Record(4,9));
Object.defineProperty(Object.prototype,"value",{get(){events.push("get");return -1;},configurable:true});
report(new Record(5,7));
delete Object.prototype.value;
report(new Record(6,7));
const parent=Object.getPrototypeOf(Record.prototype);
const valueProto={set id(v){events.push("setter",v);}};
Object.setPrototypeOf(Record.prototype,valueProto);
report(new Record(7,5));
Object.setPrototypeOf(Record.prototype,parent);
report(new Record(8,5));
const inner=install, outer=fill;
install=(target,k,v)=>{events.push(k);target[k]=String(v);};
report(new Record(9,1));
install=inner;
fill=(target,k,v)=>{events.push("other",k);target[k]=0;};
report(new Record(10,1));
fill=outer;
report(new Record(11,1));
class Alternate extends Record { get value() {return 21;} }
report(new Alternate(12,1));
report(Reflect.construct(Record,[13,2],Alternate));
class Private {
    constructor(v) {
        this.x=v;this.y=false;
        this.x=13;
        this.original=this;
        events.push(v);
    }
}
const p=new Private(19);
console.log(p.x,p.y,p.original===p);
console.log(JSON.stringify(events));
