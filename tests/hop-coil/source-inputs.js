"use strict";
for(const f of [new Function(null), Function(undefined), Function(true),
                new Function(1.25), Function(-1), new Function(void 0)]) console.log(typeof f());
const boxed=Object("return 'converted';");
console.log(Function(boxed)());
const custom={toString(){return "return 'object';"}};
console.log(new Function(custom)());
try { Function({}); } catch(e) { console.log(e.name); }
console.log(Function.call(null,"n","return n + 4;")(1));
console.log(Function.apply(undefined,["a, b","return a*b;"])(6,7));
const descriptions=[{factor:4,text:"return n * 2;"},{factor:7,text:"return n - 3;"}];
descriptions.forEach(d => console.log(Function("n",d.text)(d.factor)));
let calls=0;
const arg={toString(){return "slot"+(++calls);}};
const combine=Function(arg,arg,"return slot2 + slot1;");
console.log(calls,combine("a","b"));
const Factory=Function("return (function*(){}).constructor")();
const a=Factory(), b=new Factory();
console.log(a===b,a().next().done,b().next().done);
const re=eval("/"+new RegExp("/pass/").source+"/");
console.log(re.test("/pass/"),eval("/"+/\n/.source+"/").test("\n"));
