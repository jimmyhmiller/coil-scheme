"use strict";
const sequence = [];
let first;
try {
    first = import({toString() { sequence.push("name"); throw 9; }},
                   {get with() { sequence.push("attributes"); }});
    sequence.push("returned");
} catch (e) { sequence.push("threw"); }
first.catch(x => {
    console.log(sequence.join(","), x);
    return import("../hop-modules/delayed.mjs");
}).then(ns => console.log(ns.step(), ns.state));
