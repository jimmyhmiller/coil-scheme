'use strict';
function details(parent, callback) {
  return {
    __proto__: null,
    parentFilename: parent?.filename,
    length: parent?.filename.length,
    dir: parent?.path?.dir,
    called: parent?.read('x'),
    opt: callback?.(parent?.filename),
  };
}
console.log(JSON.stringify(details(undefined)));
console.log(JSON.stringify(details(null, s => s ?? 'none')));
const obj = {filename:'test', read(s){ return this.filename + s; }};
console.log(JSON.stringify(details(obj, x => x + '!')));
const wrapper = { show(key, fields) { return [key, fields.name].join('-'); } };
function wrap(id, parent) {
  const label = parent?.id || '';
  try {
    return wrapper.show(label, { __proto__: null, name: parent?.filename, id });
  } finally {
    if (id < 0) throw new Error('bad');
  }
}
console.log(wrap(1, undefined), wrap(2, { id: 3, filename: 'x' }));
