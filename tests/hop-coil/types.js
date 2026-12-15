function inspect(x) {
  console.log(typeof x, typeof x==="object", x && typeof x==="object", typeof x === "function");
}
inspect(null);
inspect(void 0);
inspect(0);
inspect(1);
inspect(false);
inspect("x");
inspect({});
inspect([]);
inspect(function(){});
inspect(Object);
function read(x) { return x.name; }
var count=0, foo={};
Object.defineProperty(foo, "name", {get:function(){count++; return "abc";}});
console.log(read(foo),read(foo),count);
function classify(value) {
    const name=typeof value;
    value=undefined;
    switch(name) {
        case "string":return 1;
        case "number":return 2;
        case "object":return 3;
        case "undefined":return 4;
        case "function":return 5;
        case "boolean":return 6;
        case "symbol":return 7;
        case "bigint":return 8;
    }
}
var hits=0, source={get x(){hits++;return hits===1?false:{}}};
function test(o) {var t=typeof o.x;return t==="string"||t==="object"||t==="function";}
console.log(test(source),test(source),hits);
console.log([null,undefined,false,0,"abc",NaN,{},classify,Symbol("s"),BigInt("12")].map(classify).join(","));
function checks(x) {return [Number.isInteger(x),Number.isNaN(x),typeof x].join(",");}
console.log([1,1.25,NaN,null,true,[],{},undefined].map(checks).join("|"));
var saved=Number.isInteger;
Number.isInteger=function(x){return x==="x";};
console.log(checks("x"),checks(1));
Number.isInteger=saved;
