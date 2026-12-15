"use strict";
function mark(flags) {
    let visited = 0;
    for (let i = 1; i < flags.length; i++) {
        if (flags[i]) continue;
        visited++;
        for (let j = i * 2; j < flags.length; j += i) flags[j] = true;
    }
    console.log(visited, flags.join());
}
function count(bins, indices) {
    for (let i = 0; i < indices.length; i++) {
        const bucket = indices[i] & 3;
        bins[bucket] = bins[bucket] + 1;
    }
    console.log(bins.join());
}
function blend(dst, src, factor) {
    for (let i = 0; i < src.length; i++) dst[i] = dst[i] + src[i] * factor;
    console.log(dst.join(), 1 / dst[0]);
}
for (let i = 0; i < 13; i++) {
    mark(new Array(i).fill(false));
    blend(new Array(i).fill(-0), new Array(i).fill(0), -0.5);
}
mark([false, false, false, "x", false, false]);
mark([true, , , true, , false]);
count([0, 2, 4294967295, 3], [0, 0, 2, 2, 3]);
count([0, "2", undefined, {}], [0, 1, 2, 3]);
const same = [1, 1, 1, 1];
count(same, same);
blend(same, same, 1.5);
count([1], [2, 3]);
const sparse = [1, , 3, 4];
Array.prototype[1] = 19;
count(sparse, [1, 2, 3]);
delete Array.prototype[1];
let hits = 0;
Object.defineProperty(sparse, 1, {
    get() { hits++; return 30; },
    set(v) { hits += v; }
});
count(sparse, [1, 2, 1]);
const proxy = new Proxy([0, 0, 0, 0], {
    get(target, key) { hits++; return target[key]; },
    set(target, key, value) { hits++; target[key] = value + 1; return true; }
});
count(proxy, [0, 2, 3, 2]);
console.log(hits);
try { count(Object.freeze([0, 0, 0, 0]), [0]); }
catch (e) { console.log(e instanceof TypeError); }
const sealed = [1, 2, 3, 4];
Object.defineProperty(sealed, "1", { writable: false });
try { count(sealed, [0, 1, 2]); }
catch (e) { console.log(e instanceof TypeError, sealed.join()); }
