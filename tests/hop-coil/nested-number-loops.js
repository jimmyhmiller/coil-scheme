'use strict';
// A module wrapper has local procedures and checked lexical bindings.
// A failed speculative guard must run every original read in order.
function run(n, a, b) {
    function transform(rows, size, delta) {
        for (let j=0; j<size; j++) {
            const item = rows[j];
            item.x = Math.sqrt(item.x * item.x + delta);
            item.y = item.x + item.y;
        }
    }
    const steps = n;
    const input = [a,b];
    for (let i=0; i<steps; i++) transform(input, input.length, 1.25);
    console.log(a.x, a.y, b.x, b.y);
}
const pair = () => ({ x:2, y:4 });
run(5, pair(), pair());
const shared = pair();
run(4, shared, shared);
const seen = [];
let current = 2;
const observed = { get x() { seen.push('get'); return current; },
                   set x(v) { seen.push('set'); current = v; }, y:0 };
run(2, observed, pair());
console.log(seen.join());
const math = Math;
let reads = 0;
Object.defineProperty(globalThis, 'Math', {
    configurable:true,
    get() { reads++; return math; }
});
run(3, pair(), pair());
console.log('reads',reads);
Object.defineProperty(globalThis,'Math',{configurable:true,writable:true,value:math});
function early(n) {
    function step(data) { data[0].x = data[0].x + 1; }
    for (let i=0; i<n; ++i) step(later);
    const later = [pair()];
    console.log(later[0].x);
}
early(0);
try { early(1); } catch(e) { console.log(e.name); }
