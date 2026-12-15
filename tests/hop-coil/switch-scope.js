// Evaluate the key outside the block. Clauses then share one scope.
let value="outer",key,selector;
switch(key=()=>value,1) {
  case (selector=()=>value,1):
    let value="inner";
  default:
    console.log(key(),selector(),value);
}
function test(which) {
    "use strict";
    let call;
    switch(which) {
        case get():
            call=()=>later;
            break;
        case 2:
            let later=3;
        default:
            function get(){return 1;}
            call=()=>later;
    }
    try {console.log(call());} catch(e){console.log(e.name);}
}
test(1);
test(2);
test(3);
try {
    switch("outer") {
        case value: break;
        default: const value=4;
    }
} catch(e){console.log(e.name);}
function scoped(which) {
    switch(which) {
        case 0: return [typeof example,example()];
        case 1: function example(){return 7;}
    }
    return typeof example;
}
console.log(scoped(0).join(),scoped(1),scoped(2));
