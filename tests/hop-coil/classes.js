"use strict";
var Inner="outer";
var Named=class Inner {
    constructor(a,b) { this.a=a; this.b=b; this.target=new.target; }
    get value() {return this.a+this.b;}
    set value(n) {this.a=n-this.b;}
    same() { return this.constructor===Inner; }
    static current() {return Inner;}
    sum(n) {return this.value+n;}
};
var sub=new Named(6,7);
console.log(sub.value,sub.same(),Named.current()===Named,Inner,sub.target===Named);
sub.value=16;
console.log(sub.value,sub.sum(4),sub instanceof Named,Object.keys(sub).join(","));
try {Named(1,2);} catch(e) {console.log(e instanceof TypeError);}
var Child=class Sub extends Named {
    constructor(x,y) {super(y,x); this.extra=5;}
    sum(n) {return super.sum(n)+this.extra;}
};
var child=new Child(10,20);
console.log(child.a,child.b,child.sum(2),child.target===Child,child instanceof Named,child instanceof Child);
console.log(Child.current()===Named,child.constructor===Child);
class Inherited extends Child {}
var obj=new Inherited(5,6);
console.log(Inherited.length,obj.sum(2),obj.target===Inherited,obj instanceof Inherited);
class Quad {
    constructor(a,b,c,d) { this.a=a;this.b=b;this.c=c;this.d=d; }
    sum(a,b,c,d) {return [this.a+a,this.b+b,this.c+c,this.d+d];}
}
function create(Type) {
    var one=new Type(1,2,3,4);
    var two=new Type(1,2);
    console.log(JSON.stringify(one),JSON.stringify(two));
    console.log(JSON.stringify(one.sum(5,6,7,8)),JSON.stringify(one.sum(1)));
}
create(Quad);
class Replacement { constructor(x) {return {x:x};} }
class ExtendsReplacement extends Replacement {
    constructor(x) {super(x);this.y=x+1;}
}
console.log(JSON.stringify(new ExtendsReplacement(2)));
class Forward extends Quad {constructor(){super(...arguments);}}
console.log(JSON.stringify(new Forward(1,2,3,4)));
