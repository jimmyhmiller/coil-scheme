"use strict";
// The only import expression is inside code compiled by direct eval.
// Its base URL is the enclosing script, even when the call is delayed.
const file = "delayed";
function load() {
    return eval("import(`../hop-modules/${file}.mjs`)");
}
load().then(first => {
    console.log(first.state, first.step());
    return load().then(second => console.log(first === second, second.state));
});
