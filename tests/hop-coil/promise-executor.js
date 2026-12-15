"use strict";
new Promise(function(resolve,reject) {
    console.log(arguments.length,this===undefined);
    resolve(1);
}).then(console.log);
new Promise(function(resolve,reject) {
    console.log(arguments[0]===resolve,arguments[1]===reject,arguments[2]);
    resolve(2);
}).then(console.log);
new Promise(function(resolve,...rest) {
    console.log(rest.length,typeof rest[0]);
    resolve(3);
}).then(console.log);
new Promise(function(resolve,reject=42) {
    console.log(typeof reject,arguments.length);
    resolve(4);
}).then(console.log);
const Original=Promise;
try {
    globalThis.Promise=function(executor) {
        console.log(executor.length);
        executor(1,2,3);
    };
    new Promise(function(a,b) { console.log(a,b,arguments.length); });
} finally {globalThis.Promise=Original;}
