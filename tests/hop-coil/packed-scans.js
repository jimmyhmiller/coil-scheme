"use strict";
// The inner recurrence reads both the entry value and snapshots of
// earlier assignments. Each outer pass must see the previous final pair.
function scan(xs, ys, rounds) {
    let total = -0, prior = 0.5;
    for (let pass = 0; pass < rounds; pass++) {
        for (let i = 0; i < xs.length; i++) {
            const before = total;
            total += xs[i] * ys[i];
            prior = prior / 2 + before;
            total -= prior / 4;
        }
    }
    return [total, prior, Object.is(total, -0)].join();
}
const a = [1.25, 2, -0, -1, 4.5];
for (const rounds of [0, 1, 3, 4, 8]) {
    console.log(scan(a, a, rounds), scan([], [], rounds));
    console.log(scan(a, new Float64Array(a), rounds));
}
console.log(scan(a, [1, 2], 6), scan(a, [1, 2, , 3, 4], 6));
console.log(scan([NaN, Infinity], [0, -0], 5));
// A failed probe must not observe a getter or perform a conversion.
// Either can change the next read, even on an earlier operand.
let calls = 0;
const b = a.slice();
b[1] = {valueOf() { b[3] = ++calls; return 1; }};
console.log(scan(b, a, 6), calls);
Object.defineProperty(a, 2, {get() { b[4] = ++calls; return -2; }});
console.log(scan(b, a, 5), calls);
const proxy = new Proxy(b, {get(t, k) { calls++; return t[k]; }});
console.log(scan(proxy, b, 5), calls);
// Conditional writes cannot be promoted as unconditional reductions.
function extremes(xs, rounds) {
    let low = Infinity, high = -Infinity;
    for (let r = 0; r < rounds; r++) {
        for (let i = 0; i < xs.length; i++) {
            const v = xs[i];
            if (v < low) low = v;
            if (v > high) high = v;
        }
    }
    return [low,high].join();
}
console.log(extremes([-42.25, 17, 1.5, 30, -52.5], 6), extremes([], 6));
// Native min/max must propagate NaN and choose the right signed zero
// independent of operand order. A changed Math method invalidates the guard.
function bounds(xs, rounds) {
    let lo = 1, hi = -1;
    for (let r = 0; r < rounds; r++) {
        for (let i = 0; i < xs.length; i++) {
            lo = Math.min(lo, xs[i]);
            hi = Math.max(hi, xs[i]);
        }
    }
    return [lo, hi, 1 / lo, 1 / hi].join();
}
for (const data of [[0, -0], [-0, 0], [-0], [0], [NaN, 3], [1.5, NaN], [3.25, -4.75]]) {
    console.log(bounds(data, 5), bounds(new Float64Array(data), 5));
}
const original = Math.min;
Math.min = (x, y) => { calls++; return y; };
console.log(bounds([0, 2.75, -0, 7], 6), calls);
Math.min = original;
// Distinct local definitions capture their own variables. The first
// helper is recursive with a statically bounded offset from i.
function series(xs, scale, rounds) {
    function term(at, end) {
        if (at >= end) return 0;
        return xs[at] * scale + term(at + 1, end);
    }
    let value = 0;
    for (let pass = 0; pass < rounds; pass++) {
        for (let i = 0; i + 1 < xs.length; i += 2) value += term(i, i + 2);
    }
    return value;
}
function series2(xs, scale, rounds) {
    function term(at) { return xs[at] - scale; }
    let value = 0;
    for (let pass = 0; pass < rounds; pass++) {
        for (let i = 0; i < xs.length; i++) value += term(i);
    }
    return value;
}
for (const data of [[0, 1, -1.5, 2.5], [1, 2], [3], []]) {
    console.log(series(data, 1.25, 6), series2(data, 2.25, 6));
}
