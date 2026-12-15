"use strict";
function show(re, text) {
    const m = re.exec(text);
    console.log(re.source, m && m.index, m && JSON.stringify(m), m && JSON.stringify(m.indices));
}
show(/(?<=([a-z]+)([a-z]+))!/d, "abc!");
show(/(?<=(c|bc))d/d, "abcd");
show(/(?<=(bc|c))d/d, "abcd");
show(/(?<=(\d+)(\d+?))$/d, "1234");
show(/(?<=([a-c])+)d\1/d, "abcda");
show(/(?<=\1(\w))$/d, "xyy");
show(/(?<=\1(\w))$/d, "xyz");
show(/(?<=([a-z]+)(?=a)a)z/d, "bcaz");
show(/(?<=x(?<name>.+))!?\k<name>$/d, "xy!y");
show(/(?<!a+)b/d, "abaaXb");
show(/(?<=((a)|(b))+)c/d, "abc");
show(/(?<=((a)?b)+)c/d, "babc");
show(/(?<=([🍏🍎]+))(?=\1)/du, "🍎🍏🍎🍏");
show(/(?<=\p{Greek}+)\w/d, "αβc");
show(/(?<=\p{Script=Greek}+)\w/du, "αβc");
show(/(?<=(\d+))x(?<!\1x)/d, "2x");
show(/(?i-:\w+)/du, "𝄞ſ");
show(/[\u0390]/diu, "\u1fd3");
show(/(?i:[a-z]+)(?-i:[a-z])$/du, "ſKEy");
show(/(?i:\b\w+\b)/du, "!!Kſ");
show(/(?m:^foo(?-m:$))/d, "foo\nfoo");
show(/(?i:\P{Lu}+)/du, "AaB");
show(/(?<=^\s+).(?=$)/d, "\u3000\uFEFFZ");
show(/(?<=^)(?:(a?)|(b))*?c/d, "abbc");
show(/(?<=(a|x)+)b\1/d, "abxaba");
show(/(?<=\d+)[a-z]{1,3}?x/d, "567pqx");
show(/(?:\r?|b*)?\0??/d, "b");
show(/(?:|a)?b/d, "ab");
const sticky = /(?<=(x+))y/dy;
sticky.lastIndex = 3;
show(sticky, "xxxy");
console.log(sticky.lastIndex);
for (const source of ["a++", "?", "a?+", "a{2,4}+", "(?ii:b)", "(?i-i:b)", "(?-:)", "(?x:a)",
                      "(?>a)", "(?=a)*", "(?<=a)?", "\\", "a{2,1}", "x{9999999999999}"]) {
    try { console.log(source, new RegExp(source,"u").test("a")); }
    catch (e) { console.log(e.name); }
}
for (const p of ["cntrl", "digit", "punct", "space", "Combining_Mark", "sc=Qaai", "sc=Qaac",
                 "WSpace", "ASCII", "ID_Start", "RGI_Emoji", "sc=Hrkt", "WhiteSpace", "PosixGraph"]) {
    for(const flags of ["u","v"]) {
        try { console.log(p, flags, new RegExp("\\p{" + p + "}",flags).test("5")); }
        catch (e) { console.log(e.name); }
    }
}
