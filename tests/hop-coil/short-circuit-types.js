"use strict";

function classify(value) {
    value ??= "fallback";
    return typeof value === "number" ? value+10 : typeof value;
}
function setIf(enabled, value) {
    enabled && (value = 3);
    return typeof value === "string" ? value.toUpperCase() : value+10;
}
function logical(value) {
    value &&= "truthy";
    return typeof value === "number" ? 100+value : value;
}
for (const value of [0, 2, false, null, undefined, "zero"]) {
    console.log(classify(value), setIf(value, "abc"), logical(value));
}
