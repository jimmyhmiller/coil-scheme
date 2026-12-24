# coil-scheme

An R7RS-small Scheme written in Coil. The expander turns each top-level form into a tree, the compiler lowers procedures to CIR, and Coil's native backend generates machine code. You can link a standalone executable ahead of time or compile forms as they load.

Install Coil and keep its matching source checkout at `../coil` for the native backend. Run `make` to build both the interactive driver and the standalone tools on Apple Silicon macOS.

```sh
make build/scheme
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

In December 2026 benchmarks on an Apple M2 Max, Coil Scheme (`-O2`) was faster overall than Chez Scheme 10.3.0 (`--optimize-level 2`) on both suites.

| Suite | Coil Scheme wins | Reduction in execution time |
| --- | ---: | ---: |
| R7RS | 51 of 57 | 28% |
| Jolt runtime | 13 of 13 | 22% |

The percentages compare execution time using the geometric mean of each suite’s Coil-to-Chez time ratios. The timings exclude compilation and startup.

Both implementations completed all 57 programs in [ecraven's R7RS suite](https://github.com/ecraven/r7rs-benchmarks). The comparison pairs a follow-up Coil run with the December 6 Chez baseline. Run `COIL_FLAGS=-O2 bench/r7rs.sh` to time both implementations and write `out/bench/results.csv`.

For Jolt, the December 17 comparison used three rounds of three timed runs per benchmark. We took the median within each round, then the median across rounds. The separate `compile-forms` benchmark failed on both hosts and is excluded. The drivers live in the sibling Jolt checkout under `../jolt/host/coil/`.

Calls of known procedures (bound by `let`, `letrec`, named `let` or an internal `define`, and never assigned) skip the procedure check; eligible self tail calls are jumps, with an identity guard for global bindings. Pure recursive numeric procedures can also get an entry with register arguments and direct recursion. It checks argument tags and any global recursive binding at entry. For `fib`, the base case returns before opening a native frame. Flonum loops and recursive calls keep their values unboxed. The ordinary entry handles other numeric types, overflow, rebinding, and recursion beyond the specialized entry's native depth limit. Recursive calls in that fallback stay in the ordinary entry. When a recursive call supplies the last argument to a tail call, eligible fixnum procedures use a loop that stores pending arguments in spare Scheme stack slots.

`SCHEME_DUMP_CODE=DIR` writes each procedure's machine code to `DIR`, with an index of addresses, for reading with a disassembler.

## Layout

The [core package](core/Coil.toml) provides the compiler, runtime, readers and Scheme libraries. The [main package](Coil.toml) selects the standard object layouts, primitives and compiler operations in `profile/`. An embedder can depend on the core package and supply its own declarations and operations. Every tool that reads the same image must use the same profile.

- `src/lang/`: the languages' readers.
- `src/scheme/`: files written in them.
- `src/rt/`: the runtime (heap and collector, data, numbers, reader, printer, ports, slow paths).
- `src/compiler/`: the expander, `syntax-rules`, the tree, and CIR generation.
- `src/boot.coil`, `src/main.coil`: start-up and the driver.
- `bench/`: the benchmark runner and Chez's R7RS shim.
- `tests/`: the tests.

The design and progress notes are in the `coil-scheme` pads.
