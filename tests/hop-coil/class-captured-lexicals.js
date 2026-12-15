(function(){'use strict';
function errorClass(Base, key) {
  const message = new Map([[1, 'a'], [2, 'ab']]).get(key);
  const count = message.length;
  switch (count) {
    case 1: {
      class Failure extends Base {
        code = key;
        constructor() { super(message + count); }
      }
      return Failure;
    }
    default: {
      class Failure extends Base {
        code = key;
        constructor() { super(message + ':' + count); }
      }
      return Failure;
    }
  }
}
for (const key of [1, 2]) {
  const E = errorClass(Error, key);
  const err = new E();
  console.log(err.code, err.message);
}
function scope(x = {}) {
  const { a, b } = x;
  function cb(v) { return a + b + v; }
  return cb;
}
console.log(scope({a:1,b:2})(3));
})();
