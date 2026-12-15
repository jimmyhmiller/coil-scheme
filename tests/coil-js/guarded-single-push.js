function append(target, value) {
  return target.push(value);
}
const a = [];
for (let i=0; i<50; i++) if (append(a,i)!==i+1) throw Error("length");
console.log(a.length,a[49]);
a.push = function(v) { return [this===a,v].join(":"); };
console.log(append(a,3));
delete a.push;
const desc = Object.getOwnPropertyDescriptor(Array.prototype, "push");
const orig = desc.value;
Array.prototype.push = function(v) { return this.length+100+v; };
const changed=append(a,7);
Object.defineProperty(Array.prototype, "push", desc);
console.log(changed, append(a,8), a.length);
const normal = { push(value) { return value; } };
console.log(append(normal,42));
Object.freeze(a);
try { append(a,30); } catch (e) { console.log(e.name); }

function captured(target,v) {
  Object.defineProperty(target,"push",{get() { v+=2; return normal.push; }});
  return target.push(v);
}
function mapped(v) {
  const args=arguments;
  return ({get push() { args[0]="updated";return normal.push; }}).push(v);
}
console.log(captured({},8),mapped("before"));
let lookups=0;
try {
  ({get push() { lookups++; return normal.push; }}).push(missing);
  let missing;
} catch (e) { console.log(e.name,lookups); }
let order="";
const receiver = new Proxy([], {
  get(target,key) {
    order+=key;
    return function(v){ return [v, this===receiver, arguments.length].join(":"); };
  }
});
console.log(append(receiver,{toString(){ order+="value";return "arg"; }}),order);
function deferred() {
  const target={get push() { order+="lookup";return normal.push; }};
  return target.push((order+="argument", 17));
}
console.log(deferred(),order);

