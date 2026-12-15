"use strict";
let calls=0;
function sample(row,key) {
    for(let j=0;j<3;j++) {
        const present=key in row;
        const value=row[key];
        console.log(present,value,Object.prototype.hasOwnProperty.call(row,key),calls);
    }
}
const root=Object.create(null);
const middle=Object.create(root);
const row=Object.create(middle);
const key="field";
sample(row,key);
root.field=1;
sample(row,key);
delete root.field;
sample(row,key);
Object.defineProperty(middle,key,{
    configurable:true, get(){calls++;return this===row?3:4;}
});
sample(row,key);
delete middle.field;
sample(row,key);
Object.setPrototypeOf(root,{field:5});
sample(row,key);
Object.setPrototypeOf(middle,null);
sample(row,key);
row[key]=6;
sample(row,key);
delete row[key];
sample(row,key);
Object.setPrototypeOf(row,null);
sample(row,key);
Object.setPrototypeOf(row,middle);
sample(row,"0");
// Arrays have indexed contents that do not appear in the named shape.
const array=[7];
Object.setPrototypeOf(array,null);
Object.setPrototypeOf(row,array);
sample(row,"0");
sample(row,"length");
Object.setPrototypeOf(row,middle);
sample(row,"0");
Object.setPrototypeOf(middle,array);
sample(row,"0");
Object.setPrototypeOf(middle,null);
// Same length and final character collide in the computed property table.
middle.other=8;
for(const name of ["other","alter","other","alter","",key]) sample(row,name);
function indexed(s,i) { return s[i]; }
function captured(i) { return s=>s[i]; }
for(const i of [-1,0,1,2,3,4,5,6]) {
    const s="a\x00é漢😀";
    console.log(JSON.stringify([indexed(s,i),captured(i)(s)]));
}
