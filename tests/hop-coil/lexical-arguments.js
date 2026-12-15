"use strict";
function make(a,b) {
    const count=()=>arguments.length;
    const read=(i=arguments[0])=>arguments[i];
    return [count,read];
}
const [count,read]=make(1,"one","two");
console.log(count(1),read(),read(2));
async function hold(a,report=()=>arguments) {
    const first=arguments;
    console.log(first===report(),first.length,first[0]);
    await 0;
    console.log(first===arguments,arguments[0]);
}
hold(6);
class Methods {
    static {
        (function* await(await) {yield await;});
        (async function({b=arguments[0]}) {
            console.log(b===arguments[0],arguments.length);
        })({},2);
    }
    async f({a=arguments.length}) {
        const later=()=>arguments[1];
        console.log(a,later());
        await 1;
        console.log(later(),arguments.length);
    }
}
new Methods().f({},"x");
