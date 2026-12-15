"use strict";
class Pair {
    constructor(x,y) {
        this.data=[x,y];
        this.meta={name:"pair"};
    }
    get first() {return this.data[0];}
    get name() {return this.meta.name;}
    get raw() {return this.data;}
}
function project(x) {
    return [x.name,x.first,x.raw[1]].join("/");
}
const p=new Pair(4,5), q=new Pair(7,8);
console.log(project(p),project(q));
const getter=Object.getOwnPropertyDescriptor(Pair.prototype,"first").get;
console.log(getter.call(q),getter.name);
let count=0;
Object.defineProperty(Pair.prototype,"first",{get(){++count;return this.data[1];}});
console.log(project(p),project(q),count);
Object.defineProperty(Pair.prototype,"first",{get:getter});
console.log(project(p),project(q),count);
const alternate={
    get name(){return "other";},
    get first(){return -1;},
    get raw(){return [1,2];}
};
Object.setPrototypeOf(q,alternate);
console.log(project(q),project(p));
Object.defineProperty(p,"first",{get(){++count;return "shadow";},configurable:true});
console.log(project(p),count);
delete p.first;
console.log(project(p));
const saved=p.data;
Object.defineProperty(p,"data",{get(){++count;return saved;}});
console.log(project(p),project(p),count);
const trace=[];
const proxy=new Proxy(p,{get(t,k,r){trace.push(k);return Reflect.get(t,k,r);}});
console.log(project(proxy),trace.join());
p.meta=null;
try {project(p);} catch(e) {console.log(e.name);}
