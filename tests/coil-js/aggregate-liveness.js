function donor() { return "unused-aggregate-source"; }
const absent = [0, , [() => donor(), /unused-aggregate-regexp/], { get a() { return donor() } }];
class Never {
  #field = new URL("file:///unused-class-field");
  static other = { foo: class { field = donor(); } };
  method() { return eval("unused-class-method"); }
}
const Dormant = class { static x = { nested: [1, null, /unreachable-static-regexp/] }; };
class Active { get n() { return 5; } }
console.log(new Active().n);
