"use strict";
function matches(r,s) {
    return Array.from(s.matchAll(r), m => [m[0],m.index].join("/")).join("|");
}
console.log(matches(/[[a-z]--[aeiou]]+/gv,"zoo zebra"));
console.log(matches(/[\p{ASCII}&&\p{Letter}]+/gv,"βaz3Öß"));
console.log(matches(/[\w--[k]]+/giv,"!KeenKsſ"));
console.log(matches(/[\q{xy|xyz|x|🌳🌿}]/gv,"xyzxyx🌳🌿"));
console.log(matches(/[\p{Emoji_Keycap_Sequence}--\q{5️⃣}]/gv,"5️⃣6️⃣"));
console.log(matches(/[\q{a|abc|ab}]c/gv,"abc"));
console.log(matches(/[^\P{Lowercase_Letter}]/giv,"βaz3Öß"));
console.log(matches(/./gv,"a🌿b"));
console.log(matches(/[\u{1F600}-\u{1F640}]/gv,"😃Y😡"));
console.log(matches(/[\uD83D\uDE00]/gv,"😀!"));
const p = new RegExp("[[a-z]--[ab]]","vigd");
console.log(p.flags,p.unicode,p.unicodeSets,p.hasIndices,p.exec("A!bZ").indices[0].join());
console.log(/[\p{Script=Greek}&&\p{Letter}]/v.test("σ"));
console.log(/[\p{Script_Extensions=Grek}&&\p{gc=L}]/v.test("α"));
for(const source of ["[a-]", "[a&&b--c]", "[a&&&b]", "[\\q{ab}--ab]", "[^^^]", "[^\\q{ab}]",
                    "[^\\q{ab}--\\q{ab}]", "\\P{RGI_Emoji}", "[a!#@++b]", "[z-a]"]) {
    try { new RegExp(source,"v"); console.log(source); } catch(e) { console.log(e.name); }
}
try {new RegExp("","uv");} catch(e) {console.log(e.name);}
