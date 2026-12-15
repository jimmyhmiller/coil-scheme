function check() {
  console.log(JSON.stringify([RegExp.input,RegExp.lastMatch,RegExp.lastParen,
    RegExp.leftContext,RegExp.rightContext,RegExp.$1,RegExp.$2,RegExp.$3,RegExp.$9]));
}
check();
const pattern=/(a)(b)?(c)/g;
pattern.exec('tabcatac');
check();
pattern.test('tabcatac');
check();
pattern.test('tabcatac');
check();
RegExp.input=22;
RegExp.$1='unchanged';
check();
console.log(RegExp.$_,RegExp['$&'],RegExp['$+'],RegExp['$`'],RegExp["$'"]);
function search(s){ return s.search(/[xz]/); }
function test(s){ return /^([a-z]+)([0-9]+)$/.test(s); }
function integer(s){ return /^\d+$/.test(s); }
for(let i=0;i<3;i++) {
  console.log(test('foo44'));
  check();
  console.log(search('zxy'));
  check();
  console.log(integer(72));
  check();
  console.log(integer(-1));
  check();
}
'a4 b6 c111'.replace(/([a-z])(\d+)/g,'$2');
check();
'ab1cd2e'.split(/(\d)/);
check();
const rows='l0c5'.match(/(\d)/g);
console.log(rows.join(''));
check();
/(?:.)/u.test('🙂');
check();
console.log(Object.getOwnPropertyDescriptor(RegExp,'$1').enumerable);
