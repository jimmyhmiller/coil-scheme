"use strict";
function digits(box, text, n) {
    var i=0, j=0;
    while (i<n) {
        box.data[j++]=+text.charAt(i++);
    }
    return box.data;
}
function codes(output,text,n) {
    for(var i=0;i<n;i++)
        output[i]=text.charCodeAt(i)+1;
    return output;
}
function show(s,n) {
    console.log(JSON.stringify(digits({data:[]},s,n)));
    console.log(JSON.stringify(codes([],s,n)));
}
show("123456789012345678901234",24);
show("0123456789",10);
show("83.11 76\u00a02",11);
show("12\u0000\ud83d\ude00x",8);
var target=[1,2], observed=0;
var box={get data(){observed++;return target;}};
console.log(JSON.stringify(digits(box,"42",2)),observed);
var saved=String.prototype.charAt;
String.prototype.charAt=function (i) { observed++;return ""+(9-i); };
console.log(JSON.stringify(digits({data:[]},"433",3)),observed);
String.prototype.charAt=saved;
Object.defineProperty(String.prototype,"charAt",{
  get:function(){observed++;return saved;}, configurable:true
});
console.log(JSON.stringify(digits({data:[]},"234",3)),observed);
Object.defineProperty(String.prototype,"charAt",{value:saved,writable:true,configurable:true});
var sparse=[];
Object.defineProperty(sparse,1,{set:function (n) {observed+=n;}, configurable:true});
console.log(JSON.stringify(digits({data:sparse},"567",3)),observed);
const a=[1,2,3];
Object.freeze(a);
try { digits({data:a},"987",3); } catch(e) {console.log(e.name,a.join(" "));}

// An unsuccessful numeric conversion must resume with the completed
// prefix, preserving both induction variables and any existing suffix.
function transfer(output,s,from,through,j) {
    var i=from;
    for(;i<=through;) output[j++]=+s.charAt(i++);
    return [i,j,output,output.length];
}
function check(output,s,from,end,dest) {
    console.log(JSON.stringify(transfer(output,s,from,end,dest)));
}
check([1,2,3,4,5,6],"x9a ",1,3,2);
check([10,11],"12345a78",1,7,2);
check([],"0123456789",5,4,0);
check([13],"1234",0,4,3);
check([1],"123",0,2,0);
check([20,21,22],"12345678901",1,9,1);
check([],"1",0,0,0);
check([],"123",-1,2,0);
check([],"123",-1,3,1);
const inherit=Object.create(Array.prototype);
let note="";
Object.defineProperty(inherit,"1",{set(x){note+=this.length+"="+x;}});
const inheritor=[];
Object.setPrototypeOf(inheritor,inherit);
check(inheritor,"1234",0,3,0);
console.log(note);
const fixed=[];
Object.defineProperty(fixed,"length",{writable:false});
try {check(fixed,"1234",0,3,0);} catch(e) {console.log(e.name,fixed.length);}
