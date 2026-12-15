"use strict";
function show(v) {console.log(JSON.stringify(v));}
function copy(a) {return a.slice(1,-1);}
function map(a) {return a.map((x,i)=>x+i);}
function filter(a) {return a.filter(x=>x%2);}
function concat(a) {return a.concat([8,9]);}
function splice(a) {return a.splice(1,2,7);}
function test(a) {
    show([copy(a),map(a),filter(a),concat(a),splice(a),a]);
}
test([1,2,3,4]);
test([1,,3,,5]);
const log=[];
function Result(n) {
    log.push("created "+n);
    this.received=n;
}
Object.defineProperty(Result.prototype,"0",{set(){log.push("setter");},configurable:true});
const spec={};
Object.defineProperty(spec,Symbol.species,{get(){log.push("species");return Result;}});
const x=[3,7,,2,6];
Object.defineProperty(x,"constructor",{get(){log.push("constructor");return spec;}});
test(x);
show(log);
const normal=Object.getOwnPropertyDescriptor(Array,Symbol.species);
Object.defineProperty(Array,Symbol.species,{get(){return Result;}});
test([1,2,3,4]);
Object.defineProperty(Array,Symbol.species,normal);
test([1,2,3,4]);
const old=Array.prototype.constructor;
Array.prototype.constructor=spec;
show(copy([1,2,3,4]));
Array.prototype.constructor=old;
const bad=[1,2,3,4];
bad.constructor={};
bad.constructor[Symbol.species]=3;
for(const op of [copy,map,filter,concat,splice]) {
    try {show(op(bad));} catch(e) {console.log(e.name);}
}
const changed=[1,2,3];
changed.constructor={};
changed.constructor[Symbol.species]=function(n) {
    changed.length=1;
    return new Array(n);
};
show(copy(changed));
const dense=[1,2,3];
dense[Symbol.isConcatSpreadable]=false;
const like={length:2,0:"a",1:"b"};
like[Symbol.isConcatSpreadable]=true;
show([0].concat(dense,like));
const observed=[1,2,3];
Object.defineProperty(observed,1,{get(){delete observed[2];return 20;},configurable:true});
show([observed.slice(), observed]);
show(Array[Symbol.species]===Array);
