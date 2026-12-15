"use strict";

let count=0;
function next() {return ++count;}
function defaults(a,b=next(),c=b+1) {return [a,b,c];}
function supplied(a,b=next(),c) {return [a,b,c,arguments.length];}
function trailing(a,b=next(),...rest) {return [a,b,rest];}
class Options {
    constructor(x,y=next()) {this.x=x; this.y=y;}
    read(a=next(),b=this.x) {return [this.x,this.y,a,b];}
}
function check(fn) {
    console.log(fn.length,JSON.stringify([
        fn(),fn(2),fn(3,5),fn(4,undefined,8),fn(5,null,0,4,5)
    ]));
}
check(defaults);
check(supplied);
check(trailing);
check(defaults.bind(null,6));
Object.defineProperty(defaults,"length",{value:7});
check(defaults);
const obj=new Options(42);
console.log(Options.length,obj.read.length,JSON.stringify([obj.read(),obj.read(1,2),obj.read(undefined,3)]));
console.log(count);
function counted(a,b,c,d) {return [arguments.length,a,b,c,d];}
check(counted);
