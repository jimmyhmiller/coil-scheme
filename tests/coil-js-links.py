#!/usr/bin/env python3
"""Exercise JS and Scheme reachability in both AOT output formats."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from js_toolchain import driver, prepare


def capture(*args, env=None):
    return subprocess.check_output(args, cwd=ROOT, env=env, text=True, timeout=120)


def main(work):
    env, _ = prepare(work)
    build = Path(env['SCHEME_AOT_BUILD'])
    program = work / 'entry.js'
    scm = work / 'entry.scm'
    binary = work / 'app'

    def emit(path, *args):
        return capture(build/'coil-js', *args, path)

    def compile_js(source, mode='object', optimize=True, *, compact=False):
        program.write_text(source)
        scm.write_text(emit(program, *([] if optimize else ['--no-opt']),
                            *(['--compact'] if compact else [])))
        capture(driver(env, 'scheme-aot'), '--with-coil-js', *(['--compact'] if compact else []),
                scm, '-o', binary,
                env={**env, 'SCHEME_AOT_FORMAT': mode})
        return capture(binary, env={**env, 'SCHEME_GC_STRESS': '1'}).strip()

    def symbols(source, *flags):
        obj = work / 'program.o'
        info = work / 'link'
        scm.write_text(source)
        capture(build/'scheme-asm', scm, '--object', obj, '--link-info', info, *flags)
        return info.read_text().strip(), set(capture('nm', '-uj', obj).splitlines())

    def facilities(refs):
        return {n for n in refs if n.startswith('_scheme_js_') and not n.startswith('_scheme_js_op_')}

    # The shift belongs to the host. Use a different one here to check
    # lexical resolution, template expansion and dynamic fallback.
    header = '(%host-dispatch dispatch 2 #(test_zero test_one test_two))\n'
    for body, wanted in [
        ('(%host 4)', {'one'}),
        ('(%prim %host 4 0 0 0 0 0 0)', {'one'}),
        ('(let ((n 4)) (%prim %host n 0 0 0 0 0 0))', {'zero', 'one', 'two'}),
        ('(%define-if-used x (%host 4)) 3', set()),
        ('(%define-if-used x (%host 9)) (%define-if-used y (%host 4 x)) y', {'one', 'two'}),
        ('(%define-if-used x (%host 4)) (define-syntax use (syntax-rules () ((use) x))) (use)', {'one'}),
        ('(%define-if-used x (%host 4)) (eval (quote x))', {'zero', 'one', 'two'}),
        ('(let ((%host (lambda (n) n))) (%host 4))', set()),
        ('(define-syntax use (syntax-rules () ((use x) (%host x)))) (use 9)', {'two'}),
        ('(define (call n) (%host n)) (call 4)', {'zero', 'one', 'two'}),
        ('(define fn %host) (fn 4 0 0 0 0 0 0)', {'zero', 'one', 'two'}),
        ('(eval (quote (%host 4)))', {'zero', 'one', 'two'}),
    ]:
        for flags in [(), ('--compact',)]:
            _, refs = symbols(header + body, *flags)
            ops = {n.removeprefix('_scheme_test_') for n in refs if n.startswith('_scheme_test_')}
            assert ops == wanted, (body, flags, ops)

    # Independently compiled parts share one dispatch table. Every live
    # operation from every part must be present, including first-class
    # calls. The table's order is part of the linker's layout identity.
    shared = header.replace('%host-dispatch', '%bundle-dispatch')
    base = shared + '(%host 4)'
    part = shared + '(define-syntax invoke (syntax-rules () ((invoke n) (%host n)))) (invoke 9)'

    def profile(source):
        scm.write_text(source)
        return capture(build/'scheme-asm', scm, '--prelude-uses').strip()

    owner, consumer = profile(base), profile(part)
    assert owner.endswith('010') and consumer.endswith('001'), (owner, consumer)
    dynamic = profile(shared + '(define (run n) (%host n)) (run 9)')
    assert dynamic.endswith('111'), dynamic
    union = ''.join(map(max, zip(owner, consumer, strict=True)))
    listed = union.split('.')[0] + '.010.001'
    for flags in [(), ('--compact',)]:
        for selection, wanted in [(union, {'one', 'two'}), (listed, {'one', 'two'}),
                                  (dynamic, {'zero', 'one', 'two'})]:
            _, refs = symbols(base, '--bundle-static-base', '--prelude-set', selection, *flags)
            assert {n.removeprefix('_scheme_test_') for n in refs if n.startswith('_scheme_test_')} == wanted, refs
        args = ['--bundle-part', 'client', '--prelude-set', union, *flags]
        _, refs = symbols(part, *args)
        assert not any(n.startswith('_scheme_test_') for n in refs)
        _, changed = symbols(part.replace('test_one', 'test_extra'), *args)
        assert not {n for n in refs & changed if n.startswith('_scheme_shared_')}
        for source, cli, selection in [(part, ['--bundle-part', 'client'], owner),
                                       (base, ['--bundle-static-base'], consumer)]:
            scm.write_text(source)
            p = subprocess.run([build/'scheme-asm', scm, *cli, '--prelude-set', selection, *flags],
                               capture_output=True, timeout=30)
            assert p.returncode and b'missing a host operation' in p.stderr, p.stderr

    scm.write_text(base)
    for selection, expected in [
        (owner + '.', 'empty bundle bitmap'),
        (owner.split('.')[0], 'missing bundle host bitmap'),
        (owner + '.01', 'wrong bundle host table size'),
        (owner + '.010', 'duplicate bundle host bitmap'),
        (owner + '.01x', 'invalid bundle host bit'),
    ]:
        p = subprocess.run([build/'scheme-asm', scm, '--bundle-static-base', '--prelude-set', selection],
                           capture_output=True, timeout=30)
        assert p.returncode and expected.encode() in p.stderr, p.stderr

    direct = '(%host-values 2 #(test_zero test_one test_two))\n'
    for flags in [(), ('--compact',)]:
        for body, wanted in [
            ('#f', set()),
            ('(%host 4)', {'one'}),
            ('(%define-if-used x (%host 4)) (%host 8)', {'two'}),
            ('(define-syntax q (syntax-rules () ((q n) (%host n)))) (q 4)', {'one'}),
            ('(if (%host 4) (%host 0) (%host 9))', {'zero', 'one', 'two'}),
        ]:
            _, refs = symbols(direct + body, *flags)
            assert refs == {'_scheme_test_' + op + '_value' for op in wanted}, (body, flags, refs)
        for body in ['(%host -1)', '(%host 12)', '(let ((op 1)) (%host op))',
                     '(eval (quote x))', '(define fn %host) (fn 4 0 0 0 0 0 0)']:
            scm.write_text(direct + body)
            result = subprocess.run([build/'scheme-asm', scm, *flags], capture_output=True, timeout=30)
            assert result.returncode > 0 and b'%host-values' in result.stderr, (body, result.stderr)

    # Launch selection depends on both the expanded tree and the live
    # native imports. A dead collecting import never forces VM startup.
    launch = '(%host-launch sample)\n(%host-values 2 #((leaf io) allocating))\n'
    for flags in [(), ('--compact',)]:
        for body, leaf in [
            ('#f', True),
            ('(let* ((x "data") (y (%host 1 x))) (if y (%host 0) #f))', True),
            ('(%host 4)', False),
            ('(%host 1 (%host 4))', False),
            ('(let ((x (vector 1))) (%host 1 x))', False),
            ('(define x 1) (set! x 2) (%host 1 x)', False),
            ('(letrec ((f (lambda () (%host 0)))) (f))', False),
        ]:
            _, refs = symbols(launch + body, *flags)
            wanted = '_scheme_start_leaf' if leaf else '_scheme_start'
            assert refs & {'_scheme_start', '_scheme_start_leaf'} == {wanted}, (body, flags, refs)
        for body in [
            '(letrec ((f (lambda () (g "unreachable-recursive-marker")))'
            '         (g (lambda (x) (%host 4 x) (f)))) (%host 0))',
            '(if #f (%host 4) (%host 0))',
            '(begin (lambda () (%host 4)) (%host 0))',
            '(define-syntax hide (syntax-rules () ((hide x) (let ((f (lambda () x))) (%host 0)))))'
            '(hide (%host 4))',
        ]:
            _, refs = symbols(launch + body, *flags)
            assert refs == {'_scheme_start_leaf', '_scheme_io_value'}, (body, flags, refs)
            assert b'unreachable-recursive-marker' not in (work/'program.o').read_bytes()
        for body in [
            '(let ((unused (%host 4))) (%host 0))',
            '(letrec ((f (lambda () (%host 4))) (g (lambda () (f)))) (g) (%host 0))',
            '(letrec ((x (begin (%host 0) (lambda () (f)))) (f (lambda () (%host 4)))) (x))',
        ]:
            _, refs = symbols(launch + body, *flags)
            assert {'_scheme_start', '_scheme_io_value', '_scheme_allocating_value'} <= refs, (body, flags, refs)
        for body in ['(%host-launch one)(%host-launch two)', '(%host-launch one two)',
                     '(%host-values 2 #((leaf io extra)))', '(%host-values 2 #((unknown io)))']:
            scm.write_text(body + '\n#f')
            result = subprocess.run([build/'scheme-asm', scm, *flags], capture_output=True, timeout=30)
            assert result.returncode > 0, (body, flags)
    # Unreachable code must still be parsed. Syntax errors inside unused
    # functions and untaken branches are observable at compile time.
    for invalid in ['function unused(){ break; }', 'if(false){ /(/; }',
                    'function unused(){ "use strict"; with({}){} }',
                    'function f(){ return 42; break; }',
                    'function f(){ throw 1; const x=0; let x; }',
                    'function f(){ if(true) return; else throw 1; /(/; }',
                    'class A { static { throw 1; arguments; } }',
                    'false && class { constructor() {} constructor() {} };']:
        program.write_text(invalid)
        result = subprocess.run([build/'coil-js', program], capture_output=True, timeout=30)
        assert result.returncode > 0 and b'SyntaxError' in result.stderr, (invalid, result.stderr)

    # The enclosing function's source must still round-trip. A marker
    # remains once there, but disappears from the compiled constants.
    for name, marker, count in [
            ('script-liveness', 'discarded-script-marker', 0),
            ('aggregate-liveness', 'unused-aggregate-source', 0),
            ('aggregate-liveness', 'unused-aggregate-regexp', 0),
            ('aggregate-liveness', 'unused-class-method', 0),
            ('aggregate-liveness', 'unused-class-field', 0),
            ('aggregate-liveness', 'unreachable-static-regexp', 0),
            ('module-liveness', 'unused-module-export', 0),
            ('module-liveness', 'unused-module-pattern', 0),
            ('local-liveness', 'discarded-function-marker', 1),
            ('local-liveness', 'discarded-generator-marker', 1),
            ('local-liveness', 'discarded-async-marker', 1),
            ('suspended-liveness', 'unused-suspended-method', 1),
            ('suspended-liveness', 'unused-async-method', 1),
            ('dead-branches', 'erased-transitive-branch', 1)]:
        path = ROOT/'tests/coil-js' / (name + '.js')
        assert emit(path).count(marker) == count, name
        assert emit(path, '--no-opt').count(marker) > count, name

    module = ROOT/'tests/coil-js/module-liveness.js'
    assert symbols(emit(module))[0] == 'closed'
    assert '_scheme_js_modules' not in symbols(emit(module))[1]
    namespace = ROOT/'tests/coil-js/module-namespace.js'
    plan, refs = symbols(emit(namespace))
    assert plan == 'closed' and {'_scheme_js_dates', '_scheme_js_patterns'} <= refs
    plan, refs = symbols(emit(ROOT/'tests/coil-js/aggregate-liveness.js'))
    assert plan == 'closed' and facilities(refs) == {'_scheme_js_console'}, refs
    # Unused imports and re-exports must still be resolved.
    (work/'lib.mjs').write_text("console.log('not run');export const a=1")
    for statement in ["import {b} from './lib.mjs'", "export {b} from './lib.mjs'"]:
        program.write_text(statement)
        result = subprocess.run([build/'coil-js', program], capture_output=True, timeout=30)
        assert result.returncode > 0 and b"missing export" in result.stderr, result

    # The same reverse pass spans a module graph in evaluation order.
    # A hoisted function in a cycle is usable immediately. An arrow or
    # a read through a hoisted function can still encounter an early read.
    lib = work / 'lib.mjs'
    barrel = work / 'exports.mjs'
    for mode in ('object', 'assembly'):
        for compact in (False, True):
            def linked(source, expected, *logs):
                assert compile_js(source, mode, compact=compact) == expected, source
                flags = ['--compact'] if compact else []
                wanted = {'_scheme_js_scalar_log_' + name + '_value' for name in logs}
                assert symbols(scm.read_text(), *flags) == ('closed', wanted | {'_scheme_start_leaf'})
                assert 'js-argv' not in scm.read_text()
            linked("export {}; console.log(42)", '42', 'int')
            # An uncalled import() has no loader or source dependency.
            # A static import still has initialization and link effects.
            linked("function unused(){return import('./never.mjs')} console.log(42)", '42','int')
            linked("const ns={a:42,dead:()=>import('./never.mjs')};"
                   "export {ns};console.log(ns.a)", '42','int')
            lib.write_text("console.log('init');export const tbl={x:40,add:()=>delta(),"
                           "y:2,dead:()=>import('./never.mjs')};"
                           "import {delta} from './exports.mjs';")
            barrel.write_text("import {tbl} from './lib.mjs';"
                              "export function delta(){return tbl.y};"
                              "export function sum(){return tbl.x+tbl.add()};"
                              "export function dead(){return eval('0')}")
            linked("import {sum} from './exports.mjs';console.log(sum())", 'init\n42','text','int')
            lib.write_text("export const api={x:42,load:()=>import('./never.mjs')}")
            barrel.write_text("export {api as data} from './lib.mjs'")
            linked("import {data} from './exports.mjs';const {x}=data;console.log(x)", '42','int')
            lib.write_text("export const api={sum:()=>api.rows[0].x+api.rows[1].y,"
                           "rows:[{x:40,m:()=>import('./never.mjs')},"
                           "{y:2,m:()=>import('./never.mjs')}],other:()=>import('./never.mjs')}")
            linked("import {data} from './exports.mjs';console.log(data.sum())", '42', 'int')
            linked("import * as ns from './exports.mjs';"
                   "console.log(ns.data.rows?.[0].x+(ns.data.rows)[1].y)", '42', 'int')
            assert compile_js("import * as ns from './exports.mjs';"
                              "console.log(ns.data.rows[0].x,Object.keys(ns.data.rows[0]).join(','))",
                              mode,compact=compact)=='40 x,m'
            lib.write_text("export const x=42,inc=n=>n+1;export const dead=()=>import('./never.mjs')")
            linked("import * as n from './lib.mjs';console.log(n.x,n.inc(41))", '42 42','int')
            barrel.write_text("export * as n from './lib.mjs'")
            linked("import {n} from './exports.mjs';console.log(n?.x)", '42','int')
            assert compile_js("import * as n from './lib.mjs';const f=n.inc;"
                              "console.log(Reflect.ownKeys(n).includes('dead'),f(41))", mode,
                              compact=compact)=='true 42'
            lib.write_text("export let x=1;export const set=n=>x=n,dead=()=>import('./never.mjs')")
            assert compile_js("import * as n from './lib.mjs';console.log(n.x);n.set(42);console.log(n.x)",
                              mode,compact=compact)=='1\n42'
            assert '_scheme_js_modules' not in symbols(scm.read_text(), *(['--compact'] if compact else []))[1]
            lib.write_text("export const api={x:42,get(){return this.x}}")
            assert compile_js("import {api} from './lib.mjs';console.log(api.get())", mode,
                              compact=compact)=='42'
            assert compile_js("import {api} from './lib.mjs';console.log(eval('api.x'))", mode,
                              compact=compact)=='42'
            lib.write_text("console.log('init');export const length=2; export default x=>x*length;"
                           "export const tmp=Math.sqrt(Number(process.argv[1]));"
                           "export function f(x){return x+length}")
            barrel.write_text("export * from './lib.mjs';export * as lib from './lib.mjs';"
                              "import twice from './lib.mjs';export {twice as mul};console.log('barrel')")
            linked("import {f as plus,mul,tmp} from './exports.mjs';import './lib.mjs';"
                   "const unused=tmp+1;const length=20;console.log(plus(mul(length)))",
                   'init\nbarrel\n42', 'int', 'text')
            linked("import * as n from './exports.mjs';console.log(n.lib['default'](n.f(19)),n.length)",
                   'init\nbarrel\n42 2', 'int', 'text')
            lib.write_text("import {f} from './entry.js';export const n=f(21)")
            entry = "import {n} from './lib.mjs'; console.log(n);"
            linked(entry + "export function f(x){return x+x}", '42', 'int')
            for declaration in ["export const f=x=>x", "export function f(){return k};const k=42"]:
                program.write_text(entry + declaration)
                assert '%host-values' not in emit(program)
            # Lexical fields inside exports acquire their roots during
            # linking, including namespace and re-export consumers.
            lib.write_text("export const read=()=>{const a=[3,42,7];return a};"
                           "export const api={sum(){const o={x:40,y:2};return o.x+o.y}};"
                           "export function f(){const o={x:0,run:()=>42};return o.run()}")
            barrel.write_text("export {f} from './lib.mjs'")
            assert compile_js("import * as n from './lib.mjs';import {f} from './exports.mjs';"
                              "console.log(n.read()[1],n.api.sum(),f())",
                              mode, compact=compact) == '42 42 42'
            lib.write_text("export function create(x){return (f,y)=>f(x,y)}")
            barrel.write_text("export const add=(x,y)=>x+y")
            linked("import * as lib from './lib.mjs';import {add} from './exports.mjs';"
                   "const f=lib.create(40),g=lib.create(1);console.log(f(add,g(add,1)))", '42','int')
            lib.write_text("export function read(){return this.x};export const x=42")
            assert compile_js("import * as ns from './lib.mjs';console.log(ns.read())", mode,
                              compact=compact) == '42'
            assert '%host-values' not in scm.read_text()

    # A component that only returns its completion has no realm reads.
    # Its object keeps one layout guard, even with a large shared prelude.
    program.write_text('42;')
    for flags in [(), ('--compact',)]:
        scm.write_text(emit(program, '--component', 'part', '--script', *flags))
        requirements = capture(build/'scheme-asm', scm, '--prelude-uses').strip()
        assert set(requirements) == {'0', '.'} and requirements.count('.') == 1, requirements
        for selected in [requirements, requirements.replace('0','1')]:
            args = [build/'scheme-asm', scm, '--bundle-part', 'sample', '--prelude-set', selected, *flags]
            for mode in ('object', 'assembly'):
                obj = work/'part.o'
                if mode == 'assembly':
                    asm = work/'part.s'
                    asm.write_text(capture(*args))
                    capture('clang', '-c', asm, '-o', obj)
                else:
                    capture(*args, '--object', obj)
                refs = capture('nm', '-uj', obj).splitlines()
                assert len(refs) == 1 and refs[0].startswith('_scheme_shared_'), (mode, refs[:5])
                assert not re.search(r'__sc_cells\): [1-9]', capture('size', '-m', obj)), mode

    # Components have externally visible globals. A direct eval in an
    # unreachable local function cannot observe any sibling bindings.
    # Its source remains in the outer function's toString() archive.
    for prefix, copies in [('', 1), ('return used();', 2)]:
        program.write_text('''globalThis.probe = function () {
            const secret = "lexical-eval-marker";
            function used() { return (eval)("secret") }
            ''' + prefix + '};')
        for flags in [(), ('--compact',)]:
            code = emit(program, '--component', 'part', '--script', *flags)
            assert code.count('lexical-eval-marker') == copies, (prefix, flags, code)

    # The gap must be removed from the source archive itself. Offsets
    # still refer to UTF-8 bytes, including nested and compressed spans.
    gap = 'unreachable-text-between-live-functions'
    before = 'function first() { return "🌊"; }'
    after = 'function last(){return function nested(){return "é";}}'
    between = "function unused(){return '" + gap + "'}"
    pair = before + between + after + 'console.log(first.toString(), last.toString(), last()())'
    assert compile_js(pair) == before + ' ' + after + ' é'
    assert gap not in scm.read_text()
    assert gap.encode() not in binary.read_bytes()
    assert compile_js("const line='" + 'é' * 65539 + "';" + pair +
                      ";console.log(line.length, line[65538])") == before + ' ' + after + ' é\n65539 é'

    # A strict function reachable only by direct calls still has a trace
    # frame. Optional calls, spread and observable identity need a wrapper.
    for source, wrappers, direct in [
        ('"use strict"; function f(a){return a.x+1} console.log(f({x:41}))', 0, 1),
        ('"use strict"; function f(a){return a+1} console.log(f?.(41))', 1, 1),
        ('"use strict"; function f(a){return a+1} console.log(f(...[41]))', 1, 1),
        ('"use strict"; function f(a){return a+1} console.log(f.name,f(41),f.toString())', 1, 0),
        ('"use strict"; function f(x){return x===0?x:g(x-1)} function g(x){return x?f(x-1):x}'
         'console.log(f(5),g(4))', 0, 2),
        ('function f(a){return a.x+1} console.log(f({x:41}))', 1, 0),
    ]:
        program.write_text(source)
        body = emit(program, '--compact', '--preserve-frames')
        assert body.count('(%js-function ') == wrappers, source
        assert body.count('(%js-trace-frame #f ') == direct, source
        if not wrappers:
            assert 'js-sources' not in body, source

    # Cross several UTF-8 chunks, including surrogate replacement, NULs,
    # the longest JS safe integers, and the argument-vector convention.
    line = '😎α' * 843 + '\0'
    code = "console.log('" + line[:-1] + r"\0\udabc',true,false,null,undefined,'x','y')"
    assert compile_js(code) == line + '� true false null undefined x y'
    assert '_scheme_js_scalar_log_text_value' in symbols(scm.read_text())[1]
    for n in (1001, 1003, 1004, 1023, 1024):
        prefix = 'a' * n
        code = "console.log('" + prefix + "',9007199254740991,0,42)"
        assert compile_js(code) == prefix + ' 9007199254740991 0 42'
        assert '_scheme_js_scalar_log_int_value' in symbols(scm.read_text())[1]
    assert compile_js("console.log('alpha');console.log(1.25);console.log('omega')") == 'alpha\n1.25\nomega'

    # The closed scalar path has no realm at all. Check the actual host
    # dependencies and run fresh processes with different values, so this
    # also covers input that was unavailable when the image was linked.
    for mode in ('object', 'assembly'):
        for compact in (False, True):
            for source, output, services in [
                ("const n=Number('23.5'); Math.sqrt(n*n);", '', set()),
                ("function data(){return eval('bad')};"
                 "const m={value:42,dead(){return data()}};console.log(m.value)", '42', {'log_int'}),
                ("const m={x:42,y:()=>m.z(),z:()=>m.y()+eval('1')};"
                 "function dead(){return Object.keys(m)};const {x}=m;console.log(x)", '42', {'log_int'}),
                ("const v=[()=>eval('1'),,42,()=>new Date()];console.log(v[2],v.length)",
                 '42 4', {'log_int'}),
                ("const t={api:[{x:42,dead:()=>eval('1')},()=>import('./never.mjs')]};"
                 "console.log(t.api[0].x,t.api.length)", '42 2', {'log_int'}),
                ("const a=40;const o={a,b:1+1,unused:()=>eval('1')};console.log(o.a+o.b)",
                 '42', {'log_int'}),
                ("const v=[()=>eval('1'),40+2,Number(process.argv[1])];console.log(v[1])",
                 '42', {'log_int'}),
                ("const o={f:x=>x+1,unused(){return eval('1')}};console.log(o.f(41))",
                 '42', {'log_int'}),
                ("const create=x=>({add(y){return x+y}});const a=create(40),b=create(1);"
                 "console.log(a?.add?.(b.add(1)))", '42', {'log_int'}),
                ("const create=x=>()=>x;const a=[create(42)];console.log(a?.[0]?.())",
                 '42', {'log_int'}),
                ("console.log([1,2,3].map(x=>x*2).reduce((a,b)=>a+b,0))",
                 '12', {'log_int'}),
                ("const a=[,2,3,,5];console.log(a.map((x,i,b)=>x+i+b.length)"
                 ".reduceRight((a,b)=>a-b))", '-4', {'log_int'}),
                ("const a=[{n:1},{n:20},{n:22}];console.log(a.filter(x=>x.n>1)"
                 ".map(({n})=>()=>n).reduce((f,g)=>()=>f()+g())())", '42', {'log_int'}),
                ("console.log([true,false].some(x=>x),[].every(()=>false),"
                 "[NaN,0,-0].filter(x=>x).length,[,].reduce((a,b)=>a+b,42))",
                 'true true 0 42', {'log_int'}),
                ("const ops={map:x=>x+1};console.log(ops.map(41),[1].forEach(x=>x))",
                 '42 undefined', {'log_int'}),
                ("const a=[Number(process.argv[1]),42];console.log(a.map(x=>x+1)[1])",
                 '43', {'log_int'}),
                ("const apply=({fn},x)=>fn(x);console.log(apply({fn:n=>n*2},21))",
                 '42', {'log_int'}),
                ("const get=x=>{const f=()=>x+y;const y=2;return f};console.log(get(40)())",
                 '42', {'log_int'}),
                ("const f=(a,b=1,c)=>a;console.log(f.length,typeof f,!!f)",
                 '1 function true', {'log_int'}),
                ("const n=5;const x={n,a:{z:[4,3,2]}};const y=x.a;console.log(x.n+y.z[1])",
                 '8', {'log_int'}),
                ("const o={a:Math.sqrt(Number(process.argv[1])), a:42};console.log(o.a)",
                 '42', {'log_int'}),
                ("function make(x){return {x,y:Math.sqrt(Number(process.argv[1]))}}"
                 "const value=o=>o.x;console.log(value(make(20))+value(make(22)))",
                 '42', {'log_int'}),
                ("const a=[,'foo',,];console.log(a.length,a[1],({['\\u0061']:42}).a)",
                 '3 foo 42', {'log_int'}),
                ("const x={n:1};{const v=x;console.log(v.n)}console.log(!!x)",
                 '1\ntrue', {'log_int','log_text'}),
                ("const x={dead:'unreachable-recursive-marker',s:'hello'};console.log(x.s)",
                 'hello', {'log_text'}),
                ("const mode='rele\\u0061se';const debug=mode!=='release';"
                 "if(debug)require('absent');while(debug)eval('1');console.log('hello')",
                 'hello', {'log_text'}),
                ("const a=false;const b=!a;if(a&&eval('throw 0'))throw 1;"
                 "console.log(b?42:require('absent'));", '42', {'log_int'}),
                ("const a=1; if(a==='1')eval('throw 1'); else console.log(42)", '42', {'log_int'}),
                ("const console={log(){}}; console.log(42)", '', set()),
                ("console.log([2].map(x=>x,console.log('first'))[0])", 'first\n2', {'log_text','log_int'}),
                ("const x={a:console.log(1),b:42};console.log(x.b)", '1\n42', {'log_int'}),
                ("const f=a=>a;console.log(f?.(console.log(1)))", '1\nundefined', {'log_text','log_int'}),
                ("function greet(n){console.log('hello',n)}greet('node')", 'hello node', {'log_text'}),
                ("const f=(n=console.log('default'))=>console.log('body',n);f(undefined,console.log('arg'))",
                 'arg\ndefault\nbody undefined', {'log_text'}),
                ("[1,,3].forEach((x,i)=>{console.log(i,x)})", '0 1\n2 3', {'log_int'}),
                ("function f(n){console.log(n);return n+1}console.log(f(41))", '41\n42', {'log_int'}),
                ("const o={run(){console.log(42)}};console.log(o.run())", '42\nundefined', {'log_int','log_text'}),
                ("function test(n){console.log(n);return n<2}console.log([1,2,3].every(test))",
                 '1\n2\nfalse', {'log_int','log_text'}),
                ("(function(){return import('./never.mjs')});void (()=>eval('1'));"
                 "console.log((()=>import('./other.mjs'),42))", '42', {'log_int'}),
                ("({drop:()=>import('./no.mjs'),x:[console.log(1),()=>eval('1')]});"
                 "(console.log(42),()=>require('no'))", '1\n42', {'log_int'}),
                ("console.log(f(21)); function f(x){return x+x}", '42', {'log_int'}),
                ("function f(x){return g(x); eval('throw 0'); import('./never.mjs');"
                 "function g(y){return y*2; this.x=arguments[0]+new.target}}console.log(f(21))",
                 '42', {'log_int'}),
                ("function f(x){return x; x=0;const y=console.log('dead')}console.log(f(42))",
                 '42', {'log_int'}),
                ("function f(process){return process};console.log(f(4))", '4', {'log_int'}),
                ("function f(process){return process};console.log(f([4])[0])", '4', {'log_int'}),
                ("const {x,y:v}={x:41,y:1,z:Math.sqrt(Number(process.argv[1]))};console.log(x+v)",
                 '42', {'log_int'}),
                ("const {p:[a,,{x:b}]}={p:[41,5,{x:1}]};console.log(a+b)", '42', {'log_int'}),
                ("function get({x,y}){const n=x+y;return n} console.log(get({x:40,y:2}))",
                 '42', {'log_int'}),
                ("const f=([x],{v:y})=>x+y;console.log(f([20],{v:22}))", '42', {'log_int'}),
                ("const f=(x,y=x)=>x+y;console.log(f(21),f(1,2))", '42 3', {'log_int'}),
                ("const [n=41,m=n+1]=[undefined,undefined];console.log(m)", '42', {'log_int'}),
                ("function f(x=7){return x};console.log(f())", '7', {'log_int'}),
                ("const twice=x=>x*2;function f(x){const g=b=>b+x;return twice(g(x))}"
                 "console.log(f(f(2)),f(3),twice(1));", '32 12 2', {'log_int'}),
                ("function f(x){const a=Number(process.argv[1]);return 42}"
                 "console.log(f(Math.sqrt(2)))", '42', {'log_int'}),
                ("const unused=x=>Math.sqrt(x); const y=unused(Number(process.argv[1]));"
                 "console.log('hello')", 'hello', {'log_text'}),
                ("const first=(a,b)=>a;console.log(first(1, Math.sqrt(2)),first(),first(3,4,5))",
                 '1 undefined 3', {'log_int'}),
                ("const a=Number(process.argv[1]);const b=Math.sqrt(a);if(b)Math.abs(a);console.log('hello')",
                 'hello', {'log_text'}),
                ("const a=Number(process.argv[1]);if (true) {void a; console.log('hello')}",
                 'hello', {'log_text'}),
                ("const a=Number(process.argv[1]);if(1<2)console.log(42);else Math.sqrt(a)",
                 '42', {'log_int'}),
                ("function dead(){ eval('throw 0') } console.log('hello')", 'hello', {'log_text'}),
                ("console.log(0);console.log(1,2,3,4,5,0);console.log();console.log(1,2,3,4,5,6,7)",
                 '0\n1 2 3 4 5 0\n\n1 2 3 4 5 6 7', {'log_int','log_text'}),
                ("false && eval('1');const x='🙋'+'α';console.log(x.length, x, null, undefined, -0)",
                 '3 🙋α null undefined -0', {'log'}),
                ("console.log(Math.floor(-0),Math.ceil(-0.25),Math.trunc(-0.5),"
                 "Math.round(-0.5),Math.round(0.5),Math.round(-1.5))",
                 '-0 -0 -0 -0 1 -1', {'log'}),
                ("console.log(Math.round(0.49999999999999994),Math.round(-0.5000000000000001),"
                 "Math.sign(-0),Math.sign(NaN),Math.round(Infinity))",
                 '0 -1 -0 NaN Infinity', {'log'}),
                ("console.log(Math.floor(41)+Math.abs(-1))", '42', {'log_int'}),
                ("console.log(Math.sqrt(121),Math.floor(1.2),Math.round(3.5),2.5+5.5)",
                 '11 1 4 8', {'log_int'}),
                ("console.log(0.1+0.2,1/3,5e-324,-0/3,-0*1,1/(-0))",
                 '0.30000000000000004 0.3333333333333333 5e-324 -0 -0 -Infinity', {'log'}),
                ("const a='hello';console.log(a+' world')", 'hello world', {'log_text'}),
                ("console.log(String(1e-7),String(1e-6),String(1e20),String(1e21),String(-0))",
                 '1e-7 0.000001 100000000000000000000 1e+21 0', {'log_text'}),
                ("const x=3;console.log('x=' + String(x))", 'x=3', {'log_text'}),
                ("const s='🚴';console.log(`a${s}${s.length}`)", 'a🚴2', {'log_text'}),
                ("const n=Number(process.argv[1]);const a={q:n?42:42};console.log(a.q+1)", '43', {'log_int'}),
                ("console.log(1,2,3,'a',null,true,-0,9.25)", '1 2 3 a null true -0 9.25', {'log'}),
                ("console.log(Number('0x20000000000001'),Number('not a number'))",
                 '9007199254740992 NaN', {'number','log'}),
                ("console.log(Number('0.125'),Math.sqrt(0.25),Number('1.025'),Math.sqrt(0.0625))",
                 '0.125 0.5 1.025 0.25', {'log'}),
                ("console.log(1 < 2 ? Math.sqrt(81) : 0, Math.imul(3,4), 0/0, -1/0)",
                 '9 12 NaN -Infinity', {'log'}),
                ("console.log((4294967296/2e300)*Math.max(2147483647,Infinity),"
                 "(5e-324-Math.min(9007199254740991,1)) << NaN,Math.abs(-0))",
                 'Infinity -1 0', {'log'}),
                ("const n=Number(process.argv[1]); if (n>0) {const t=n+1;console.log(t*t)} "
                 "else console.log(process.argv.length,process.argv[1]);",
                 '1 undefined', {'number','log','log_int','argc','arg'}),
                ("console.log(process.argv[1])", 'undefined', {'arg','log_text'}),
                ("console.log(process.argv.length)", '1', {'argc','log_int'}),
            ]:
                assert compile_js(source, mode, compact=compact) == output, source
                plan, refs = symbols(scm.read_text(), *(['--compact'] if compact else []))
                if 'unreachable-recursive-marker' in source:
                    assert b'unreachable-recursive-marker' not in binary.read_bytes(), source
                expected = {'_scheme_js_scalar_' + name + '_value' for name in services}
                observes_args = bool(services & {'arg','argc'})
                if observes_args:
                    expected.add('_scheme_js_with_arguments')
                    assert '%host-launch js_argument_program_v1' in scm.read_text()
                    assert 'command-line' not in scm.read_text()
                assert plan == 'closed' and {s for s in refs if s.startswith('_scheme_js_')} == expected, (source, refs)
                # Closed scripts with no continuations or Scheme ports
                # must have no references to their VM services, even
                # through auxiliary stubs synthesized at image creation.
                dead = {'_scheme_slot_rt_rt_' + name for name in
                        ('capture', 'capture_forward', 'reinstate', 'spread', 'standard_port')}
                assert not refs & dead, (source, refs & dead)
                assert '_scheme_slot_rt_rt_spread_vector' not in refs, (source, refs)
                if 'number' not in services:
                    assert refs == expected | {'_scheme_start_leaf'}, (source, refs)
                    requirements = capture(build/'scheme-asm', scm, '--prelude-uses').strip()
                    assert requirements and set(requirements) == {'0'}, (source, requirements)
                    if sys.platform == 'darwin' and not services & {'log', 'error'}:
                        if not observes_args:
                            assert 'Segment __DATA:' not in capture('size', '-m', binary), source
                        imports = set(capture('nm', '-uj', binary).splitlines())
                        assert not imports & {'_pthread_create', '_pthread_join', '_mmap'}, (source, imports)
                        deps = capture('otool', '-L', binary).splitlines()[1:]
                        assert not any(re.search(r'/(libicu|libada|libz[.]|libc\+\+|CoreFoundation[.])', d)
                                       for d in deps), (source, deps)
                if '(vector ' not in scm.read_text():
                    assert '_scheme_slot_rt_rt_vector_args' not in refs, (source, refs)
                if 'argv' in source and not observes_args:
                    assert 'js-argv' not in scm.read_text() and refs == expected | {'_scheme_start_leaf'}, (source, refs)
                elif services == {'arg','log_text'}:
                    assert capture(binary, 'a😀b').strip() == 'a😀b'
                    assert capture(binary, '') == '\n'
                elif services == {'argc','log_int'}:
                    assert capture(binary, '', 'abc').strip() == '3'
                elif 'argv' in source:
                    assert capture(binary, '6').strip() == '49'
                    assert capture(binary, '0', 'more').strip() == '3 0'
                    assert capture(binary, 'π').strip() == '2 π'
            # Reassignment, replacement, getters and TDZ must not be
            # optimized as a call to a pristine host method.
            for source, output in [
                ("const a=[1,2];console.log(a.map((v,i,b)=>{b[1]=42;return v})[1])", '42'),
                ("const a=[1,,3];Array.prototype[1]=42;const b=a.map(v=>v);"
                 "delete Array.prototype[1];console.log(b[1])", '42'),
                ("console.log([2].map(function(v){return this.x*v},{x:21})[0])", '42'),
                ("try{[,].reduce((a,b)=>a+b)}catch(e){console.log(e.name)}", 'TypeError'),
                ("const a=[2];Object.defineProperty(a,'constructor',{get(){"
                 "console.log('species');return Array}});console.log(a.map(x=>x)[0])",
                 'species\n2'),
                ("const console={log(n){globalThis.console.log(n+1)}};console.log(41)", '42'),
                ("const a=[1];a.forEach(()=>{console.log(a.pop())})", '1'),
                ("const read=(x=>x);console.log(read?.({get a(){console.log(1);return 2}}.a))",
                 '1\n2'),
                ("const f=console.log; console.log=n=>f(n+1);console.log(41)", '42'),
                ("const Math={get abs(){console.log(1);return v=>v}};console.log(Math.abs(2))", '1\n2'),
                ("let n=2; n+=40; console.log(n)", '42'),
                ("const o={x:1};const a=o;a.x=2;console.log(o.x)", '2'),
                ("const o={a:{b:42,f(){return this.b}}};console.log(o.a.f())", '42'),
                ("const o={a:{b:42,c:1},d:[{x:console.log('eager')}]};"
                 "console.log(o.a.b,Object.keys(o).length,Object.keys(o.a).length)", 'eager\n42 2 2'),
                ("const s='y';const x={x:41,y:42};console.log(x[s])", '42'),
                ("const x={__proto__:{n:42}};console.log(x.n)", '42'),
                ("const o={get n(){console.log(1);return 2}};console.log(o.n)", '1\n2'),
                ("const a={x:1};console.log(a===a,a==={x:1})", 'true false'),
                ("try{const o={x:42,y:n};console.log(o.x);let n}catch(e){console.log(e.name)}",
                 'ReferenceError'),
                ("const a={x:1};console.log(Number(a),typeof a)", 'NaN object'),
                ("function f(x){return x};console.log(f(1,{get y(){console.log(2)}}.y))", '2\n1'),
                ("const obj={x:42,f(){return this.x}};console.log(obj?.f?.())", '42'),
                ("const f=()=>42;console.log(f===f)", 'true'),
                ("try{const f=(x=()=>t)=>x;console.log(f()());let t=42}catch(e){console.log(e.name)}",
                 'ReferenceError'),
                ("function f(x,x){return x};console.log(f(1,2))", '2'),
                ("function f(n){return n?f(n-1):42};console.log(f(3))", '42'),
                ("function f(x=7){return x};console.log(f(process.argv[1]))", '7'),
                ("const f=(x,y=z,z)=>y;try{console.log(f(1))}catch(e){console.log(e.name)}",
                 'ReferenceError'),
                ("const {toString:t}={};console.log(typeof t)", 'function'),
                ("const a=[4];a[Symbol.iterator]=function*(){yield 11};const [x]=a;console.log(x)",
                 '11'),
                ("const f=({x})=>x;try{console.log(f(null))}catch(e){console.log(e.name)}", 'TypeError'),
                ("function f(){return arguments[0]};console.log(f(4))", '4'),
                ("function f(){return x};try{f()}catch(e){console.log(e.name)};const x=1",
                 'ReferenceError'),
                ("try {console.log(n);let n=3} catch(e){console.log(e.name)}", 'ReferenceError'),
            ]:
                assert compile_js(source, mode, compact=compact)==output, source
                assert '%host-launch js_launch_v1' not in scm.read_text(), source

    # A single unknown use can expose the other properties. Keep the
    # original values, including getters and inherited reads after delete.
    for source, expected in [
        ("const a={x:1,y(){return 42}};console.log(eval('a.y()'))", '42'),
        ("const x={a:console.log(1),dead:()=>eval('1'),b:console.log(2)};", '1\n2'),
        ("const a=[...Array(2),()=>42,1];console.log(a[2]())", '42'),
        ("const x={a:0,...{x:40},b:2};console.log(x.x+x.b)", '42'),
        ("const x={a:21+21,b:()=>x.a};console.log((0,eval)('x.b()'))", '42'),
        ("try{const o={x:1,n};let n=2;console.log(o.x)}catch(e){console.log(e.name)}", 'ReferenceError'),
        ("let i=0;const a=[i++,()=>eval('1'),++i];console.log(i,a.length,a[2])", '2 3 2'),
        ("const a={get x(){return this.y},y:42};console.log(a.x)", '42'),
        ("const a={x(){return this.y},y:42};console.log((a.x)())", '42'),
        ("const a=[function(){return this[1]},42];console.log(a[0]())", '42'),
        ("const a={x:1,y:42};const {x,...rest}=a;console.log(rest.y)", '42'),
        ("const a={x:1,y:42};Object.defineProperty(Object.prototype,'x',{get(){return this.y}});"
         "delete (a.x);console.log(a.x)", '42'),
        ("const a=[,42];Object.defineProperty(Array.prototype,'0',{get(){return this[1]}});"
         "console.log(a[0])", '42'),
        ("const a=[()=>42,1];const b=a;b[1]=b[0];console.log(a[1]())", '42'),
        ("const a={x:42,y:(console.log('init'),0)};console.log(a.x)", 'init\n42'),
    ]:
        assert compile_js(source, compact=True)==expected, source

    # A discarded expression can still invoke a getter or throw. Keep
    # comma references detached from their receivers and eval indirect.
    for source, expected in [
        ("const o={f(){'use strict';console.log(this===undefined)}};"
         "(()=>import('./never.mjs'),o.f)();o.f()", 'true\nfalse'),
        ("var x=3;function f(){let x=4;return (()=>{},eval)('x')}console.log(f())", '3'),
        ("const o={x:42};console.log(delete (()=>{},o.x),o.x)", 'true 42'),
        ("try{[()=>0,x];let x}catch(e){console.log(e.name)}", 'ReferenceError'),
        ("({get x(){console.log(42)}}).x", '42'),
        ("const key={toString(){console.log('key');return 'a'}};({[key]:42})", 'key'),
    ]:
        assert compile_js(source, compact=True)==expected, source

    # The same image must choose the correct effects for runtime inputs.
    for mode in ('object','assembly'):
        source=("function tap(k,x){console.log(k);return x}"
                "const a=Boolean(Number(process.argv[1])), b=Boolean(process.argv[2]);"
                "if(tap(1,a)){if(tap(2,b))console.log(3);else console.log(4)}else console.log(5);"
                "console.log(tap(6,a)&&tap(7,b));"
                "console.log(a?tap(8,40):tap(9,42))")
        assert compile_js(source,mode,compact=True)=='1\n5\n6\nfalse\n9\n42'
        assert capture(binary,'1').strip()=='1\n2\n4\n6\n7\nfalse\n8\n40'
        assert capture(binary,'1','ok').strip()=='1\n2\n3\n6\n7\ntrue\n8\n40'
        assert capture(binary,'0','ok').strip()=='1\n5\n6\nfalse\n9\n42'
        assert '%host-launch js_argument_program_v1' in scm.read_text()

        # Both the direct host service and the realm must expose UTF-16.
        assert compile_js("console.log(String(process.argv[1]).length)",mode,compact=True)=='9'
        assert capture(binary,'a😀b').strip()=='4'
        assert compile_js("const a=process.argv[1]; if(a) console.log(a.length,a.charCodeAt(0),a.charCodeAt(1))",mode,compact=True)==''
        assert capture(binary,'😀').strip()=='2 55357 56832'

    # Abrupt completion cannot skip binding instantiation or swallow a
    # caught throw. A jump stops one list, even inside a switch or loop.
    for source, expected in [
        ("function f(){return ()=>v;var v=import('./never.mjs')}console.log(f()())",'undefined'),
        ("function f(){return g;function g(){return x}let x=3}"
         "try{f()()}catch(e){console.log(e.name)}",'ReferenceError'),
        ("function f(){return 42;console.log('marker')}"
         "console.log(f(),f.toString().includes('marker'))",'42 true'),
        ("function f(){try{return missing()}catch{}return 42}console.log(f())",'42'),
        ("function f(){try{return missing()}finally{return 42}console.log(1)}console.log(f())",'42'),
        ("function f(x){switch(x){case 0:break;import('./never.mjs');"
         "case 1:return g();function g(){return 3}default:return 5}return 2}console.log(f(0),f(1),f(2))",
         '2 3 5'),
        ("let n=0; loop:for(let i=0;i<3;i++){n++;if(!i)continue loop;else break loop;"
         "var x=import('./never.mjs')}console.log(n,x)",'2 undefined'),
        ("function* f(){return 42;yield 0}console.log(f().next().value)",'42'),
        ("async function f(){return 42;await import('./never.mjs')}f().then(x=>console.log(x))",'42'),
    ]:
        assert compile_js(source, compact=True)==expected, source
        assert '_scheme_js_op_DynamicImport' not in symbols(scm.read_text(), '--compact')[1], source

    # A hoisted function may only lose its TDZ check if every possible
    # entry follows the declaration. Include a transitive recursive use.
    for body, expected, checked in [
        ("const x=42; return recur(2)", '42', False),
        ("const x=recur(0); return x", 'ReferenceError', True),
        ("const cb=recur; const x=cb(2); return x", 'ReferenceError', True),
        ("const x=eval('recur(0)'); return x", 'ReferenceError', True),
    ]:
        source=("function run(){function recur(i){return read(i)}"
                "function read(i){return i?recur(i-1):x}"+body+"}"
                "try{console.log(run())}catch(e){console.log(e.name)}")
        assert compile_js(source)==expected, source
        assert ('(%js-check-let ' in scm.read_text())==checked, source

    # Test linker edges directly, independent of executable padding and
    # of local symbol stripping. Both compilation modes must execute.
    # An escaping native function needs ordinary identity and call dispatch.
    small = "var output=console.log; output('ready')"
    for mode in ('object', 'assembly'):
        assert compile_js(small, mode) == 'ready'
        lean = binary.stat().st_size
        # No relocation slots for dead builtins, including Math.log.
        assert '(%host-links js_methods_v8 #(#f))' in scm.read_text()
        libs = capture("otool", "-L", binary)
        assert not any(lib in libs for lib in ('/libicu', '/libada.', '/CoreFoundation.')), libs
        plan, refs = symbols(scm.read_text())
        assert plan == 'closed' and facilities(refs) == {'_scheme_js_console'}, refs
        assert all(name.startswith(('_scheme_slot_', '_scheme_js_op_'))
                   for name in refs - facilities(refs)), refs
        assert '(command-line)' not in scm.read_text()
        operations = {name.removeprefix('_scheme_js_op_') for name in refs if name.startswith('_scheme_js_op_')}
        assert operations == {'Init', 'PropertySites', 'ScriptBindings', 'SourceCompiler',
                              'GlobalRead', 'GetName', 'Call', 'DrainJobs'}, operations
        # The link graph must follow the same live declarations as code
        # generation, even when dead functions mention dynamic features.
        for discarded in [
            "function unused(){return eval('new Date()')}",
            "const a=()=>b(), b=()=>a()+JSON.stringify(new Map())",
            "if(false){globalThis.fetch(new URL('file:///'))}",
            "function f(){const x=()=>this; function gone(){return /x/} return 1} f()",
        ]:
            assert compile_js(discarded + ';' + small, mode) == 'ready'
            plan, refs = symbols(scm.read_text())
            assert plan == 'closed' and facilities(refs) == {'_scheme_js_console'}, discarded
        assert compile_js(small, mode, False) == 'ready'
        assert binary.stat().st_size > lean
        plan, refs = symbols(scm.read_text())
        assert plan == 'open' and {'_scheme_compile_datum', '_scheme_js_translate'} <= refs
        assert compile_js('function f(x){return eval(x)} console.log(f("x.length"))', mode) == '8'
        assert compile_js("console.log('ab'.replace('a','c'))", mode) == 'cb'
        assert '_scheme_js_patterns' in symbols(scm.read_text())[1]

    # AArch64 host call suffixes have multiple entry points. A normal
    # label on the interior of a fall-through sequence lets the linker
    # discard live instructions when dead stripping. Exercise a back edge,
    # both conditional arms and a throw after repeated, folded calls.
    repeated = """
        function run(obj, n) {
            let sum = 0;
            for (let j = 0; j < n; ++j) {
                if (obj.next(j)) sum += obj.f(j) + obj.f(j + 1);
                else sum -= obj.f(j) + obj.f(j + 2);
                if (sum > 50) throw new Error(String(j));
            }
            return sum;
        }
        const obj = {next(v) {return (v & 1) === 0}, f(v) {return v + 1}};
        console.log(run(obj, 12), run(obj, 13));
        obj.next = x => true;
        try {run(obj, 12)} catch (e) {console.log(e.message)}
    """
    for mode in ('object', 'assembly'):
        assert compile_js(repeated, mode, compact=True) == '-18 9\n6'
    text = capture(build/'scheme-asm', scm, '--compact')
    calls = re.findall(r'^bl (scs\d+)$', text, re.M)
    prefixes = re.findall(r'^(scs\d+):\n\.long (\d+)\n\.alt_entry scs\d+$', text, re.M)
    assert any(calls.count(label) > 1 and int(w) & 0xffe0ffff == 0xaa0003e0
               for label, w in prefixes), "expected a shared context move"

    # Several returns share a stack restore sequence. Check there are
    # actual users of the branch entry under both native writers above.
    returns = re.findall(r'^(scs\d+):\n((?:\.long \d+\n){3,})', text, re.M)
    assert any(words.endswith(f'.long {0xd65f03c0}\n') and text.count(f'b {name}\n') > 1
               for name, words in returns), "expected a shared return"

    # The outer function owns its sites, including a read in its
    # parameter default and a read from a closure escaping to the caller.
    # Re-entry during a getter must see a fully initialized table.
    for count, mode in [(255, 'object'), (256, 'assembly'), (257, 'object')]:
        reads = ''.join(f'void o.k{i};' for i in range(count))
        last = f'k{count - 1}'
        source = f"""
            function pick(o, n=o.k0) {{
                {reads}{reads}
                return () => n + o.{last};
            }}
            let hits=0, nested;
            const left=pick({{ get k0() {{
                if (!hits++) nested=pick({{ {last}:4, k0:5 }});
                return 7;
            }}, {last}:10 }});
            const right=pick({{ extra:2, k0:13, {last}:17 }});
            console.log(hits, nested(), right(), left());
        """
        assert compile_js(source, mode, compact=True) == '3 9 30 17'
        code = scm.read_text()
        width = 1 if count <= 256 else 2
        packed = b''.join(i.to_bytes(width, 'little')
                          for i in [0, *range(count), *range(count), count - 1])
        assert f'#u8x"{packed.hex()}"' in code, count
        assert re.search(r'\(if (sites\d+) #f \(set! \1 \(%host 1890 ', code), count
    assert compile_js(source, optimize=False) == '3 9 30 17'

    # All three line-record widths must report the exact site, including
    # a column that cannot be represented by a 16-bit integer.
    for spaces in (0, 200, 66542):
        stack = compile_js(" " * spaces + "function trace(){return Error('test').stack}\nconsole.log(trace())")
        assert f"entry.js:1:{spaces+25})" in stack and "entry.js:2:13" in stack, stack

    # Standalone host globals have independent installer relocations.
    # The clock used by Date reads TZ through process.env, and an open
    # registry must expose globals reachable through computed properties.
    hosts = {'process', 'commonjs', 'clock', 'console', 'bigints'}
    for source, expected, wanted in [
        ("1 + 2", '', set()),
        ("function f(process){return process};console.log(f([4]).pop())", '4', {'console'}),
        ("process.stdout.write('hello')", 'hello', {'process'}),
        ("console.log(typeof process.pid, typeof process.cwd(), process.argv.length>0)",
         'number string true', {'process','console'}),
        ("console.log(typeof performance.now())", 'number', {'clock','console'}),
        ("console.log(typeof module.exports)", 'object', {'commonjs','console'}),
        ("console.log(BigInt(7) + 5n)", '12n', {'bigints','console'}),
        ("console.log(new Date(0).getTime())", '0', {'bigints','console','process'}),
        ("console.log(typeof globalThis['perfor'+'mance'])", 'object', hosts),
    ]:
        assert compile_js(source) == expected, source
        _, refs = symbols(scm.read_text())
        actual = {s.removeprefix('_scheme_js_') for s in facilities(refs)}
        assert actual & hosts == wanted, (source, actual)
        assert ('(command-line)' in scm.read_text()) == ('process' in wanted), source

    # Queue producers include both explicit JS and calls that return a
    # promise or schedule callbacks from the native host.
    jobs = {'jobs', 'generators', 'dynamic'}
    for source, expected, wanted in [
        ("console.log((n=>n+1).call(null, 4))", '5', set()),
        ("function unused(){return Promise.resolve()} console.log('ok')", 'ok', set()),
        ("queueMicrotask(()=>console.log('later'))", 'later', {'jobs'}),
        ("Promise.resolve(42).then(console.log)", '42', {'jobs'}),
        ("Array.fromAsync([42]).then(a=>console.log(a[0]))", '42', {'jobs'}),
        ("process.stdout.write('sync ',()=>console.log('async'))", 'sync async', {'jobs'}),
        ("console.log(typeof new FinalizationRegistry(()=>{}).register)", 'function', {'jobs'}),
        ("new AsyncDisposableStack().disposeAsync().then(()=>console.log(42))", '42', {'jobs'}),
        ("const g=function*(){yield 42};console.log(g().next().value)", '42', {'jobs','generators'}),
        ("const f=async()=>41; f().then(x=>console.log(x+1))", '42', {'jobs','generators'}),
        ("const o={async *read(){yield 42}}; o.read().next().then(v=>console.log(v.value))",
         '42', {'jobs','generators'}),
        ("console.log((()=>0).constructor('return 42')())", '42', jobs),
        ("console.log(new Proxy({answer:42},{}).answer)", '42', jobs),
    ]:
        assert compile_js(source) == expected, source
        _, refs = symbols(scm.read_text())
        actual = {s.removeprefix('_scheme_js_') for s in facilities(refs)}
        assert actual & jobs == wanted, (source, actual)

    # Native libraries must still be loaded by the methods that use them.
    for source, expected, dylib in [
        ("console.log('straße'.toUpperCase())", 'STRASSE', '/libicuuc.'),
        ("console.log('e\\u0301'.normalize())", 'é', '/CoreFoundation.'),
        ("console.log(new URL('https://example.org/').href)", 'https://example.org/', '/libada.'),
    ]:
        assert compile_js(source) == expected
        assert dylib in capture("otool", "-L", binary), source

    # Every selected method creates a real native relocation. Calling
    # filter does not pull the sort implementation into this image.
    assert compile_js("console.log(Array.from('abc').filter(x=>x!=='b').join(''))") == 'ac'
    plan, refs = symbols(scm.read_text())
    assert plan == 'closed' and {'_scheme_js_Array_from', '_scheme_js_ArrayPrototype_filter'} <= refs
    assert '_scheme_js_ArrayPrototype_sort' not in refs
    for case, expected in [
        ("const a=[2,3]; let n=0; for(let i=0;i<a.length;i++)n+=a[i]; console.log(n)", '5'),
        ("console.log(Object.keys({a:1,b:2}).join(','))", 'a,b'),
        ("console.log('abc'.slice(1), ' x '.trimLeft().trimRight())", 'bc x'),
        ("const e={}; Object.defineProperty(e,'x',{value:1}); console.log(Object.hasOwn(e,'x'))", 'true'),
        ("console.log(Object.getOwnPropertyDescriptor([].__proto__, 'pop').value.name)", 'pop'),
        ("console.log('toSorted' in [], 'toWellFormed' in String.prototype)", 'true true'),
        ("function f(){'use strict';return this.x} console.log(f.call({x:1}))", '1'),
    ]:
        assert compile_js(case) == expected
        assert symbols(scm.read_text())[0] == 'closed', case

    for source, expected, edge in [
        ("console.log(Object.getPrototypeOf([]) === Array.prototype)", 'true', 'Object_getPrototypeOf'),
        ("const k='re'+'verse';console.log(Array.prototype.hasOwnProperty(k))", 'true', 'ArrayPrototype_reverse'),
        ("const suffix='erse'; const k='rev'+suffix;console.log([1,2][k]().join(''))", '21', 'ArrayPrototype_reverse'),
        ("let k='pop'; { const k='shift'; console.log([4,2][k]()) } console.log([4,2][k]())",
         '4\n2', 'ArrayPrototype_shift'),
        ("const k=((n)=>n)(1)?'push':'pop';console.log([1,2][k](3))", '3', 'ArrayPrototype_pop'),
        ("console.log([1,2][(console.log(42), 'pop')]())", '42\n2', 'ArrayPrototype_pop'),
        ("console.log(Reflect.get(Array.prototype, `reverse`).name)", 'reverse', 'ArrayPrototype_reverse'),
        ("console.log(Object.fromEntries([['answer',42]]).answer)", '42', 'Object_fromEntries'),
        ("console.log(Object.assign({x:1},{y:42}).y)", '42', 'Object_assign'),
        ("console.log(Reflect.get({get x(){return 42}},'x'))", '42', 'Reflect_get'),
        ("console.log(Reflect.has(Array.prototype,'reverse'))", 'true', 'ArrayPrototype_reverse'),
        ("console.log(Reflect.getOwnPropertyDescriptor(Array.prototype,'pop').value.name)",
         'pop', 'ArrayPrototype_pop'),
        ("const a={}; Reflect.set(a,'x',42);console.log(a.x,Reflect.deleteProperty(a,'x'))",
         '42 true', 'Reflect_deleteProperty'),
        ("console.log(String.prototype.hasOwnProperty('match'))", 'true', 'patterns'),
        ("console.log(Object.prototype.hasOwnProperty.call(Array.prototype,'pop'))",
         'true', 'ArrayPrototype_pop'),
        ("function receiver(){console.log('first');return {x:1}} console.log(receiver().propertyIsEnumerable('x'))",
         'first\ntrue', 'console'),
    ]:
        assert compile_js(source) == expected, source
        plan, refs = symbols(scm.read_text())
        assert plan == 'closed' and '_scheme_js_' + edge in refs, (source, refs)

    # A spread can supply the key, and a method passed as a value can be
    # called by somebody else. The original owner must then be complete.
    for source, expected in [
        ("const args=[Array.prototype,'reverse'];console.log(Reflect.has(...args))", 'true'),
        ("const k=['re','verse'].join('');console.log(Array.prototype.hasOwnProperty(k))", 'true'),
        ("let k='shift';function change(){k='pop'} change(); console.log([4,2][k]())", '2'),
        ("const k='con'+'structor';console.log((()=>0)[k]('return 42')())", '42'),
        ("try { const a=b,b=a; console.log([][a]) } catch(e) { console.log(e.name) }", 'ReferenceError'),
        ("const read=Reflect.get; console.log(read(()=>{},'constructor')('return 42')())", '42'),
        ("console.log(Reflect.get(()=>{},'constructor')('return 42')())", '42'),
        ("Object.assign(Array.prototype, {pop:42}); console.log(Object.keys(Array.prototype).includes('pop'))", 'false'),
    ]:
        assert compile_js(source) == expected, source
        assert symbols(scm.read_text())[0] == 'open', source

    # A property definition creates no read of a same-named builtin.
    # Destructuring, including shorthand assignment, really looks it up.
    for source, expected in [
        ("class C { constructor(x){ this.x=x } } console.log(new C(7).x)", '7'),
        ("function f(require,Function,Date){return require+Function+Date} console.log(f(1,2,3))", '6'),
        ("const o={constructor:2,require:3}; console.log(Object.keys(o).length)", '2'),
        ("const k='constructor'; const o={[k]:1}; console.log(Object.keys(o)[0])", 'constructor'),
        ("const {reverse}=Array.prototype; console.log(reverse.call([1,2]).join())", '2,1'),
        ("var Date, Array; console.log(typeof Date,typeof Array)", 'function function'),
    ]:
        assert compile_js(source) == expected, source
        plan, refs = symbols(scm.read_text())
        assert plan == 'closed' and '_scheme_js_translate' not in refs, (source, refs)
    for stmt in ['const {constructor:make}=fn', 'let make; ({constructor:make}=fn)',
                 'let constructor; ({constructor}=fn); const make=constructor',
                 'const {constructor}=fn; const make=constructor',
                 'const key="constructor"; const {[key]:make}=fn']:
        assert compile_js("const fn=()=>0;" + stmt + ";console.log(make('return 9')())") == '9', stmt
        assert symbols(scm.read_text())[0] == 'open', stmt

    # Several cache layouts coexist in one unit. A nested computed
    # read must not reuse another closure's key or a shape descriptor.
    assert compile_js("""
        function reader(key) { return o=>o[key]; }
        const a=reader("hello"), b=reader("world");
        const p={hello:3, world:4}, q={world:5, hello:6};
        console.log(a(p), b(q), b(p), a(q), a({hello:7}));
    """, compact=True) == '3 5 4 6 7'
    code = scm.read_text()
    assert '#("hello" "world")' in code and '#("world" "hello")' in code
    assert '%js-get-member ' in code
    assert not any(op in code for op in ('(%host 82 ', '(%host 80)'))

    # Static methods need both the global and the name, whereas a
    # primitive can implicitly reach its prototype without that global.
    for case, expected, wanted, absent in [
        ("console.log((x=>x+1).bind(null,4)(), (x=>x).apply(null,[3]))", '5 3',
         {'FunctionPrototype_bind', 'FunctionPrototype_apply'},
         {'FunctionPrototype_call', 'ObjectPrototype_hasOwnProperty'}),
        ("console.log(Object.hasOwn({x:1},'x'),({x:1}).propertyIsEnumerable('x'))", 'true true',
         {'Object_hasOwn','ObjectPrototype_propertyIsEnumerable'},
         {'FunctionPrototype_call','ObjectPrototype_hasOwnProperty'}),
        ("console.log(Object.prototype.hasOwnProperty.call({x:1},'x'))", 'true',
         {'FunctionPrototype_call','ObjectPrototype_hasOwnProperty'}, {'Object_hasOwn'}),
        ("console.log(({x:1}).hasOwnProperty('x'))", 'true',
         {'ObjectPrototype_hasOwnProperty'}, {'Object_hasOwn','FunctionPrototype_call'}),
        ("console.log(Object.prototype.isPrototypeOf({}))", 'true',
         {'ObjectPrototype_isPrototypeOf'}, {'ObjectPrototype_hasOwnProperty'}),
        ("console.log(Symbol.keyFor(Symbol.for('x')), isFinite('0'))", 'x true',
         {'Symbol_keyFor','Symbol_for','GlobalNumbers_isFinite'}, {'GlobalNumbers_isNaN'}),
        ("let a={};a.__defineGetter__('x',()=>3);console.log(a.__lookupGetter__('x')())", '3',
         {'ObjectPrototype___defineGetter__','ObjectPrototype___lookupGetter__'},
         {'ObjectPrototype___defineSetter__','ObjectPrototype___lookupSetter__'}),
        ("console.log(Math.sqrt(9), Number.isFinite(0))", '3 true',
         {'Math_sqrt','Number_isFinite'}, {'Math_hypot','Number_isInteger'}),
        ("console.log(Iterator.from([1,2]).take(1).toArray().join(','))", '1',
         {'Iterator_from','IteratorPrototype_take','IteratorPrototype_toArray'}, {'Iterator_zip','Array_from'}),
        ("console.log((3.25).toFixed(1), Object.keys({a:1})[0])", '3.3 a',
         {'NumberPrototype_toFixed','Object_keys'}, {'NumberPrototype_toPrecision','Math_log'}),
        ("Promise.all([1,2]).then(v=>console.log(v.join(',')))", '1,2',
         {'Promise_all'}, {'Promise_any','Promise_race'}),
    ]:
        assert compile_js(case) == expected, case
        plan, refs = symbols(scm.read_text())
        optional = {s.removeprefix('_scheme_js_') for s in facilities(refs)}
        assert plan == 'closed' and wanted <= optional and not (absent & optional), (case, optional)

    program.write_text("function undefined(){} console.log('bad')")
    scm.write_text(emit(program))
    capture(driver(env, 'scheme-aot'), '--with-coil-js', scm, '-o', binary, env=env)
    failure = subprocess.run([binary], capture_output=True, timeout=30)
    assert failure.returncode and not failure.stdout and b'TypeError' in failure.stderr, failure

    for case, expected in [
        ("var Infinity=7, undefined=3, NaN=0; console.log(Infinity,undefined,NaN)", 'Infinity undefined NaN'),
        ("var console, toString; console.log(typeof console,typeof toString)", 'object undefined'),
        ("var y=82; function f(){return this}; console.log(f().y)", '82'),
        ("function local(){let y=9;function indirect(){return y};return eval('indirect()')} console.log(local())", '9'),
        ("function f(){return 44} const key='constructor'; console.log((()=>{})[key]('return f()')())", '44'),
        ("const {constructor:C}=()=>{}; console.log(C('return 123')())", '123'),
        ("const { 'constr\\u0075ctor':Make } = () => {}; console.log(Make('return 5')())", '5'),
        ("const k='constructor'; console.log((()=>{})[k]('return 7')())", '7'),
        ("let i=1;const f=()=>i='constructor'; f(); console.log((()=>{})[i]('return 3')())", '3'),
        ("let i=1;[i]=['reverse'];console.log([2,3][i]().join(''))", '32'),
        ("console.log(String.prototype.hasOwnProperty('match'))", 'true'),
        ("const k='reve'+'rse';console.log(Object.hasOwn(Array.prototype,k))", 'true'),
        ("console.log(Object.hasOwn(...[Array.prototype,'reverse']))", 'true'),
        ("const d=Object.getOwnPropertyDescriptor(()=>{},'name');console.log(typeof d.value)", 'string'),
        ("console.log(Object.getOwnPropertyDescriptor((()=>{}).__proto__,'constructor').value('return 75')())", '75'),
        ("console.log(Object.getOwnPropertyDescriptor(Array.prototype,'pop').value.name)", 'pop'),
        ("const k='re'+'peat';console.log('a'[k](4))", 'aaaa'),
        ("const f=eval; let b=12; console.log(f('b+1'))", '13'),
        ("console.log(globalThis['Date'].UTC(1970,0,1))", '0'),
        ("console.log(new Map([[1,3]]).get(1), new Uint8Array([41])[0])", '3 41'),
        ("console.log(new DataView(new ArrayBuffer(8)).getBigUint64(0).toString())", '0'),
        ("console.log(JSON.stringify([2,3]),(4n**2n).toString())", '[2,3] 16'),
        ("console.log(({test(){return 23}}).test('x'), ({get(){return 9}}).get('x'))", '23 9'),
    ]:
        actual = compile_js(case)
        assert actual == expected, (case, actual)

    assert symbols('(define (sum a b) (+ a b)) (display (sum 1 2))')[0] == 'closed'
    for source in ["(define e eval) (e '(+ 1 2))", '(load "extra.scm")',
                   "(environment '(scheme base))", '(import (scheme base))']:
        plan, refs = symbols(source)
        assert plan == 'open' and '_scheme_compile_datum' in refs, source
    print('ok lexical liveness, early errors, linker dependencies and runtime evaluation')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='coil-js-links-') as directory:
        main(Path(directory))

