// Ordinary writes evaluate their value before checking the binding.
// Compound writes also perform the operator's observable coercions.
const events = [];
function caught(run) {
    try {run(); events.push("completed");}
    catch (error) {events.push(error.name);}
}
function value() {events.push("value"); return 2;}
const x = {valueOf() {events.push("coerce"); return 1;}};
caught(() => {x = value();});
caught(() => {x += value();});
caught(() => {++x;});
caught(() => {x--;});
caught(() => {x ||= value();});
caught(() => {x &&= value();});
caught(() => {x ??= value();});
caught(() => {(x) = value();});
caught(() => {x = (() => {throw new RangeError();})();});
caught(() => {const big = 1n; big++;});
caught(() => {const big = 1n; big += value();});
caught(() => {const sym = Symbol(); sym++;});
caught(() => {y = value(); const y = 3;});
caught(() => {z = value(); let z;});
console.log(events.join(","));
events.length = 0;
function* pair() {
    try {yield value(); yield value();}
    finally {events.push("close");}
}
caught(() => {for (x of pair()) events.push("body");});
caught(() => {for (x in {a:1}) events.push("body");});
caught(() => {[x] = pair();});
caught(() => {({a:x} = {a:value()});});
function* update() {
    const local = 3;
    try {local = yield 7;}
    finally {events.push("finally");}
}
const gen = update();
console.log(gen.next().value);
caught(() => gen.next(4));
console.log(events.join(","));
