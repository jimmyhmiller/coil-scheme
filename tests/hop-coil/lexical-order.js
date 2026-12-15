// A call can read or write a later global via a closure. The declaration
// stays at its source position even with a literal or function initializer.
function report(f) {
    try {console.log("result",f());}
    catch (err) {console.log(err.name);}
}
function read() {return x;}
function write() {x=1;}
function use() {return fn();}
function typeofLater(){return typeof y;}
function preinit() {return created === null;}
report(read);
report(write);
report(use);
report(typeofLater);
report(preinit);
let x;
const y = 4;
const fn = () => y;
const created = null;
report(read);
report(write);
report(read);
report(use);
report(typeofLater);
report(preinit);
let result;
report(() => {[result = future] = [];});
report(() => {[future] = [99];});
let future = 10;
console.log(result,future);
report(() => {const own = own;return own;});
