"use strict";
function pair(a,b) {return {a,b};}
function norm(v) {return Math.sqrt(v.a*v.a+v.b*v.b);}
function score(data) {
    let sum=0;
    for(let i=0;i+1<data.length;i++) {
        const current=pair(data[i],data[i+1]);
        sum+=norm(current);
    }
    return sum;
}
function extrema(state,xs,i,end) {
    if(i>=end) return state;
    const value=xs[i];
    return extrema({small:Math.min(value,state.small),large:Math.max(state.large,value)},xs,i+1,end);
}
function distances(values) {
    let total=0;
    for(let i=0;i+4<=values.length;i+=4) {
        const bounds=extrema({small:values[i],large:values[i]},values,i+1,i+4);
        total+=bounds.large-bounds.small;
    }
    return total;
}
for(const a of [[],[1],[1,2,3],[2,4,5,1],[5,-3,1.5,2.25,0,-0,1,35,9],[3,NaN,12,5],[0,1,Infinity,3]]) {
    console.log(score(a),distances(a));
}
const events=[];
const source=[3,4,{valueOf(){events.push("coerce");return 5;}},12];
console.log(score(source),events.join());
const empty=[1,,3,4];
Object.setPrototypeOf(empty,{get 1(){events.push("hole");return 2;}});
console.log(score(empty),events.join());
const first=Math.sqrt;
Math.sqrt=x=>{events.push("sqrt");return first(x)+1;};
console.log(score([3,4,5]),events.join());
Math.sqrt=first;
const min=Math.min;
Object.defineProperty(Math,"min",{configurable:true,get(){events.push("min");return min;}});
console.log(distances([5,2,4,3]),events.join());
Object.defineProperty(Math,"min",{value:min,writable:true,configurable:true});
function capture(data,visit) {
    let total=0;
    for(let i=0;i+1<data.length;i++) {
        let p=pair(data[i],data[i+1]);
        visit(p);
        total+=p.a+p.b;
    }
    return total;
}
const keep=[];
console.log(capture([3,4,5],p=>{p.a++;keep.push(p);}),keep.length,keep[0]!==keep[1]);
