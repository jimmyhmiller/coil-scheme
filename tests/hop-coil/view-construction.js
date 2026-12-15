"use strict";

function observe(C,args,before) {
    const events=[];
    const target=function(){}.bind(null);
    const parent={};
    Object.defineProperty(target,"prototype",{get(){
        events.push("prototype");
        before(events);
        return parent;
    }});
    try {
        const result=Reflect.construct(C,args(events),target);
        events.push(Object.getPrototypeOf(result)===parent);
    } catch(e) {
        events.push(e.name);
    }
    console.log(C.name,events.join());
}
function none(){}
function stop(){throw new EvalError();}
const length=log=>({valueOf(){log.push("length");return 3;}});
for(const C of [ArrayBuffer,Uint8Array,Float64Array]) {
    observe(C,()=>[7*2**50],stop);
    if(C!==ArrayBuffer) observe(C,()=>[2**53],stop);
    observe(C,()=>[-1],stop);
}
observe(ArrayBuffer,log=>[length(log),{get maxByteLength(){log.push("max");return 6;}}],none);
observe(ArrayBuffer,log=>[length(log),{maxByteLength:1}],stop);
observe(ArrayBuffer,()=>[1,{maxByteLength:2**50}],stop);
for(const C of [Uint8Array,Float64Array]) {
    observe(C,log=>[new ArrayBuffer(32),length(log)],stop);
}
let buffer=new ArrayBuffer(8,{maxByteLength:32});
observe(DataView,()=>[buffer,1,4],()=>buffer.resize(3));
observe(DataView,()=>[buffer,1],()=>buffer.resize(2));
observe(DataView,()=>[buffer,3],stop);
observe(DataView,log=>[buffer,1,{valueOf(){buffer.resize(8);log.push("length");return 4;}}],none);
observe(DataView,log=>[buffer,0,length(log)],()=>buffer.transfer());
buffer=new ArrayBuffer(8,{maxByteLength:32});
observe(DataView,()=>[buffer,1,3],()=>buffer.transfer());
const view=new DataView(new ArrayBuffer(1));
try {view.setUint8(2**38,{valueOf(){console.log("converted");return 0;}});} catch(e){console.log(e.name);}
