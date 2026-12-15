"use strict";
const events=[];
function Input(text) {
    this.text=text;
    this.index=0;
    this.name="input";
    this.result="";
}
function token(src,offset) {
    var code,kind,value;
    var start=src.index;
    var result=Object.create(null);
    var name=src.name;
    var base=offset;
    code=src.text.charCodeAt(src.index);
    if (code===65) {
        kind="first";
        value=1;
    } else if (code===90) {
        kind="last";
        value=2;
    } else return false;
    src.index++;
    while (src.index<src.text.length&&src.text.charCodeAt(src.index)===code) {
        src.index++;
        value++;
    }
    result[name]=value+base;
    src.result=kind+":"+name+":"+result[name]+":"+start+":"+src.index;
    return true;
}
function read(src) {
    events.push(token(src,src.index+7),src.result);
}
for(const text of ["AA","B","Z","ZZZ?","", "λ"]) read(new Input(text));
const src=new Input("XAABZ");
Object.defineProperty(src,"name",{get(){events.push("name"); return "N";}});
const original=Object.create;
try {
    Object.create=function(proto){
        events.push("create",proto);
        src.index++;
        return original(proto);
    };
    read(src);
    read(src);
    read(src);
    Object.create=function(){events.push("failed");throw 42;};
    read(src);
} catch(e) {
    events.push(e);
} finally {
    Object.create=original;
}
console.log(JSON.stringify(events));
