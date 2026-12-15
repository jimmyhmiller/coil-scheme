"use strict";
function check(rx,n) {return rx.test(n);}
const values=[0,1,-1,3,9,99,-10,100,-9007199254740991,9007199254740991,0.25,-0,Infinity,NaN,"23","-12",undefined];
for(const rx of [/^\d+$/,/^([0-9]+)$/,/^-?\w+$/,/[^0-9]/,/^[^a-z]+$/,/-/,/^\D\d+$/,/\d{3}/,/^[0-4]+$/,/[0-9]?$/,/^[0-9]+$/g,/^\d+$/y,/abc/]) {
    const results=values.map(n=>[check(rx,n),rx.lastIndex]);
    console.log(JSON.stringify(results),"a1".search(rx));
}
const pad={test(a,b,c,d){return [a,b,c,d,arguments.length];}};
console.log(JSON.stringify(check(pad,9)));
pad.test=function(a,b="default",c){return [a,b,c];};
console.log(JSON.stringify(check(pad,5)));
const rx=/^\d+$/;
rx.exec=function(x){return null;};
console.log(check(rx,33));
delete rx.exec;
console.log(check(rx,33));
const log=[];
rx.lastIndex={valueOf(){log.push(1);return 0;}};
console.log(check(rx,456),log.length);
for (const pattern of [/^\d+$/, /^-?\d+$/, /^[^0-9]/, /^\0/, /^\D\d*$/]) {
    for (const input of [3, -4, "0", "-1", "\x00", "\x001", "1\x00", "", 0, -10]) {
        console.log(check(pattern,input),JSON.stringify(pattern.exec(input)));
    }
}
