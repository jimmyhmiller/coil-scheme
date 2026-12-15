"use strict";
function* series(x) {
    var y=yield x;
    yield y*2;
    return x+2;
}
let seq=series(3);
console.log(JSON.stringify(seq.next()));
console.log(JSON.stringify(seq.next(4)));
console.log(JSON.stringify(seq.next()));
console.log(JSON.stringify(seq.next()));
async function increment(x) {
    const y=await Promise.resolve(x);
    return y+1;
}
increment(4).then(function(x){console.log(x);});
console.log("first");
