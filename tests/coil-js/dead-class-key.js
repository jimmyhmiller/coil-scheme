// Evaluating an unused class can throw even for literal keys.
function check(fn) {
  try {
    fn();
    console.log('ok');
  } catch (e) {
    console.log(e.name);
  }
}
check(() => { class C { static *['prototype']() {} } });
check(() => { const x = [class { static get [('proto\u0074ype')]() {} }]; });
check(() => { const x = class { static set ['prototype'](a) {} }; });
check(() => { class C { static ['prototype']; } });
check(() => { class C { static ['prototype'] = 1; } });
check(() => { class C { static ['name']() {} ['prototype']() {} } });
