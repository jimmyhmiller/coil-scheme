"use strict";
function follow(links,values,index,n) {
    let sum=0;
    for(let i=0;i<n;i++) {
        index=links[index];
        sum=(sum+values[index])|0;
    }
    return [index,sum];
}
function change(links,reads,index,n) {
    let sum=0;
    for(let i=0;i<n;i++) {
        const target=reads[index];
        const old=links[target];
        links[target]=index;
        index=target;
        sum=(sum+old)|0;
    }
    return [index,sum,links];
}
// The two reads converge to one address, after the first iteration.
function converge(table,x,y,n) {
    let sum=0;
    for(let i=0;i<n;i++) {
        const left=table[x], right=table[y];
        sum=(sum+left*4+right)|0;
        table[right]=x;
        x=right;
        y=right;
    }
    return [sum,x,y,table];
}
function rotate(table,p,rounds,count) {
    let hash=0;
    for(let i=0;i<rounds;i++) {
        for(let j=0;j<count;j++) {
            const q=table[p];
            table[q]=p;
            hash=(hash+q)|0;
            p=q;
        }
    }
    return [p,hash,table];
}
function replace(table,index,choice,n) {
    for(let i=0;i<n;i++) {
        const value=table[index];
        table[index]=choice;
        index=value;
    }
    return [index,table];
}
const link=[1,2,3,0],a=[7,9,13,15];
for(const n of [0,1,2,5,31]) {
    console.log(JSON.stringify(follow(link,a,0,n)));
    const t=link.slice();
    console.log(JSON.stringify(change(t,t,0,n)),JSON.stringify(change(link.slice(),link,0,n)));
    console.log(JSON.stringify(converge(link.slice(),0,2,n)));
    console.log(JSON.stringify(rotate(link.slice(),0,3,n)));
}
console.log(JSON.stringify(replace(link.slice(),0,4,8)),JSON.stringify(replace(link.slice(),0,1,6)));
for(const x of [-1,4,1.5,"2",null,4294967296]) {
    const t=link.slice();
    t[2]=x;
    console.log(JSON.stringify(follow(t,a,0,3)),JSON.stringify(follow(link,a,x,2)));
}
const sparse=[1,,0], events=[];
Object.setPrototypeOf(sparse,{get 1(){events.push("get");return 2;}});
console.log(JSON.stringify(follow(sparse,a,0,5)),events.join(","));
const exotic=link.slice();
Object.defineProperty(exotic,"0",{get(){events.push("zero");return 1;}});
console.log(JSON.stringify(follow(exotic,a,0,5)),events.join(","));
try { rotate(Object.freeze(link.slice()),0,1,2); } catch(e){console.log(e.name);}
