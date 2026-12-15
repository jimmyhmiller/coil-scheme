"use strict";
var sym=Symbol("s");
var o=Object.fromEntries([["a",1],["__proto__",2],["a",3],[sym,"ok"]]);
console.log(o.a,o.__proto__,o[sym],Object.getPrototypeOf(o)===Object.prototype);
console.log(Reflect.ownKeys(o).length,Reflect.ownKeys(o)[2]===sym);
try {Reflect.ownKeys("a");} catch(e){console.log(e.name);}
var source={};
source[Symbol.iterator]=function(){
    return {
        next:function(){return {done:false,value:0};},
        return:function(){console.log("closed");return {};}
    };
};
try { Object.fromEntries(source); } catch(e) { console.log(e.name); }
console.log(JSON.stringify(Object.fromEntries(new Map([["x",1],["y",2]]))));
