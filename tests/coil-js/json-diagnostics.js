// Compare complete diagnostic text. Input positions and excerpts must
// survive both UTF-16 and strings containing a NUL.
const cases = [
  '', ' \t', '"abc', '"\\nq', '"a\\', '"\\x', '"\\uz', '"ab\rD"',
  '[', '[1', '[0 1]', '[true,]', '{', '{u:1}', '{ "x"2 }', '{"x":3',
  '{"x":false,}', '1.', '-', '01', '[01]', '1e', '1e+', 'null 2',
  'n', 'nn', 'undefined', 'NaN', 'Infinity', 'x', '[undefined]', '/hello',
  '[object Object]', '{"x": fals_}', 'some string that is long',
  ' AJson some string that is long', '\r\n{\t"❄️🌐":}', '"🌐🐱', '["🌐",]',
  '           x123456789', '          x1234567890', '\u0000xx', '"\\🌐"',
  '\r\n\r{"a": 2\r abc', 'n2', 'tr"', '-Infinity', '-02',
];
for (const source of cases) {
  for (const parse of [JSON.parse, JSON.rawJSON]) {
    try { parse(source); console.log('ok'); }
    catch (error) { console.log(error.name, JSON.stringify(error.message)); }
  }
}
