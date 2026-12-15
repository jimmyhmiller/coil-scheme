"use strict";
const saved=[];
class Box {
    constructor(v) {
        if(v instanceof Box) return v;
        if(v===null) return 1;
        if(v===undefined) throw 44;
        this.value=v;
        saved.push(this);
        if(v===0) return 0;
        if(v===1) return {other:this};
    }
}
const b=new Box(2);
const empty=new Box(null);
console.log(new Box(b)===b,b===saved[0],empty instanceof Box,Object.keys(empty).length);
console.log(new Box(0)===saved[1],new Box(1).other===saved[2]);
try {new Box();} catch(e) {console.log(e);}
class Child extends Box {constructor(v){super(v);this.extra=v;}}
const child=new Child(3);
console.log(child instanceof Box,child instanceof Child,child===saved[3],child.value,child.extra);
const Bound=Box.bind(null,4);
console.log(new Bound()===saved[4]);
class Capture {
    constructor(x) {
        const read=()=>this;
        if(x<0) return read;
        this.read=read;
        return x;
    }
}
const ref=new Capture(10);
console.log(ref===ref.read(),new Capture(-1)() instanceof Capture);
class Empty { constructor(n){if(n<0) return 2;return {n};} }
console.log(new Empty(-1) instanceof Empty,new Empty(11).n);
function make(Ctor,value) {return new Ctor(value);}
function Plain(value) {this.value=value;}
for(const C of [Box,Plain,Child,Box]) console.log(make(C,5).value);
delete Box.name;
delete Box.length;
console.log(make(Box,b)===b,make(Box,9) instanceof Box);
try {Box(12);} catch(e){console.log(e.name);}
function Alternate() {}
const selected=Reflect.construct(Box,[8],Alternate);
console.log(selected.value,selected instanceof Alternate,selected instanceof Box,selected===saved[saved.length-1]);
class Target {
    constructor(n){ this.target=new.target;this.value=n; }
}
const reflected=Reflect.construct(Target,{0:6,length:1},Child);
console.log(reflected.target===Child,reflected.value,reflected instanceof Child);
const obj={};
const fresh=Reflect.construct(Object,[obj],Alternate);
console.log(fresh!==obj,fresh instanceof Alternate,Object.getPrototypeOf(obj)===Object.prototype);
const candidates=[()=>0,Math.max,Symbol,BigInt,(()=>0).bind(null),undefined];
let reads=0;
const list={get length(){reads++;return 0;}};
for(const fn of candidates) {
    try {Reflect.construct(Box,list,fn);} catch(e) {console.log(e.name,reads);}
    try {Reflect.construct(fn,list);} catch(e) {console.log(e.name,reads);}
}
console.log(Reflect.construct(Bound,[]) instanceof Box,Reflect.construct(Array,[1,2]).length);
console.log(Reflect.apply(function(a,b){return this.z+a+b;},{z:4},{0:3,1:5,length:2}));
