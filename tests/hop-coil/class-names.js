"use strict";
function errorName(f) {
    try { f(); return "none"; } catch(e) { return e.name; }
}
class Declaration {
    static self() { return Declaration; }
    static replace() { Declaration=42; }
}
const first=Declaration;
Declaration=3;
console.log(first.self()===first,errorName(()=>first.replace()),Declaration);
let shadow=class {};
console.log(errorName(()=>class shadow extends shadow {}),errorName(()=>class shadow { [shadow]() {} }));
const Alias=class Named {
    ["constructor"](){return Named;}
    static read(){return Named;}
};
console.log(Alias.name,Alias.read()===Alias,new Alias().constructor()===Alias);
const A=class {static initial=this.name;};
let B;
B=class {static initial=this.name;};
let count=0;
const key={toString(){count++;return "computed";}};
const token=Symbol("name");
const obj={
    member:class {static initial=this.name;},
    [token]:class {static initial=this.name;},
    [key]:class {static initial=this.name;}
};
class Holder {
    inner=class {static initial=this.name;};
    static [key]=class {static initial=this.name;};
    [token]=class {static initial=this.name;};
    #p=class {static initial=this.name;};
    get(){return this.#p;}
    hidden=class {static {delete this.name;}};
}
const a=new Holder(),b=new Holder();
console.log(A.initial,B.initial,obj.member.initial,obj[token].initial,obj.computed.initial);
console.log(a.inner.initial,Holder.computed.initial,b[token].initial,a.get().initial);
console.log(a.inner.name,Holder.computed.name,a[token].name,a.get().name,count);
console.log(Object.hasOwn(a.hidden,"name"));
const [X=class {static initial=this.name;}]=[];
console.log(X.name,X.initial);
