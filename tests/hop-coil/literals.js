// Each argument must run once, including when the inline allocation fails.
function record() {
  let i=0;
  function f() { return { n: ++i }; }
  const a={a:f(), b:f(), c:f(), d:f(), e:f()};
  const b={a:f(), b:f(), c:f(), d:f(), e:f(), f:f()};
  const c={a:f(), b:f(), c:f(), d:f(), e:f(), f:f(), g:f(), h:f(), i:f(), j:f(), k:f(), l:f()};
  const d={a:f(), b:f(), c:f(), d:f(), e:f(), f:f(), g:f(), h:f(), i:f(), j:f(), k:f(), l:f(), m:f()};
  b.c=a;
  c.m=b;
  delete d.d;
  return [a,b,c,d,i];
}
console.log(JSON.stringify(record()));
