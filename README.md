# coil-scheme

An R7RS-small Scheme written in Coil. Every top-level form is compiled as it is loaded: the expander turns it into a tree, the compiler turns each procedure into CIR, and Coil's native backend turns that into machine code in the running process. Nothing is interpreted.

```sh
coil build src/main.coil --release -O3 -o build/scheme
build/scheme program.scm      # run a program
build/scheme                  # a REPL
tests/run.sh                  # the tests (the small ones also with the collector run at every allocation)
bench/r7rs.sh [NAME…]         # the r7rs-benchmarks suite, here and on Chez Scheme
```

## Standard conformance

Chibi Scheme's R7RS test suite (`tests/r7rs/r7rs-tests.scm`) passes 1239 of its 1240 tests. The one failure is a test that expects `(string->number "#x4000000000000001/3e1")` to be `#f`. In radix 16 `3e1` is the digits of 993, so by R7RS's grammar this is the ratio 4611686018427387905/993, which is what we return.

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

A procedure's code is a native function, `code(ctx, fp, closure, n)`. A call that is not in tail position is a native call, so the processor predicts its return; a tail call is a native tail call, so tail calls are always proper. Scheme frames live on a Scheme stack of their own, a fixed reservation that never moves: the closure, the arguments, then the procedure's locals and temporaries. The native stack holds only what the backend saves there. Before a call, a procedure stores the variables it still needs after it in its frame, and loads them back after.

`call/cc` copies the Scheme stack, the part of the native stack Scheme is running on, and the registers (with `_setjmp`). Calling the continuation copies both back and jumps there. This makes capturing cost as much as the stack is deep, which is the design's weak spot: see below.

### The collector

The collector is precise and copying (Cheney), with two semispaces that it alternates between. Compiled code keeps Scheme values in CIR variables. Before anything that can collect, it stores the ones still needed after it to their frame slots, and after it, it loads them back. Values never have the low bits `111`, so a header word can always be told from a value. That lets the collector scan to-space linearly with pairs headerless, and a moved pair is recognised by its first word. Symbols, global cells and the program's literals live in an immortal space that is never moved.

`SCHEME_GC_STRESS=1` collects at every allocation, compiled or runtime. The test runner uses it on the small tests, and it found every collector bug so far.

## Performance

`bench/r7rs.sh` runs the 57 programs of ecraven's r7rs-benchmarks here and on Chez Scheme 10 (`--optimize-level 2`), on an Apple M-series Mac; `COIL_FLAGS=-O2` passes options to this Scheme. All 57 run correctly. By geometric mean of the time ratios, Chez is 3.8 times faster at the default level and 3.2 times at `-O2` (which compiles about 7 times slower: 0.75 s instead of 0.1 s for an 11,000-line program). We are faster on `string` (2x), `mperm` and `array1`. The slowest are `ctak` and `fibc` (30 to 60 times), which capture a continuation at nearly every call and so copy the stack each time.

Calls of known procedures (bound by `let`, `letrec`, named `let` or an internal `define`, and never assigned) skip the procedure check; a procedure's tail calls of itself are jumps. The remaining distance to Chez on call-heavy code is mostly the native calling convention: every Scheme call saves and restores callee-saved registers, and the backend lays guards' slow paths out inline.

`SCHEME_DUMP_CODE=DIR` writes each procedure's machine code to `DIR`, with an index of addresses, for reading with a disassembler.

## Layout

- `src/lang/`: the languages' readers.
- `src/scheme/`: files written in them.
- `src/rt/`: the runtime (heap and collector, data, numbers, reader, printer, ports, slow paths).
- `src/compiler/`: the expander, `syntax-rules`, the tree, and CIR generation.
- `src/boot.coil`, `src/main.coil`: start-up and the driver.
- `bench/`: the benchmark runner and Chez's R7RS shim.
- `tests/`: the tests.

The design and progress notes are in the `coil-scheme` pads.
