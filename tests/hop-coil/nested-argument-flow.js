// A caller can gain new argument types after a nested callee has already
// been analysed. An assignment in one branch must not erase the input type.
(function (api) {
  function normalize(args, options) {
    if (Array.isArray(args)) {
      args = args.slice();
    } else if (args == null) {
      args = [];
    } else if (typeof args !== 'object') {
      throw new Error();
    } else {
      options = args;
      args = [];
    }
    if (options === undefined) options = { value: 'missing' };
    else console.log('got', typeof options);
    options = { ...options };
    return options;
  }
  function exec(args, options) {
    options = { arg: 1, ...normalize(args, options) };
    return options.value;
  }
  api.exec = exec;
})(globalThis);
console.log(globalThis.exec([]), globalThis.exec([], {value: 2}), globalThis.exec({value: 3}));
function inspect(input, flag) {
  const value = parseFloat(input.replace(/_/g, ''));
  return (flag ? value : input) === 1;
}
console.log(inspect('1.0_0', true), inspect('1', false));
