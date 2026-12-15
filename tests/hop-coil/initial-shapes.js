"use strict";
const events=[];
class Packet {
    constructor(source,value) {
        this.source=source;
        this.trail=[];
        this.payload=value;
        this.active=true;
        this.parent=null;
    }
    describe(){return [this.source,this.payload,this.active,this.trail];}
}
function report(row) {
    console.log(JSON.stringify([row.describe(),row instanceof Packet,Object.keys(row),events]));
}
const first=new Packet("one",1);
first.trail.push(1);
report(first);
report(new Packet("two",2));
class Special extends Packet {
    set payload(x) {events.push("derived",x);this.trail.push(x);}
    get payload() {return this.trail[0];}
}
report(new Special("three",3));
report(Reflect.construct(Packet,["four",4],Special));
Object.defineProperty(Packet.prototype,"payload",{
    set(value) {events.push("set",value,this.source,!!this.trail,this.active);this.trail.push(value);},
    get() {return this.trail.length;},
    configurable:true
});
report(new Packet("five",5));
report(first);
delete Packet.prototype.payload;
report(new Packet("six",6));
class Item {
    constructor(a,b,c) {
        this.identifier=a;
        this.quantity=b;
        this.limits=[a,b,c];
    }
}
function item(n) {return new Item(n,n+1,n+2);}
console.log(JSON.stringify(item(17)),JSON.stringify(item(37)));
Object.defineProperty(Item.prototype,"quantity",{value:0,writable:false});
try {console.log(item(3));} catch(e){console.log(e.name);}
class Pair {
    constructor(a,b){this.alpha=a;this.beta=b;}
}
console.log(JSON.stringify(new Pair(1,2)));
const base={set alpha(v){events.push("base",v);Object.freeze(this);}};
Object.setPrototypeOf(Pair.prototype,base);
try {new Pair(4,5);} catch(e){console.log(e.name,JSON.stringify(events));}
class Wide {
    constructor(v) {
        this.a=v; this.b=v; this.c=v; this.d=v; this.e=v; this.f=v; this.g=v; this.h=v;
    }
}
console.log(JSON.stringify(new Wide("all")));
class Duplicate {
    constructor(a,b) {this.x=a;this.y=a;this.x=b;}
}
console.log(JSON.stringify(new Duplicate(2,3)));
