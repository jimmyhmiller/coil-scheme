const own = Object.prototype.hasOwnProperty;
const base = Object.getPrototypeOf(own);
const receiver = { k: 4 };
const held = [];
function query(o, k) {
  if (own.call(o, k)) return o[k];
  return "absent";
}
function readWithArgument(o, make) {
  return own.call(o, make());
}
held.push(query(receiver,"k"),query(receiver,"z"));
held.push(readWithArgument(receiver, () => {
  Object.defineProperty(own, "call", {
    configurable:true,
    get() { held.push("read"); return () => false; }
  });
  return "k";
}));
held.push(query(receiver,"k"));
delete own.call;
Object.setPrototypeOf(own, { call() { return true; } });
held.push(query(receiver,"z"));
Object.setPrototypeOf(own, base);
held.push(query(receiver,"k"));
console.log(JSON.stringify(held));
