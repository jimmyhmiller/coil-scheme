"use strict";

function update(x) {
    const prev=x++;
    const next=x--;
    const up=++x;
    const down=--x;
    console.log(typeof prev,String(prev),String(next),String(up),String(down),String(x));
}
for (const x of [0, -0, 42.5, "19", true, null, undefined, 3n, 2n**100n, {valueOf(){return 12n;}}])
    update(x);
function member(a) {
    const old=a[0]++;
    const next=--a[0];
    console.log(typeof old,String(old),String(next),String(a[0]));
}
member([3n]);
member(["9"]);
member(new BigInt64Array([6n]));
member(new Uint8Array([255]));
let calls=[];
const key={toString(){return "n";}};
function getKey(){calls.push("key");return key;}
const obj={
    get n(){calls.push("get");return {valueOf(){calls.push("convert");return 1n;}};},
    set n(value){calls.push("set "+value);}
};
function base(){calls.push("base");return obj;}
console.log(String(base()[getKey()]++),calls.join());
const bad={n:Symbol()};
try {bad.n++;} catch(e) {console.log(e instanceof TypeError,typeof bad.n);}
try {console.log([1n][0]+1);} catch(e) {console.log(e instanceof TypeError);}
