"use strict";
const log=[];
function Cursor(text) {
    this.input=text;
    this.pos=0;
    this.value=0;
    this.saved=[];
}
function readToken(state,n) {
    var code,value;
    code=state.input.charCodeAt(state.pos);
    if(code!==97) return false;
    state.pos++;
    value=state.value+n;
    while (state.pos<state.input.length && state.input.charCodeAt(state.pos)===97) {
        state.pos++;
        value++;
    }
    state.value=value;
    state.saved.push(value,code);
    return true;
}
function arg(state) {log.push("arg"); state.pos++; return 3;}
function run(state) {
    const found=readToken(state,arg(state));
    log.push(found,state.pos,state.value,JSON.stringify(state.saved));
}
for(const s of ["b","aaa","ca","bb","ab"]) run(new Cursor(s));
const other=new Cursor("bba");
Object.defineProperty(other,"input",{get(){log.push("get");this.pos++;return "bba";}});
run(other);
const previous=String.prototype.charCodeAt;
String.prototype.charCodeAt=function(i){log.push("call",i);return previous.call(this,i);};
run(new Cursor("bab"));
String.prototype.charCodeAt=previous;
const error=new Cursor("");
Object.defineProperty(error,"input",{get(){log.push("throw");throw 7;}});
try {run(error);} catch(e){log.push(e);}
console.log(log.join("|"));
