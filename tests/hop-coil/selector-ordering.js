"use strict";
function orderBy(fields) {
    return (left,right)=>{
        for(const field of fields) {
            let c;
            if(field==="count") c=right.n-left.n;
            else c=left.title<right.title?-1:left.title>right.title?1:0;
            if(c!==0) return c;
        }
        return 0;
    };
}
function byNames(fields) {
    return (x,y)=>{
        for(const field of fields) {
            const result=x[field]-y[field];
            if(result) return result;
        }
        return 0;
    };
}
const rows=Array.from({length:48},(_,i)=>({n:i%4,title:["b","a","𝔖","\uE000"][i%4],id:i}));
function display(items) { console.log(items.map(x=>x.id).join()); }
function sorted(items,fields){ return items.sort(orderBy(fields)); }
for(const fields of [["count"],["other","count"],["a","b","c"],[]]) display(sorted(rows.slice(),fields));
display(rows.slice().reverse().sort(byNames(["n","id"])));
display(sorted([{id:1,n:Infinity,title:"b"},{id:2,n:Infinity,title:"a"}],["count","title"]));
display(sorted([{id:1,n:"3"},{id:2,n:"22"}],["count"]));
display(sorted([{id:1,title:3},{id:2,title:"22"}],["title"]));
let count=0;
const trick=[{id:0,n:2,get title(){count++;return "z";}},{id:1,n:2,title:"a"}];
console.log(sorted(trick,["count","title"])[0].id,count>0);
count=0;
const other=[{id:0,n:2,get title(){count++;throw Error("unexpected");}},{id:1,n:3,title:"a"}];
console.log(sorted(other,["count","title"])[0].id,count);
const proxy=new Proxy({id:2,n:2},{get(t,k){count++;return t[k];}});
console.log(sorted([proxy,{id:3,n:4}],["count"])[0].id,count>0);
const fields=["count"];
count=0;
fields[Symbol.iterator]=function*(){count++;yield "title";};
console.log(sorted(rows.slice(),fields)[0].id,count>0);
const prototype=Object.getPrototypeOf([][Symbol.iterator]());
count=0;
prototype.return=function(){count++; return {};};
const v=sorted(rows.slice(),["title"])[0].id;
delete prototype.return;
console.log(v,count>0);
const custom=[{title:"a"},{title:"b"}];
const log=[];
Object.defineProperty(custom,"sort",{get(){log.push("get");return function(fn){
    log.push("call");return fn(this[0],this[1]);};}});
function args(){log.push("argument");return ["title"];}
console.log(custom.sort(orderBy(args())),log.join());
let visits=0;
function observing(keys) {
    return (a,b)=>{
        for(const key of keys) {
            visits++;
            const v=a[key]-b[key];
            if(v) return v;
        }
        return 0;
    };
}
console.log(rows.slice().sort(observing(["n"]))[0].id,visits>0);
const a=[undefined,3,,2];
console.log(sorted(a,[]).join(),Object.keys(a).join());
