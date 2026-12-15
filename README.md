# coil-scheme

An R7RS-small Scheme written in Coil. The expander turns each top-level form into a tree, the compiler lowers procedures to CIR, and Coil's native backend generates machine code. You can link a standalone executable ahead of time or compile forms as they load.

```sh
coil build src/main.coil --release -O3 -o build/scheme
build/scheme program.scm      # run a program
build/scheme                  # a REPL
tests/run.sh                  # the tests (the small ones also with the collector run at every allocation)
bench/r7rs.sh [NAME…]         # the r7rs-benchmarks suite, here and on Chez Scheme
```

## Standalone executables

On Apple Silicon macOS, run the following from this checkout with Coil, Make and the Xcode command line tools installed.

```sh
./scheme-aot tests/scheme/first.scm -o build/first
build/first
tests/aot.sh
bench/r7rs.sh --aot                 # all 57 workloads, results in out/bench/aot.csv
bench/r7rs.sh --aot fib fft ack     # or just these workloads
bench/compare-aot.py fib fft ack    # compare with build/scheme -O2
```

The comparison script reports median seconds over three fresh processes per mode and alternates launch order. Kernel times come from the benchmark harness. Wall times also include process startup and, for the load-time driver, compilation. Executable construction happens before timing.

The first invocation builds the compiler and runtime archive. Run `make -j2 aot` to build both in advance. Run `make -B aot` after changing Coil or its native backend outside this checkout. The executable needs only the system libraries and any data files the program opens. Its first command-line element is the executable path. All following arguments go to Scheme.

The static compiler uses the optimizing backend at level 2 for every procedure, including the prelude and top-level code. It expands includes and libraries at build time. Initializers and program I/O run in source order when the executable starts. Runtime `load` still opens the requested file. The executable retains the compiler for dynamically supplied code and restores the expander on demand for `eval` and `environment`.

The compiler writes a relocatable arm64 Mach-O object directly. Use `SCHEME_AOT_FORMAT=assembly` to inspect the alternative assembly path. Known entry calls and tail jumps use direct branches. The linker resolves tagged literal addresses, global cells, closure entries and runtime metadata. The object writer traces the same value fields as the collector, so shared and cyclic objects keep their identity. Startup registers the cells as GC roots and installs the saved guards. The first dynamic symbol lookup loads the reachable interned names.

See [the image writer](src/compiler/image.coil), [the compiler driver](src/aot.coil) and [executable startup](src/startup.coil). The linked code format currently targets arm64 Mach-O.

## JavaScript through Coil Scheme AOT

The default JavaScript compiler is [coil-js](src/js). It is written in
Coil and uses a declarative JavaScript grammar. It emits Scheme, which
`scheme-asm` compiles to native code. Both frontends use the same Scheme
collector and JavaScript runtime. The native executable can compile
dynamically supplied code for `eval` and the function constructors.

```sh
make -j4 coil-js
./coil-js bench/js/squares.js -o build/squares
build/squares -
./coil-js --emit-scheme bench/js/squares.js -o build/squares.scm
./scheme-aot --with-coil-js --compact build/squares.scm -o build/squares-small
python3 tests/coil-js.py --stress
bash tests/aot-compact.sh --with-coil-js
```

`--compact` uses shared runtime helpers and the fast native backend
for application code. The default standalone command optimizes for
execution speed. For Node projects, the sibling
[`portable-node`](../portable-node/project.md) checkout resolves the
project and links Node library components into the same native image.
See [the setup and benchmark guide](bench/js/README.md) for dependencies,
standards checks and benchmark commands.

### HopC comparison

`./hop-coil` runs Hopc with `-s` to emit Scheme. A form reader and adapter
translate the Hop dialect to Scheme accepted by `./scheme-aot`. The same
compiler, frame layout and collector as the standalone Scheme command
above run the resulting program. The executable links JavaScript runtime
primitives and PCRE2 statically. See [the setup and benchmark guide](bench/js/README.md).

