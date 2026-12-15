// All bindings exist before defaults run, including plain and rest names.
function mark(run) {
    try {console.log(run());} catch (e) {console.log(e.name);}
}
function self(a=a) {return a;}
function later(a=b,b) {return a;}
function tail(a=rest,...rest) {return a;}
mark(()=>self());
mark(()=>self(8));
mark(()=>later(undefined,7));
mark(()=>tail(undefined,1,2));
mark(()=>((a=()=>b,b=5)=>a())());
mark(()=>((a=b,b=5)=>a)());
mark(()=>((a=(b=2),b=3)=>a)());
const x="outer";
function env(get=()=>x, n=1, read=()=>n) {
    var x="inner";
    var n;
    const copied=n;
    n++;
    return [get(),x,copied,n,read()].join(",");
}
console.log(env());
function declared(a=()=>x,b=2) {
    function x() {return b;}
    return [a(),x()].join(",");
}
console.log(declared());
function* deferred(a=()=>x, b=a()) {
    var x="body";
    yield [b,x,a()].join(",");
}
console.log(deferred().next().value);
function length(a,b=undefined,c,d=1,...rest) {return rest.length;}
console.log(length.length,length(0,1,2,3,4));
function args(a=arguments[1],b) {
    b=10;
    return [a,b,arguments[1]].join(",");
}
console.log(args(undefined,6));
function restValues(a=1,...rest) {
    const whole=arguments;
    whole[1]=9;
    a=5;
    return [rest.length,rest[0],whole[0],whole[1],rest===whole].join(",");
}
console.log(restValues.length,restValues(3,4,5),restValues());
function restCount(a,...b) {return arguments.length+b.length;}
console.log(restCount.length,restCount(1,2,3),restCount());
function unmapped(a=1) {
    a=10;
    const orig=arguments[0];
    arguments[0]=21;
    let error;
    try {void arguments.callee;} catch(e) {error=e.name;}
    return [orig,a,error].join(",");
}
console.log(unmapped(8));
function* collectRest(head,...[a=head,b=a,...tail]) {yield [head,a,b,...tail];}
console.log(collectRest(7).next().value.join(","),collectRest(1,2,3,4).next().value.join(","));
function restObject(...{length,0:first}) {return first+length;}
console.log(restObject("ok",2));
