"use strict";
const obj={};
obj.direct = function() {};
obj.arrow = () => 1;
obj["method"] = (function() {});
obj.named = function internal() {};
obj.C = class {};
let a,b,c;
a = function() {};
b = () => {};
c = (class {});
console.log([obj.direct, obj.arrow, obj.method, obj.named, obj.C, a, b, c].map(fn => fn.name).join("|"));

// A computed name is evaluated once and applies only to newly created,
// anonymous functions. It must not make an ordinary function a method.
let count = 0;
const key = Symbol("action");
const other = function shared() {};
const fields = {
    [key]: () => 1,
    [Symbol.iterator]: (function() {return 2;}),
    ["explicit"]: function kept() {},
    [++count]: function() {this.value = 3;},
    ["copy"]: other,
};
console.log(fields[key].name, fields[Symbol.iterator].name,
            fields.explicit.name, fields[1].name, new fields[1]().value,
            fields.copy.name, fields.copy === other, count);
