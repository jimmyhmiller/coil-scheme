"use strict";
const steps=[];
function key(name) {
    return { [Symbol.toPrimitive]() {steps.push("key "+name);return name;} };
}
class Base {
    static value() {return this.tag+1;}
    set field(_) {throw new Error("inherited setter");}
}
class C extends Base {
    [key("field")]=steps.push("instance");
    static [key("tag")]=steps.push("tag");
    static {
        var local=4;
        steps.push(this===C,super.value(),this.after(),this.prototype.method.name);
        this.getLocal=()=>local;
    }
    [key("method")]() {}
    static plain;
    static second=this.tag+1;
    static {
        var local=8;
        steps.push(this.getLocal(),local,this.second,new.target);
    }
    static after() {return this.name;}
    other=this.field+1;
    empty;
    callback=()=>this.other;
    target=new.target;
}
console.log(steps.join("|"),Object.keys(C).join(","));
const a=new C(),b=new C();
console.log(a.field,b.field,a.callback(),a.target,Object.keys(a).join(","));
console.log(Object.hasOwn(a,"empty"),Object.hasOwn(C,"plain"),a.callback.name);
console.log(steps.join("|"));
try {
    class Bad {
        static {steps.push("before");throw new TypeError("fail");}
        static after=steps.push("after");
    }
} catch (e) {console.log(e.name,e.message,steps.at(-1));}
