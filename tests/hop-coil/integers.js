"use strict";
function update(out, a, b, n) {
    var carry=0;
    for(var i=0;i<n;i++) {
        var next=a[i]*b[i]+carry;
        out[i]=next%7;
        carry=(next/7)|0;
    }
    return [out,i,carry];
}
function fill(a,n,x) {
    while(n--) a[n]=x;
    return [a,n];
}
function show(a,b,n) {
    console.log(JSON.stringify(update(new Array(n),a,b,n)));
}
var numbers=[1,2,3,4,5,6];
show(numbers,numbers,6);
show(numbers,numbers,0);
show([1,2,16777215,4],numbers,4);
show([1,2,16777216,4],numbers,4);
show([1,2,-10,4],numbers,4);
show([1,2,-0,4],numbers,4);
show([1,2,1.5,4],numbers,4);
show([1,2,undefined,4],numbers,4);
show([1,2,"7",4],numbers,4);
show([1,2,NaN,4],numbers,4);
show([1,2,,4],numbers,4);
show([1,2],numbers,5);
show([1,2,Infinity,4],numbers,4);
show([16777215,2,3,4],[16777215,3,4,5],4);
var alias=[2,3,4,5];
console.log(JSON.stringify(update(alias,alias,alias,4)));
var hits=0, observed=[1,2,3,4];
var changing=[1,2,{valueOf:function() {hits++; observed[3]=9;return 6;}},4];
show(observed,changing,4);
console.log(hits,observed[3]);
var out=[0,0,0,0];
var observer={valueOf:function() {console.log(out[0],out[1]); return 9;}};
console.log(JSON.stringify(update(out,[2,3,observer,5],numbers,4)));
console.log(JSON.stringify(fill(new Array(30),30,7)));
console.log(JSON.stringify(fill([],4,"v")));
console.log(JSON.stringify(fill([],0,4)));
console.log(JSON.stringify(fill([1],4,9)));
var failed=[];
Object.freeze(failed);
try {fill(failed,4,2);} catch(e) {console.log(e.name);}
Object.defineProperty(Array.prototype,"2",{configurable:true,get:function(){return 19;}});
var tmp=[1,2,,4];
var result=update([0,0,0,0],tmp,numbers,4);
delete Array.prototype[2];
console.log(JSON.stringify(result));
// An invariant address may alias the destination. Reads must observe
// committed stores. A zero-trip loop must not touch a missing element.
function accumulate(dest,source,index,n) {
    var i=0;
    while (i<n) {
        dest[i]=(dest[i]+source[index])%31;
        i++;
    }
    return dest;
}
const both=[1,3,5,7];
console.log(JSON.stringify(accumulate(both,both,0,4)));
console.log(JSON.stringify(accumulate([1,3,5,7],[2,8],1,4)));
const special=[];
Object.defineProperty(special,0,{get:function(){ console.log("read");return 4; }});
console.log(JSON.stringify(accumulate([3,6],special,0,0)));
console.log(JSON.stringify(accumulate([3,6],special,0,2)));
console.log(JSON.stringify(accumulate([9,8,7],[1,2],10,3)));
