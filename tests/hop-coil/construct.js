"use strict";
function Record(x,y) {this.sum=x+y; this.tag="test"; return 1;}
function Replace(x,y) {this.old=x; return {other:x*y};}
function ReturnsFunction(x,y) {return function(){return x+y;};}
function run(C,x) {
    var a=new C(x,6);
    console.log(JSON.stringify(a),a instanceof C, a instanceof Record, a instanceof Object);
    return a;
}
var first=run(Record,4);
run(Replace,3);
var fn=run(ReturnsFunction,19);
console.log(fn(),fn instanceof Function);
var Bound=Record.bind({ignored:1},10);
run(Bound,2);
var next={name:"changed"};
Record.prototype=next;
var later=run(Record,5);
console.log(first instanceof Record,later instanceof Record,later.name,first.name);
Object.setPrototypeOf(first,next);
console.log(first instanceof Record);
function Weird(){this.v=8;return Symbol("a");}
Weird.prototype=42;
var weird=new Weird();
console.log(weird.v, weird instanceof Object);
function instance(x,ctor){ return x instanceof ctor; }
console.log(instance(1,Record),instance(first,Record));
Object.defineProperty(Record,Symbol.hasInstance,{value:function(value) { return value===4; }, configurable:true});
console.log(instance(4,Record),instance(first,Record), instance(9,Record));
delete Record[Symbol.hasInstance];
console.log(instance(first,Record));
var test={};
test[Symbol.hasInstance]=function (v){return !!v;};
console.log(instance(0,test),instance(2,test));
