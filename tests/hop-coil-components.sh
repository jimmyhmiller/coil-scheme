#!/bin/bash
# Register a library before bootstrap installs application globals. Jobs
# must wait until all components are initialized.
set -euo pipefail
cd "$(dirname "$0")/.."
build=${SCHEME_AOT_BUILD:-build}
compiler=${1:-hop-coil}
case "$compiler" in
 hop-coil) make -s js-aot; runtime=scheme-runtime ;;
 coil-js) if [ -z "${SCHEME_AOT_BUILD:-}" ]; then make -s coil-js; fi; runtime=js-scheme-runtime ;;
 *) exit 2 ;;
esac
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cat > "$d/base.js" <<'JS'
// Equal site ordinals in different components must never authorize
// inlining a method compiled by another component.
class Record_A {
  constructor(n) { this.n=n; }
  compute() { return this.n * 2; }
}
globalThis.items_A = [new Record_A(2),new Record_A(5)];
globalThis.sum_A = function(items) {
  let sum=0;
  for(let i=0;i<2;i++) sum+=items[i].compute();
  return sum;
};
globalThis.data = new Map([['msg', 'hello']]);
globalThis.events = [];
Object.defineProperty(globalThis, 'module', {
  configurable: true,
  get() { throw new Error('premature module lookup'); },
});
Promise.resolve().then(() => console.log(events.join(',')));
JS
cat > "$d/part.js" <<'JS'
// Equal site ordinals in different components must never authorize
// inlining a method compiled by another component.
class Record_B {
  constructor(n) { this.n=n; }
  compute() { return this.n * 3; }
}
globalThis.items_B = [new Record_B(2),new Record_B(5)];
globalThis.sum_B = function(items) {
  let sum=0;
  for(let i=0;i<2;i++) sum+=items[i].compute();
  return sum;
};
globalThis.run = () => {
  console.log(data.get('msg'), process.tag, typeof module);
  events.push('called');
};
// A precompiled Function body reads globals only when invoked.
globalThis.readModule = Function('return typeof module');
events.push('ready');
JS
# One root per invocation must keep mutually recursive functions and
# mutable captures alive across allocations in a very wide local scope.
node >> "$d/part.js" <<'JS'
const n = 120;
console.log('globalThis.wide = function(seed) { let value = seed;');
for (let i = 0; i < n; ++i)
  console.log('function f'+i+'(k) { ++value; return k ? f'+((i+1)%n)+'(k-1) : value; }');
const list = Array.from({length:n}, (_,i) => 'f'+i);
console.log('return [' + list.join(',') + ']; };');
const props = Array.from({length:300}, (_,i) => 'k'+i+':{value:'+i+'}');
console.log('globalThis.deep = Object.assign({}, {'+props.join(',')+'});');
JS
cat > "$d/last.js" <<'JS'
const print = console.log;
delete globalThis.module;
globalThis.process = {tag: 'new'};
globalThis.console = { log(...values) { print('output', ...values); } };
if (readModule() !== 'undefined') throw new Error('stale module');
const left = wide(2), right = wide(5);
if (left[119](2) !== 5 || right[35](1) !== 7 || left[82](3) !== 9)
  throw new Error('wide closure frame');
if (deep.k299.value !== 299 || Object.keys(deep).length !== 300)
  throw new Error('large constant literal');
run();
console.log(sum_A(items_A),sum_B(items_B),sum_A(items_B),sum_B(items_A));
JS
if [ "$compiler" = coil-js ]; then
 # Component registration is not a JS property read. A late-loaded
 # component must not freeze a user replacement as an intrinsic.
 cat >> "$d/base.js" <<'JS'
globalThis.readCount = 0;
const replacement = () => "replacement";
Object.defineProperty(Array, "isArray", {
  configurable:true,
  get() { ++readCount; return replacement; },
});
globalThis.Boolean = replacement;
globalThis.sortReads = 0;
Object.defineProperty(Array.prototype, "sort", {
  configurable:true,
  get() { ++sortReads; return replacement; },
});
JS
 cat >> "$d/part.js" <<'JS'
globalThis.restored = function naïve(π) { return π + 1; };
globalThis.readLocal = function (source) {
  const secret = 37;
  function retainedByEval() { return secret + 5; }
  function run() { return (eval)(source); }
  return run();
};
globalThis.readWith = function (scope) {
  const fallback = 43;
  function run() { with (scope) { return fallback; } }
  return run();
};
globalThis.checkReplacement = function() {
  const values = [{x:2}, {x:1}];
  return Array.isArray([]) === "replacement" && Boolean(1) === "replacement" &&
         values.sort((a, b) => a.x - b.x) === "replacement";
};
JS
 cat >> "$d/last.js" <<'JS'
if (restored(5) !== 6 || restored.toString() !== "function naïve(π) { return increment(π); }")
  throw new Error("invalid reconstructed function source");
if (readLocal("retainedByEval()") !== 42 || readWith({}) !== 43 || readWith({fallback: 44}) !== 44)
  throw new Error("dynamic access to local bindings across components");
if (readCount !== 0 || sortReads !== 0 || !checkReplacement() || readCount !== 1 || sortReads !== 1)
  throw new Error("captured a replaced intrinsic or accessed its getter during registration");