```sh
bench/js/setup.sh
HOP_COIL_DUMP=out/forms ./hop-coil bench/js/squares.js -o build/squares
build/squares -                     # 91620376576
tests/hop-coil.sh
bench/js/apps/run.py all --rounds 2 # warmed Node and Coil, ten npm workloads and N-body
```

Inspect `out/forms/hop.scm` and `out/forms/program.scm` to see both stages.
To rebuild from the latter, run
`./scheme-aot --with-js-runtime out/forms/program.scm -o build/squares`.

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

A procedure's code is a native function, `code(ctx, fp, closure, n, retry)`. A call that is not in tail position is a native call, so the processor predicts its return; a tail call is a native tail call, so tail calls are always proper. Scheme frames live on a Scheme stack of their own, a fixed reservation that never moves: the closure, the arguments, then the procedure's locals and temporaries. The native stack holds only what the backend saves there. Before a call, a procedure stores the variables it still needs after it in its frame, and loads them back after. A `do` loop runs inside its enclosing procedure. Allocating loops can keep the heap cursor and limit in registers and publish the cursor on exit and before calls.

`call/cc` uses a small token when the compiler can prove the callback only discards the continuation, invokes it in tail position, or forwards it to a tail call. Tail calls check that the actual receiver can accept a token. Before an ordinary receiver can observe it, the runtime converts the token to a full continuation and retains the resulting procedure's identity across reentry.

A full continuation saves registers with `_setjmp` and copies the live portions of both stacks into a single heap allocation that also holds the continuation and its procedure. The native stack image includes the jump buffer. Invoking a full continuation runs any required `dynamic-wind` transitions, restores both stacks, and jumps to the saved registers. Capture and reinstatement of full continuations scale with stack depth.

### The collector

The collector is precise and copying (Cheney), with two semispaces that it alternates between. Compiled code keeps Scheme values in CIR variables. Before anything that can collect, it stores the ones still needed after it to their frame slots, and after it, it loads them back. Values never have the low bits `111`, so a header word can always be told from a value. That lets the collector scan to-space linearly with pairs headerless, and a moved pair is recognised by its first word. Symbols, global cells and the program's literals live in an immortal space that is never moved.

`SCHEME_GC_STRESS=1` collects at every allocation, compiled or runtime. The test runner uses it on the small tests, and it found every collector bug so far.

## Performance

`bench/r7rs.sh` runs the 57 programs of ecraven's r7rs-benchmarks here and on Chez Scheme 10 (`--optimize-level 2`), on an Apple M-series Mac. `COIL_FLAGS=-O2` selects this Scheme's highest optimization level. At that level all 57 workloads completed on the M2 Max. In the latest run Coil Scheme beat Chez on 21 workloads and took 1.27× as long by geometric mean. Recursive list construction brought `divrec` to 1.01 s versus 1.29 s for Chez. Bulk copying brought `string` to 0.37 s versus 0.84 s, and an explicit stack for pending numeric calls brought `ack` to 0.98 s versus 1.53 s. Rest-list optimizations brought `deriv` from 3.59 s to 2.08 s. Avoiding full continuation captures in tail calls brought `ctak` from 8.17 s to 0.41 s versus 0.45 s for Chez. That change and constant-step loop optimization brought `fibc` from 4.25 s to 0.32 s versus 0.33 s. Direct vector construction helped bring `scheme` from 6.05 s to 3.47 s, and `paraffins` finished at 1.41 s versus 3.31 s for Chez.

Calls of known procedures (bound by `let`, `letrec`, named `let` or an internal `define`, and never assigned) skip the procedure check; eligible self tail calls are jumps, with an identity guard for global bindings. Pure recursive numeric procedures can also get an entry with register arguments and direct recursion. It checks argument tags and any global recursive binding at entry. For `fib`, the base case returns before opening a native frame. Flonum loops and recursive calls keep their values unboxed. The ordinary entry handles other numeric types, overflow, rebinding, and recursion beyond the specialized entry's native depth limit. Recursive calls in that fallback stay in the ordinary entry. When a recursive call supplies the last argument to a tail call, eligible fixnum procedures use a loop that stores pending arguments in spare Scheme stack slots.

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
