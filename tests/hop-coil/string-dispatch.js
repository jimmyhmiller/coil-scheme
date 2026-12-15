'use strict';
function encode(text) {
  if (typeof text !== 'string') return encodeURIComponent(text);
  const a = text.charAt(0);
  let label = '';
  switch (a) {
    case 'a': label = 'first'; break;
    case 'b': label = 'second'; break;
    case 'c': label = 'third'; break;
    case 'd': label = 'fourth'; break;
    default: label = 'other';
  }
  return label + ' ' + encodeURI(text) + ' ' + encodeURIComponent(text);
}
for (const name of ['alpha#', 'b/a', 'c+', 'd%€', '💡', '', 155]) console.log(encode(name));
