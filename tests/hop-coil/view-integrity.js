"use strict";
function integrity(view) {
    let results = [Reflect.preventExtensions(view)];
    for (const action of [Object.preventExtensions, Object.seal, Object.freeze]) {
        try { results.push(action(view) === view); }
        catch (e) { results.push(e.name); }
    }
    console.log(results.join(","), Object.isExtensible(view), Object.isSealed(view), Object.isFrozen(view));
}
for (const ctor of [ArrayBuffer, SharedArrayBuffer]) {
    const storage = new ctor(4, {maxByteLength: 8});
    for (const view of [new Uint8Array(storage), new Uint16Array(storage, 2),
                        new Uint8Array(storage, 4), new Uint16Array(storage, 2, 1),
                        new Uint8Array(storage, 4, 0)]) integrity(view);
    const wrapped = new Proxy(new Uint8Array(storage), {});
    console.log(Reflect.preventExtensions(wrapped), Reflect.isExtensible(wrapped));
    if (ctor === ArrayBuffer) {
        const fixed = new Uint8Array(storage, 2, 2);
        const tracking = new Uint8Array(storage, 2);
        storage.resize(0);
        integrity(fixed);
        integrity(tracking);
        storage.resize(6);
        console.log(fixed.length, tracking.length);
    }
}
