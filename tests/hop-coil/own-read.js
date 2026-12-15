"use strict";
var check=Object.prototype.hasOwnProperty;
function store(obj,k,value) {
    if (check.call(obj,k)) {
        obj[k].push(value);
    } else {
        obj[k]=[value];
    }
}
var data={};
for(var i=0;i<33;i++) store(data,"a"+(i%3),i);
console.log(JSON.stringify(data));
var touched=[];
Object.defineProperty(data, "b", {get:function() {touched.push("get"); return touched;}});
store(data,"b",7);
var x={toString:function() {touched.push("key"); return "b";}};
store(data,x,11);
console.log(JSON.stringify(touched));
var inherited=Object.create({item:[5]});
store(inherited,"item",2);
console.log(JSON.stringify(inherited.item));
check=function(name){ this[name]=[1]; return "yes"; };
store(data,"a0",3);
console.log(JSON.stringify(data.a0));
check=Object.prototype.hasOwnProperty;
var nothing={prop:undefined};
try {store(nothing,"prop",12);} catch(e){console.log(e.name);}
