// Sloppy simple parameters alias only while their data property is writable.
function event(a) {
    const args=arguments;
    return {args,read:()=>a,write:v=>{a=v;}};
}
function show(e) {
    const args=e.args, d=Object.getOwnPropertyDescriptor(args,"0");
    console.log(e.read(),args[0],d&&d.enumerable,d&&d.configurable,d&&d.writable,
                d&&d.value,d&&typeof d.get,d&&typeof d.set);
}
const x=event(3);
show(x);
Object.defineProperty(x.args,"0",{value:7});
show(x);
x.write(19);
show(x);
console.log(Reflect.set(x.args,"0",55));
show(x);
const inherited=Object.create(x.args);
inherited[0]=88;
console.log(inherited[0],x.read());
const other={};
console.log(Reflect.set(x.args,"0",1,other),other[0],x.read());
Object.seal(x.args);
x.write(22);
show(x);
x.args[0]=35;
show(x);
console.log(Reflect.defineProperty(x.args,"0",{get(){return 99;}}),Object.isFrozen(x.args));
Object.freeze(x.args);
x.write(45);
show(x);
console.log(Object.isFrozen(x.args),Reflect.set(x.args,"0",2));
for(const desc of [{writable:false},{value:42,writable:false},{get(){return 99;}}]) {
    const e=event(1);
    e.write(17);
    Object.defineProperty(e.args,"0",desc);
    show(e);
    e.write(18);
    show(e);
    console.log(Reflect.set(e.args,"0",41));
    show(e);
}
const y=event(5);
delete y.args[0];
y.args[0]=9;
show(y);
const z=event(3);
const proxy=new Proxy(z.args,{});
Object.defineProperty(proxy,"0",{value:4});
console.log(Reflect.set(proxy,"0",7));
show(z);
function duplicate(a,a) {
    arguments[0]=90;
    console.log(a,arguments[0],arguments[1]);
    a=25;
    console.log(arguments[0],arguments[1]);
}
duplicate(1,2);
duplicate(1);
function defaults(a=0) {
    arguments[0]=10;
    console.log(a,arguments[0]);
}
defaults(3);
