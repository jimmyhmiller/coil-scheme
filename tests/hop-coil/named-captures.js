"use strict";
function observation(source, flags, values) {
    const re = new RegExp(source, flags);
    for (const s of values) {
        const m = re.exec(s);
        console.log(re.source, s, JSON.stringify(m));
        if (m) {
            console.log(Object.keys(m.groups).join(), JSON.stringify(m.groups), JSON.stringify(m.indices.groups));
        }
    }
}
observation("(?:(?<word>a)|(?<second>b)(?<word>c))(?<end>z)?", "d", ["az", "bc", "bcz", "d"]);
observation("^(?:(?<x>a)|(?<x>b)|c){2}\\k<x>$", "d", ["aba","abb","bc","ac","aca","aa","aaa"]);
observation("(?<$_>α)(?<\\u{10400}>𝄞)\\k<$_>", "du", ["α𝄞α"]);
observation("(?<\\uD801\\uDC00>x)(?<a\\u200D>b)", "d", ["xb"]);
console.log("ab".replace(/(?<key>a)|(?<key>b)/g, "$<key>$<key>"));
for (const source of ["(?<x>a)(?<x>b)", "(?<x>y(?<x>a))", "(?:(?<a>a)|b)(?:c|(?<a>d))",
                      "(?<0a>x)", "(?<a>x)\\k<b>", "(?<\\u{110000}>x)"]) {
    try { new RegExp(source); } catch(e) { console.log(e.name); }
}
console.log(new RegExp("\\k<tag>").test("k<tag>"));
