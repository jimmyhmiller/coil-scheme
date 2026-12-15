import * as api from './fixtures/tree-exports.mjs';
console.log(api.check(5), api.visits, api.unused(), api.ignored().source);
for (const name in api) console.log(name);
