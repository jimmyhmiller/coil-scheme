# coil-scheme

An R7RS-small Scheme written in Coil. Every top-level form is compiled as it is loaded: the expander turns it into a tree, the compiler turns each procedure into CIR, and Coil's native backend turns that into machine code in the running process. Nothing is interpreted.

```sh
coil build src/main.coil --release -O3 -o build/scheme
build/scheme program.scm      # run a program
build/scheme                  # a REPL
tests/run.sh                  # the tests, normally and with the collector run at every allocation
bench/r7rs.sh [NAME…]         # the r7rs-benchmarks suite, here and on Chez Scheme
```

## Standard conformance

Chibi Scheme's R7RS test suite (`tests/r7rs/r7rs-tests.scm`) passes 1239 of its 1240 tests, with and without the collector stress mode. The one failure is a test that expects `(string->number "#x4000000000000001/3e1")` to be `#f`. In radix 16 `3e1` is the digits of 993, so by R7RS's grammar this is the ratio 4611686018427387905/993, which is what we return.

Every standard library is provided: `(scheme base)`, `char`, `complex`, `cxr`, `eval`, `file`, `inexact`, `lazy`, `load`, `process-context`, `read`, `repl`, `time`, `write` and `r5rs`. The numeric tower is complete: fixnums, bignums, exact rationals, flonums and complex numbers. So are first-class re-entrant continuations with `dynamic-wind`, proper tail calls everywhere (through `apply` too), hygienic `syntax-rules`, `define-library` and `cond-expand`. Characters and strings are full Unicode, and case conversion uses the full mappings (`(string-upcase "ß")` is `"SS"`).

## How it is built

The runtime and the compiler are written in Coil, and the facts that would otherwise be repeated across them are written once, in small languages of their own. Each is a Coil reader (`src/lang/`) that turns a file into a Coil module at build time.

| Language | File | What it says | What it makes |
| --- | --- | --- | --- |
| `.objects` | [`src/scheme/scheme.objects`](src/scheme/scheme.objects) | How a value's low bits tag it, the immediates, and every heap object's fields | Tests, accessors, the byte offsets compiled code uses, and what the collector needs from a header (an object's size and which of its words are values) |
| `.prims` | [`src/scheme/scheme.prims`](src/scheme/scheme.prims) | Each primitive's inline cases (guards and a result in CIR operations) and its slow path | The expander's table of primitives, and the code that writes each one's CIR |
| `.casing` | [`src/scheme/special.casing`](src/scheme/special.casing) | Case mappings longer than one character (generated from Unicode data by `tools/gen-casing.py`) | Tables for `string-upcase`, `string-downcase` and `string-foldcase` |
| `.scm` | [`src/scheme/prelude.scm`](src/scheme/prelude.scm) | Most of the standard library, in Scheme | Its text, compiled when the system starts |

### Calls and the stack

Every transfer of control is a tail call of `code(ctx, fp, x, n, k)`. Frames live on a Scheme stack of their own: return code, return index, the closure, the arguments, then locals. A procedure's CIR function dispatches on `k`: 0 enters it, and an even `k` is the point its `k`-th call returns to. No native stack builds up, so tail calls are always proper. Frames hold no addresses of the stack, so the stack can grow by moving, and `call/cc` is a copy of it.

### The collector

The collector is precise and copying (Cheney). Compiled code keeps Scheme values in CIR variables. Before anything that can collect, it stores the live ones to their frame slots, and after it, it loads them back. Values never have the low bits `111`, so a header word can always be told from a value. That lets the collector scan to-space linearly with pairs headerless, and a moved pair is recognised by its first word. Symbols, global cells and the program's literals live in an immortal space that is never moved.

`SCHEME_GC_STRESS=1` collects at every allocation, compiled or runtime. The test runner uses it, and it found every collector bug so far.

## Layout

- `src/lang/`: the languages' readers.
- `src/scheme/`: files written in them.
- `src/rt/`: the runtime (heap and collector, data, numbers, reader, printer, ports, slow paths).
- `src/compiler/`: the expander, `syntax-rules`, the tree, and CIR generation.
- `src/boot.coil`, `src/main.coil`: start-up and the driver.
- `bench/`: the benchmark runner and Chez's R7RS shim.
- `tests/`: the tests.

The design and progress notes are in the `coil-scheme` pads.
