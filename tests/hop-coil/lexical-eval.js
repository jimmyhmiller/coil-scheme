function outer(a) {
    let x=a+1;
    function inner(a) {
        const k=42;
        const read=eval("x + a + k");
        const f=eval("() => x + a");
        console.log(read,eval("x++"),x,f());
        console.log(eval('"use strict"; var x=a; x+=10; x'),x);
        console.log(eval("let x=15; x+a"),x);
        console.log(eval("a = 7; var a;"),a);
    }
    inner(a*2);
    return x;
}
console.log(outer(3));
function isolated() {
    "use strict";
    let y=4;
    console.log(eval("var temp=y*5; y++; temp"),typeof temp,y);
    console.log(eval("1; 2; var tail=3"),typeof tail);
    console.log(eval("this.message"));
}
isolated.call({message:"bound"});
const original=eval;
globalThis.eval=function(source,v){return source+"#"+v+"#"+arguments.length;};
let count=0;
console.log(eval("count++",++count),count);
globalThis.eval=original;
console.log(eval("count++",++count),count);
try {eval("if (");} catch(e) { console.log(e.name); }
function completions(flag) {
    "use strict";
    console.log(eval("1; { let t=3; t++; t; } { const last=1; }"));
    console.log(eval("2; { using x=null; }"),eval("usingItem: { using y=null; 8; break usingItem; }"));
    console.log(eval("7; if(flag) { 4; }"),eval("5; while(false) {}"));
    console.log(eval("for (let i=0; i<3; i++) { if(i===2) break; i; }"));
    console.log(eval("outer: for (let i=0; i<3; i++) { if(i<2) continue outer; i+5; }"));
    console.log(eval("9; switch(flag) {case true: 8; break; default: 6;}"));
    console.log(eval("try { if(flag) throw 5; 10; } catch(e) { e+2; } finally { 99; }"));
    console.log(eval("label: try { 1; } finally { 3; break label; }"));
}
completions(true);
completions(false);
