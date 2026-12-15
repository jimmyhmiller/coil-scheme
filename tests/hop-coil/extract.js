"use strict";
const edges=[-9007199254740991,-15,-9,-4,-1,0,1,2,5,8,11,50,9007199254740991,undefined,1.5,"2",null,NaN,Infinity,-Infinity];
function hash(seed,s) {
    for(let i=0;i<s.length;i++) seed=(seed*31+s.charCodeAt(i))|0;
    return (seed*31+65536)|0;
}
function lengths(text) {
    let sum=0;
    for (let i=0;i<edges.length;i++) {
        for (let j=0;j<edges.length;j++) {
            const a=edges[i],b=edges[j];
            sum=hash(sum,text.slice(a,b));
            sum=hash(sum,text.substring(a,b));
            sum=hash(sum,text.substr(a,b));
        }
        sum=hash(sum,text.slice(edges[i]));
        sum=hash(sum,text.substring(edges[i]));
        sum=hash(sum,text.substr(edges[i]));
    }
    console.log(sum);
}
lengths("");
lengths("a\u03bb\ud83e\udd8a.pqrs");
lengths("0123456789abcdef");
function call(receiver,a,b) {
    return [receiver.slice(),receiver.slice(a),receiver.slice(a,b),
        receiver.substring(a,b),receiver.substr(a,b)];
}
const log=[];
const saved=String.prototype.slice;
function override() {log.push("override");return arguments.length;}
const first={valueOf(){log.push("first");String.prototype.slice=override;return -2;}};
const last={valueOf(){log.push("last");return 5;}};
const got=call("abcdefgh",first,last);
String.prototype.slice=saved;
console.log(JSON.stringify([got,log,call("abc",2,0)]));
const receiver={get slice(){log.push("slice");return override;},substr:override,substring:override};
console.log(JSON.stringify([call(receiver,1,4),log]));
try {call("x",{valueOf(){throw "oops";}},2);} catch(e) {console.log(e);}
console.log(JSON.stringify([1,2,3,4].slice(1,3)));
