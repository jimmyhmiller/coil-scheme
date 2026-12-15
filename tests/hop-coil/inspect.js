"use strict";
const inspect=require("node:util").inspect;
var calls=0;
const obj={a:3,get b(){calls++;return "abc";},get child(){return {value:true};},set x(n){}};
console.log(inspect(obj));
console.log(inspect(obj,{getters:true}),calls);
console.log(inspect(obj,{getters:true,depth:0,breakLength:45}),calls);
console.log(inspect({plain:"I'm here", "a b":null,n:-0,list:[1,,false]}));
