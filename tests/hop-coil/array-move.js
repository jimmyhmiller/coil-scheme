"use strict";
function display(a) {
    console.log(JSON.stringify(a),Object.keys(a).join(","),a.length);
}
for(const row of [[],[1],[,2,,4,5],[undefined,3,4,5,6]]) {
    console.log(row.shift());
    display(row);
    console.log(row.unshift("a","b"));
    display(row);
    display(row.splice(1,1,2,3,4));
    display(row);
    display(row.splice(-3,3));
    display(row);
}
const p=Object.create(Array.prototype);
p[0]="zero";
p[2]="two";
const array=[,1,,3];
Object.setPrototypeOf(array,p);
console.log(array.shift());
display(array);
const events=[];
const source=[1,2,3];
Object.defineProperty(source,"0",{get:function(){events.push("read");return 40;},
                                   set:function(x){events.push(x);}});
console.log(source.shift(),events.join(","),source.length,source[1]);
const generic={0:10,1:11,length:2};
console.log(Array.prototype.shift.call(generic),generic.length,generic[0]);
for(const v of [Object.freeze([]),Object.freeze([1,2])]) {
    try {v.shift();} catch(e) {console.log(e.name);}
}
const data=[1,2,3];
const adjust={valueOf:function(){ data.length=1;return 0; }};
display(data.splice(adjust,1,4));
display(data);
