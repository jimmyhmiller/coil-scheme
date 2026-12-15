"use strict";
const names=[];
const obj={
  value:3,
  *keys(x){yield this.value;yield x;},
  *get(){yield "get";},
  *[Symbol.iterator](){yield this.value;yield this.value+1;},
  *[names.push("key")](){yield "key";}
};
console.log([...obj.keys(91)].join(),[...obj.get()].join(),[...obj].join(),obj[1]().next().value,names.join());
console.log(obj.keys.name,obj.get.name,obj[1].name,obj[Symbol.iterator].name,Object.getPrototypeOf(obj.keys)===Object.getPrototypeOf(function*(){}));
try{new obj.keys();}catch(e){console.log(e.name);}
