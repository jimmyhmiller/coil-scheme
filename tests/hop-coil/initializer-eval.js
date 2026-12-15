"use strict";
let calls=0;
for(const f of [
    ()=>{ class C { a=eval("++calls; arguments;"); } return new C(); },
    ()=>{ class C { a=eval("++calls; (() => arguments)();"); } return new C(); },
    ()=>{ class C { #a=(()=>eval("++calls; arguments[0];"))(); } return new C(); },
    ()=>{ class C { static a=eval("++calls; arguments;"); } return C; },
    ()=>{ class C { static {eval("++calls; arguments;");} } return C; }
]) {
    try { f(); } catch(e) { console.log(e.name,calls); }
}
class A {
    a=eval("({arguments: 9}).arguments");
    b=eval("(function(){return arguments[1];})(4,6)");
    c=eval("new.target");
    d=(()=>eval("this.a + this.b"))();
    get foo(){return 31;}
}
const value=new A();
console.log(value.a,value.b,value.c,value.d);
class B extends A {
    inherited=eval("super.foo");
    constructor(){
        super();
        function nested(){return eval("super.foo");}
        try {nested();} catch(e) {console.log(e.name);}
    }
}
console.log(new B().inherited);
