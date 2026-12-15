"use strict";
const events=[];
function Reader(text) {
    this.text=text;
    this.index=0;
    this.seen=0;
    this.value=0;
}
function alpha(state) {
    var ch,prev;
    ch=state.text.charCodeAt(state.index);
    if(ch!==97) return false;
    prev=state.index;
    while (state.index<state.text.length&&state.text.charCodeAt(state.index)===97) {
        state.index++;
        state.seen+=1;
    }
    state.value=state.index-prev;
    return false;
}
function beta(state) {
    var ch,prev;
    ch=state.text.charCodeAt(state.index);
    if(ch!==98) return false;
    prev=state.index;
    while (state.index<state.text.length&&state.text.charCodeAt(state.index)===98) {
        state.index++;
        state.seen+=2;
    }
    state.value+=state.index-prev;
    return true;
}
function test(state) {
    if(alpha(state)||beta(state)) state.value++;
    events.push(state.index,state.seen,state.value);
}
for(const s of ["ba","z","aab","a","zz","ab","x","","\u0123"]) test(new Reader(s));
const reader=new Reader("zz");
let t=0;
Object.defineProperty(reader,"text",{get(){
    events.push("get",++t);
    return t===1?"z":"b";
}});
test(reader);
const before=String.prototype.charCodeAt;
let n=0;
String.prototype.charCodeAt=function(i){
    events.push("call",++n);
    if(n===2) return 98;
    return before.call(this,i);
};
test(new Reader("zz"));
String.prototype.charCodeAt=before;
test(new Reader("zz"));
console.log(JSON.stringify(events));
