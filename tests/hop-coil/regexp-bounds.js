"use strict";
const patterns=[
    /^([ab]{0,16})(c*)$/,
    /^(?:a{1,17}\.)+([bc]{0,16})$/,
    /^z?(\d|[a-f]\w{0,20}):([a-z]{0,24})$/i,
    /^(?:\s{1,16}(\S+))$/,
    /\s+/g, /\S{2,6}/g, /\s{2,}/y, /^\s*(\S+)\s*$/,
];
// An empty alternative can repeat to meet the lower bound, but a later
// consuming alternative must still be tried in the original order.
for(const re of [/^(a|(?=a)){8}$/d,/^((?:)|a){8,10}?b$/d,/(?:a?){12}(b)/d,
    /(?<=^((?=b)|b){7})$/d,/^((a)?|b){9}\2$/d]) {
    for(const s of ["","a","b","ab","aab","bb","abb","aaa"]) {
        const match=re.exec(s);
        console.log(s,JSON.stringify(match&&match.indices));
    }
}
for (const n of [0,1,15,16,17,18,20,21,24,25,64]) {
    const a="a".repeat(n);
    const w=("\t \xa0\u1680\u2028\u2005\ufeff".repeat(10)).slice(0,n);
    for(const s of [a+"c",a,a+"."+a,"zf"+a+":", "1:"+a, w+"x",w+"x"+w,"!"+w+"2",a+w+a]) {
        for(const re of patterns) {
            re.lastIndex=0;
            const valid=re.test(s);
            re.lastIndex=0;
            const m=re.exec(s);
            console.log(valid,JSON.stringify(m),m&&m.index,re.lastIndex);
        }
    }
}
