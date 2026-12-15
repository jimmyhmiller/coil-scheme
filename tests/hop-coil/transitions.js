"use strict";
function store(target,value) {target.field=value; return target.field;}
function item(proto,value) {
    var o=Object.create(proto);
    var v=store(o,value);
    return [v,o.field,Object.keys(o).join(",")];
}
var base={}, proto=Object.create(base), calls=0;
console.log(JSON.stringify(item(proto,1)),JSON.stringify(item(proto,2)));
Object.defineProperty(base,"field",{configurable:true,
    get:function(){return this.actual;},
    set:function(v){this.actual=v*2;calls++;}
});
console.log(JSON.stringify(item(proto,3)),JSON.stringify(item(proto,4)),calls);
delete base.field;
console.log(JSON.stringify(item(proto,5)),JSON.stringify(item(proto,6)),calls);
console.log(JSON.stringify(item(null,7)),JSON.stringify(item(null,8)));
var old={start:true};
console.log(store(old,10),store(old,11),JSON.stringify(old));
delete old.field;
console.log(store(old,15),JSON.stringify(old));
function Record(a,b) {
    this.a=a;
    this.b=b;
    this.c=a+b;
    this.d=this.c;
    this.e=this.c*2;
}
function create(a) { return new Record(a,a+1); }
for(var j=0;j<5;j++) console.log(JSON.stringify(create(j)));
// Identical key sequences may use different inline capacities. Switch
// between them at the same sites and keep old children live across GC.
var t={},u={a:0,b:0,c:0,d:0,e:0,f:0};
t.a=0;t.b=0;t.c=0;t.d=0;t.e=0;t.f=0;
function replace(o,key,v) {o.a=v; o[key]=v; o.f=v; return [o.a.i,o[key].i,o.f.i];}
for(var i=0;i<16;i++) {
    var record=i%2?t:u;
    console.log(replace(record,"b",{i:i}).join(","));
}
console.log(JSON.stringify(t),JSON.stringify(u));

// Returning to a smaller shape after overflow must still use its backing
// vector. A deleted field comes back after all the surviving fields.
function cycle(o,n) {
  for(let j=0;j<n;j++) {
    delete o.b;
    o.b=j;
    delete o.a;
    o.a=j+1;
  }
  return [Object.keys(o),o.b,o.a,o.e];
}
var expanded={};
expanded.a=1;expanded.b=2;expanded.c=3;expanded.d=4;expanded.e=5;
console.log(JSON.stringify(cycle(expanded,4096)));
delete expanded.c;
delete expanded.d;
delete expanded.e;
console.log(JSON.stringify(cycle(expanded,48)));
console.log(JSON.stringify(cycle({a:1,b:2},7)));
var observed={a:1,b:2,c:3,d:4,e:5};
for(let k=0;k<24;k++) {
    Object.defineProperty(observed,"c",{configurable:true, enumerable:k%2===0, writable:true, value:k});
    if(k%7===0) console.log(JSON.stringify(observed));
    delete observed.b;
    observed.b=k;
}
console.log(JSON.stringify(observed));

// Write guards are shared across sites. Installing a descriptor must
// invalidate every prior addition, including computed property sites.
function assignDirect(obj, n) { obj.points=n; }
function assignComputed(obj, name, n) { obj[name]=n; }
function writeBoth(parent, name) {
    const x=Object.create(parent), y=Object.create(parent);
    try {assignDirect(x,7);} catch(e) {console.log("direct",e.name);}
    try {assignComputed(y,name,8);} catch(e) {console.log("computed",e.name);}
    console.log(x.points,y[name],JSON.stringify(x),JSON.stringify(y));
}
const parentOne={points:0};
writeBoth(parentOne,"points");
writeBoth({other:5},"points");
Object.freeze(parentOne);
writeBoth(parentOne,"points");
const parentTwo={};
writeBoth(parentTwo,"points");
Object.defineProperty(parentTwo,"points",{get:function(){return this.x;},set:function(n){this.x=n+2;}});
writeBoth(parentTwo,"points");
const arrayBase=[5,6];
writeBoth(arrayBase,"0");
writeBoth(arrayBase,"length");
Object.freeze(arrayBase);
writeBoth(arrayBase,"0");
writeBoth(arrayBase,"length");
