"use strict";
const regex = /(?<z>a)?(?<b>b)(.)/dgu;
const matches = Array.from("x😀ab😀xbx".matchAll(regex));
for(const match of matches) {
    const indices = match.indices;
    console.log(JSON.stringify(match), JSON.stringify(indices), JSON.stringify(indices.groups));
    console.log(indices.groups.z === indices[1], indices.groups.b === indices[2],
                Object.getPrototypeOf(indices.groups) === null, Object.keys(match).join());
    indices[2][0]++;
    console.log(indices.groups.b[0]);
}
const m = /(..)/d.exec("😀");
console.log(m.indices[1].join(), "groups" in m.indices, m.indices.groups);
console.log(regex.hasIndices,regex.flags, "indices" in /a/.exec("a"));
console.log(new RegExp(regex).flags, /./du.exec("😀").indices[0].join());