// These scripts have no literal eval site. Look them up by source
// text at runtime after registering the component, including in a
// second realm where the global objects differ.
const programText = ["var n", " = 40; n + 2"].join("");
const increase = ["n", " += 3"].join("");
const sandbox = $262.createRealm();
if ($262.evalScript(programText) !== 42 || $262.evalScript(increase) !== 43 ||
    sandbox.evalScript(programText) !== 42 || sandbox.evalScript(increase) !== 43 ||
    sandbox.evalScript(increase) !== 46 || globalThis.n !== 43)
  throw new Error("compiled Script declarations or completion values");
sandbox.evalScript("eval('var temporary=1;function transient(){return 2}')");
if (sandbox.evalScript("let temporary=3; const transient=4; temporary+transient") !== 7 ||
    sandbox.evalScript("globalThis.temporary+globalThis.transient()") !== 3)
  throw new Error("lexical shadow of configurable eval globals");
try {
  sandbox.evalScript("let n=0");
  throw new Error("shadowed a restricted script global");
} catch (e) {
  if (e.name !== "SyntaxError") throw e;
}
JS
 printf '%s\n' '["var n = 40; n + 2", "n += 3"]' > "$d/script sources.json"
 # Reversible edits use UTF-8 bytes. A location between the bytes of π
 # is invalid, and a malformed manifest must never publish an object.
 node - "$d" <<'JS'
const dir = process.argv[2];
const fs = require('node:fs');
const src = fs.readFileSync(dir+'/part.js');
const at = src.indexOf('π + 1'), n = src.length;
if (at < 0) throw new Error('missing edited span');
const emit = (name,range) => fs.writeFileSync(dir+'/'+name+'.json',
  JSON.stringify([[1,'original.js',0,[],range]]));
emit('origin',[0,n,[[at,at+6,'increment(π)']]]);
emit('bad-origin-type',[0,n,[[at,at+6,1]]]);
emit('bad-origin-byte',[0,n,[[at+1,at+6,'x']]]);
emit('bad-origin-start',[at+1,n,[]]);
emit('bad-origin-range',[0,n+1,[]]);
emit('bad-origin-overlap',[0,n,[[at,at+4,'a'],[at+2,at+6,'b']]]);
emit('bad-origin-relative',[at,n,[[0,n,'x']]]);
JS
 for map in "$d"/bad-origin-*.json; do
   if ./coil-js --emit-scheme --component part --origins "$map" "$d/part.js" -o "$d/bad.scm" 2>"$d/err"; then
     echo "accepted invalid source origins $map" >&2
     exit 1
   fi
   grep -q 'invalid source origins' "$d/err" || { cat "$d/err" >&2; exit 1; }
   test ! -e "$d/bad.scm"
 done
 for invalid in '{' '{}' '["1",null]' '["let x = ;"]'; do
   printf '%s\n' "$invalid" > "$d/bad.json"
   if ./coil-js --emit-scheme --component part --script-sources "$d/bad.json" "$d/part.js" -o "$d/bad.scm" 2>"$d/err"; then
     echo "accepted invalid Script manifest $invalid" >&2
     exit 1
   fi
   grep -Eiq 'script source|syntax|expected|unexpected' "$d/err" || { cat "$d/err" >&2; exit 1; }
   test ! -e "$d/bad.scm"
 done
fi
for name in base part last; do
 options=(--emit-scheme --component "$name" --script)
 if [ "$compiler" = coil-js ] && [ "$name" = part ]; then
   options+=(--script-sources "$d/script sources.json" --origins "$d/origin.json")
 fi
 "./$compiler" "${options[@]}" "$d/$name.js" -o "$d/$name.scm"
 if [ "$compiler" = hop-coil ] && [ "$name" != last ];then grep -q '%js-attach-info .*function-info-' "$d/$name.scm";fi
 args=(--bundle-part "$name")
 if [ "$name" = base ];then args=(--bundle-base);fi
 if [ "$compiler" = coil-js ]; then
   "$build/scheme-asm" "$d/$name.scm" "${args[@]}" --object "$d/$name.o"
 else
   "$build/scheme-asm" "$d/$name.scm" "${args[@]}" > "$d/$name.s"
   clang -c "$d/$name.s" -o "$d/$name.o"
 fi
done
cat >"$d/table.s" <<'DATA'
.data
.p2align 3
.private_extern _scheme_components
_scheme_components:
.quad _scheme_component_part, _scheme_component_last, 0
DATA
prefix=${PREFIX:-/opt/homebrew}/opt
c++ "$d"/{base,part,last}.o "$d"/table.s "$build/js-runtime.a" "$build/$runtime.a" \
  "$prefix"/{pcre2/lib/libpcre2-32.a,ada-url/lib/libada.dylib} \
  "${ICU_PREFIX:-$prefix/icu4c}/lib/libicuuc.dylib" "${ICU_PREFIX:-$prefix/icu4c}/lib/libicui18n.dylib" \
  -lz -framework CoreFoundation -o "$d/run"
printf '%s\n' 'output hello new undefined' 'output 14 21 21 14' 'output ready,called' > "$d/expected"
if [ "$compiler" = coil-js ]; then export SCHEME_JS_TEST262=1; fi
"$d/run" > "$d/actual"
diff -u "$d/expected" "$d/actual"
SCHEME_GC_STRESS=1 "$d/run" > "$d/stress"
diff -u "$d/expected" "$d/stress"
