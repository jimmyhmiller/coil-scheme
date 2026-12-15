# JavaScript through Coil Scheme AOT

[Historical results and reproduction commands](RESULTS.md) include the
Scriptc and js-compiled suites, ten library workloads and N-body.

## Native Coil frontend

Run from the repository root on an Apple Silicon Mac. Build with Coil,
Make, Xcode command line tools, PCRE2, ada-url, ICU4C, libuv and OpenSSL.
The native backend is in the sibling `../coil` checkout. The grammar build
uses a pinned revision of `../hl` (override with `HL_ROOT`). It extracts
the core and syntax packages into `out/js/coil-frontend` and applies the
compatibility patch there. Node, npm and Python 3 run the comparisons.

```sh
make -j4 coil-js
./coil-js --ast bench/js/squares.js -o build/tree.txt
./coil-js --emit-scheme bench/js/squares.js -o build/squares.scm
./scheme-aot --with-coil-js build/squares.scm -o build/squares
./coil-js --compact bench/js/squares.js -o build/compact
python3 tests/coil-js.py --stress
python3 tests/coil-js.py --compact --stress
python3 tests/coil-js.py --standard --stress
bash tests/hop-coil-components.sh coil-js
bash tests/aot-compact.sh --with-coil-js
```

The first two Python runs compare observable results with Node. The
standard suite checks independent assertions, including cases where
Node versions disagree with the specification. Test262 translation,
native execution, and Node library compatibility are separate checks.
Use `--frontend coil-js` for native Coil and `--frontend hop-coil` to
compare the older pipeline in the benchmark runners. Large application
builds with the Node standard library use the sibling portable-node
project's `npm run bench:cold` benchmark.

## HopC toolchain and benchmark fixtures

Run from the repository root on Apple Silicon macOS. The local build
uses Coil, Make, Xcode command line tools, Homebrew Bigloo 4.7b, libuv,
OpenSSL 4, PCRE2 with its 32-bit library, ada-url, ICU4C 73 or newer, Node 26.5.0, npm and Python 3.
Set `PCRE2_PREFIX`, `ADA_PREFIX` and `ICU_PREFIX` if those libraries are installed outside
the default Homebrew paths.

```sh
bench/js/setup.sh
make -j4 js-aot
HOP_COIL_DUMP=out/forms ./hop-coil bench/js/squares.js -o build/squares
build/squares -                    # 91620376576
otool -L build/squares
tests/hop-coil.sh
```

Setup fetches pinned Hop and jsbench revisions, applies the patches in
`src/hopc`, builds Hop under `out/js` and installs the locked benchmark
packages in `out/js/apps`. System libraries must already be installed.
The first argument to the executable serves as the script name, so
`./program - 10` gives the script the same numeric argument as
`node program.js 10`.

## Compilation

1. [hop-coil](../../hop-coil) checks early syntax errors with the pinned
   Acorn parser and passes the input to Hopc with `-s` and the Scheme host
   option to stop after emitting Scheme. The patches preserve operations
   such as class construction that would otherwise depend on Hop's object
   layout or Bigloo macros.
2. Bigloo reads these forms at build time. The [adapter](../../src/hopc/coil/lower.cjs)
   runs under Node and consumes the serialized Scheme forms. It translates
   the dialect, resolves lexical bindings and emits calls to Scheme
   primitives for JavaScript operations. Unsupported forms fail compilation.
3. [scheme-aot](../../scheme-aot) compiles the adapted Scheme into ARM64
   assembly and links it with the Coil Scheme runtime, JavaScript primitives
   PCRE2 and ICU. The executable runs independently of Node, Hop and Bigloo.
   Its dynamic dependencies on this Mac include libada, libicuuc, CoreFoundation, libc++ and libSystem.

With `HOP_COIL_DUMP` set as above, inspect `out/forms/hop.scm` for Hopc's
output and `out/forms/program.scm` for the Coil compiler input. Recompile
the saved Scheme with the following command.

```sh
./scheme-aot --with-js-runtime out/forms/program.scm -o build/squares
```

Use `--module` to select the ECMAScript module goal for a `.js` entry
point. A `.mjs` file selects that goal automatically. For other files the
driver tries script syntax first, unless `--script` forces the script goal.

```sh
HOP_COIL_DUMP=out/modules ./hop-coil --module tests/hop-coil/module-cycles.js -o build/cycles
build/cycles
```

[The linker](../../src/hopc/coil/modules.cjs) resolves relative file
requests and passes each JavaScript unit to Hopc. The dump includes
`hop.scm`, `module-<id>.scm`, `graph.json` and the linked `program.scm`.
Imports refer to live bindings. The runtime tracks dependency cycles,
top-level await and repeated imports of both successful and failed modules.
An optional `--module --prelude harness.js` evaluates a script in the
global environment before evaluating the graph.

Dynamic import is limited to files discoverable at build time. The guest
computes the specifier and options at runtime. An uncompiled target rejects
the promise. JSON modules require a `type` attribute of `"json"`. The build
checks the grammar and the executable creates the exported value once.

`tests/hop-coil.sh` checks JavaScript fixtures against Node, repeats them
with `SCHEME_GC_STRESS=1` and compares all fields of every body in N-body
at steps 0, 1, 17 and 1,000. The host provides a subset of ECMAScript
and Node APIs. The workloads below exercise packaged library code with a
synchronous entry point. They do not test a Node module loader or server I/O.

## Object shapes and inline caches

[The runtime](../../src/hopc/coil/objects.cc) shares shapes between
objects that have the same ordered property names and descriptor flags.
Values stay on the object. Adding a property follows a cached transition.
Changing a descriptor or deleting a property rebuilds the affected suffix
of the shape, so a later insertion preserves JavaScript enumeration order.
An object can grow beyond its inline slots without changing the slot
numbers on its shape.

For static names the AOT compiler emits guards and direct loads or
stores at each access site. A site can remember several receiver shapes.
Computed names use a shared cache with a key comparison. Negative lookups
also check the prototype chain. Cached additions must account for inherited
setters and read-only descriptors. A change to a watched method invalidates
its cached function even when the shape stays the same.

[Constructor analysis](../../src/hopc/coil/initializers.cjs) can combine
successive field additions to a fresh receiver into one allocation. It
follows simple helper calls while their results and effects can be proven.
The generated guards check the actual functions and the absence of
conflicting properties on both prototypes. If a guard fails, or a subclass
supplies a receiver, the original statements run in order. See the
[mutation tests](../../tests/hop-coil/constructor-prefix.js) for examples.

[Counted array loops](../../src/hopc/coil/runs.cjs) can read consecutive
items from checked dense storage and append them to a destination. Each
step checks for holes, verifies any inlined callback and allows a write
only as its final action. On a miss the original loop resumes at the
first uncommitted item. The [array tests](../../tests/hop-coil/array-runs.js)
cover getters, changing lengths, replacement methods and thrown callbacks.

The compiler can also group successive reads of ordinary fields using
[layout checks](../../src/hopc/coil/layouts.cjs). A guard must establish
the field positions and descriptor flags before the generated code can
use them. A combined string read and cursor update checks bounds and
method identity before it writes. The original expression handles a
changed prototype, getters and non-integer positions.

## Scriptc and js-compiled workloads

[The suite definitions](upstream/suites.json) pin the unmodified upstream
repositories. Run these commands after the compiler setup above.

```sh
bench/js/upstream/setup.sh
python3 bench/js/upstream/run.py all --jobs 4 --json out/check.json
python3 bench/js/upstream/run.py all --rounds 3 --jobs 4 --json out/launch.json
python3 bench/js/upstream/run.py all --warmup 3 --rounds 7 --timeout 600 --jobs 4 --json out/warm.json
```

The default JavaScript profile includes 56 Scriptc workloads and 21
js-compiled workloads. It excludes programs with explicit Node built-in
imports. The JSON report lists each exclusion and the relevant imports.
Programs can use the host for arguments, clocks and console output.
Use `--only 12-mandelbrot,22-array-sort` with `all` to select specific runs.

The driver runs the original TypeScript with Node as a reference, bundles
it with esbuild, and checks both Node on that bundle and the executable
built from it by `./hop-coil`. The default `--target esnext` retains modern
syntax such as object spread and optional chaining. Use `--target es2017`
to reproduce earlier runs with those features lowered by esbuild.
The JSON report records the target and each bundle's SHA-256 hash.
Launch mode also builds the original source
with the pinned Scriptc. The driver checks output bytes, exit status and
diagnostics. A mismatch or timeout fails the run. Compilation times are
separate. Timed launches rotate the order of the engines and run serially.

Warm mode compares Node and Coil on the same bundle with a shared trial
driver. Each process performs all warmups and samples in fresh lexical
scopes. The driver checks every iteration against the original output,
including warmups. Only the measured iterations count towards the median.
The 70 synchronous cases omit startup and asynchronous programs. Compare
the `node-warm` and `coil` fields for in-process timings.

Use `--warmup 5 --rounds 11 --batches 2` to start each engine twice
and reverse their order for the second pair. Every process runs five
warmups and eleven timed trials. The reported median includes all 22
timed trials. A failed batch invalidates the engine's whole score.
The report retains the trial times and records each process's elapsed
time, CPU time (including startup, compiler threads and warmups) and
initial one-minute system load average to help diagnose contention.

## ECMAScript checks

[The Test262 runner](../../tests/test262.py) fetches a pinned checkout and
uses that revision's metadata parser and harness files. It wraps each
script in the requested strict or sloppy mode and builds a separate native
image. Module tests use the upstream file as the entry point with the
harness in a separate script. Negative tests check the requested phase
and error type. The JSON report retains the upstream feature tags so
proposal tests can be distinguished from published ECMAScript features.
Use `--stress` to repeat the execution with a collection at every allocation.

The runner sets `SCHEME_JS_TEST262=1` to expose the test host. Its
`$262.createRealm()` creates separate globals and intrinsic objects on
the shared heap. The host also provides `global`, `evalScript` and
`detachArrayBuffer`. As with indirect eval and the Function constructor,
source text must be discoverable at build time. The test host is absent
in ordinary runs.

Some scripts deliberately leave a rejected Promise unobserved. The runner
sets `SCHEME_JS_UNHANDLED_REJECTIONS=warn` and records the warning count per
variant and execution. Synchronous throws and failed or missing asynchronous
completion signals still fail the test. Use `--rejections fatal` to test the
executable's default policy, which terminates on unhandled rejections.

```sh
python3 tests/test262.py --jobs 4 --stress --json out/test262.json
python3 tests/test262.py --jobs 4 --stress built-ins/Proxy built-ins/Reflect
python3 tests/test262.py --jobs 4 --stress language/expressions/typeof
python3 tests/test262.py --jobs 4 --stress language/module-code language/import language/expressions/dynamic-import
```

Unicode property tests compare the engine's character sets against
the Unicode 17 data in this Test262 checkout. ICU 79 uses Unicode 18,
which changes the results for some code points. To use the same data
as the tests with Homebrew's ICU 78 installed, run

```sh
ICU_PREFIX=/opt/homebrew/opt/icu4c@78 python3 tests/test262.py --jobs 4 --stress built-ins/RegExp
```

The build tracks changes to library prefixes and recompiles the host
when switching versions.

With no test paths the runner selects addition, multiplication and
TypedArray.prototype.at and .length. Other paths are relative to Test262's
`test/` directory. Results include per-variant failures and unsupported
cases. A failed link or an unsupported compiler expression cannot pass a
negative syntax test. Coverage of selected groups does not establish full
ECMAScript compliance.

## In-process benchmarks

```sh
bench/js/apps/run.py libraries      # all ten pinned npm packages
bench/js/apps/run.py orders         # one workload by name
bench/js/apps/run.py nbody          # numerical simulation
bench/js/apps/run.py all --rounds 2 # fresh processes in alternating order
```

Both engines take the same esbuild ES2017 bundle. The driver finishes all
compilations before timing. Each process prepares 256 inputs and prints
complete JSON results for comparison. Both engines warm up for three
batches, then measure five batches with `performance.now()`. Every audit
record must match byte for byte and every batch must agree on the result,
including warmups. The reported median includes the five measured samples
from each round. `--scale N` multiplies both engines' batch sizes by N.
Input preparation, startup and audit output are outside the timed loop.

| Program | Library | Work per operation | Operations per batch |
| --- | --- | --- | ---: |
| changes | diff 9.0.0 | Compare configuration files | 8,192 |
| decimal | big.js 7.0.1 | Apply a discount and tax | 32,768 |
| equal | fast-deep-equal 3.1.3 | Compare nested records | 131,072 |
| group | lodash-es 4.18.1 | Group 64 rows by region | 32,768 |
| markdown | marked 12.0.2 | Render release notes | 4,096 |
| orders | Zod 3.25.76 | Parse and validate orders | 8,192 |
| routes | path-to-regexp 6.3.0 | Match request paths | 131,072 |
| stable | fast-json-stable-stringify 2.1.0 | Serialize nested objects | 32,768 |
| versions | semver 7.6.3 | Check version ranges | 32,768 |
| yaml | js-yaml 4.1.1 | Load service configurations | 8,192 |

The orders workload parses JSON, validates nested addresses and line
items, checks defaults, transforms totals and collects issues. N-body
retains the upstream simulation and replaces the CLI launch with the
shared timing loop. A batch runs 4,000 simulations of 1,000 steps each.
The [numeric pass](../../src/hopc/coil/numeric.cjs) recognizes counted
loops over numeric records in Scheme. Guards check layouts, distinct
object identities and writable numeric data fields before entering
unboxed arithmetic. The original loop handles failed guards.

## Hopc's native Bigloo backend

[The direct comparison](BIGLOO.md) runs Hopc's standard native target
on the warmed JavaScript bundles and npm applications above. Use the
existing pinned checkouts and installed benchmark dependencies. These
commands do not build or run a Coil image.

```sh
# Once per fresh output directory, using the local Git checkout of Hop
bench/js/setup-bigloo.sh
python3 -B bench/js/bigloo.py all --json out/js/bigloo-stock.json
# Use the existing Hopc build with this project's frontend patches
python3 -B bench/js/bigloo.py all --hop out/js/hop --json out/js/bigloo-local.json
```

Use `--only n-body,13-nbody,nbody` to select the three distinct N-body
programs. The harness returns a nonzero exit code if any program fails
to build or validate. Timings are retained only for complete matches.
Each run has a fresh directory under `out/js/measurements` containing
the generated JS, native executables, build logs and raw program output.

## Historical Bigloo comparison

The remaining sections describe the separate `hop-fast` compiler and
`bench/js/run.py`. Their results measure the Bigloo backend. The
application driver above always builds with `hop-coil`.

```sh
tests/hop-fast.sh
bench/js/run.py --runs 3 squares forofarr forofarrlarge fib42 bitwise incop assiginc n-body qsort
bench/js/run.py --fast-only --runs 1 --arg 1
bench/js/run.py --runs 3
```

### Bigloo compiler

Hopc outputs typed Bigloo Scheme with Hop runtime macros. The compiler hook
reads the serialized forms from a pipe or a temporary AST file. It rewrites
matching definitions and sends the resulting Scheme to Bigloo. There is no
dispatch on file paths or benchmark names. Set `HOP_FAST_TRACE=1` to see
which transformations fired. Unmatched code follows the ordinary Hop path.

* The Acorn pass in `src/hopc/numeric.cjs` recognizes repeated calls to
  numeric loops over fixed-size arrays of objects. It generates arithmetic
  over a local array of doubles. The Scheme pass checks the call site,
  array shape, distinct object identities and writable numeric data
  descriptors. It copies results back after all iterations. On a failed
  guard the original loop runs. Aliases, strings and getters have tests.
* A pure recursive function with two decreasing unsigned arguments and a
  constant base case can use a bounded table of previously computed values.
* Dense numeric loops can compute products once. The runtime scales the sum
  by the repetition count only when the range of set bits proves every
  partial sum exact. Otherwise it repeats the original addition order.
* Integer array reductions guard the iterator descriptor, array density,
  element types and ranges. A loop that repeatedly assigns the result of
  the same pure reduction to a local can evaluate it once.
* A counted integer loop whose sole effect is an independent assignment
  can compute just the final iteration.
* Repeated increments and decrements can use one update when property
  cache hits establish the same writable data slot and the full range of
  intermediate integer results fits. A cache miss retains the original loop.

The patches in `src/hopc` address Hop's Darwin build, alignment of stack
pairs, repeated object coercions and BigInt arithmetic on non-GMP Bigloo.
Both Hop variants use these patches. The optimized build also disables
Bigloo's local-exit optimization because it changes results on this Mac.

### Measurement

The harness runs Node, Hopc `-Ox --safe`, and `hop-fast` on the same inputs.
Each CSV time is median wall seconds in fresh processes, including startup
and output. Compilation is excluded. For multiple trials the first run is
discarded and the launch order alternates. The harness compares nonempty
stdout split on whitespace, records failures and exits nonzero on any
failure. Logs, output and executables stay under `out/js/default` or
`out/js/scaled`. Use `--limit` to change the per-process timeout in seconds.
Use `--reuse-baseline` only when the Hop build and input are unchanged.

The suite includes the nine main workload groups defined in jsbench's
`BENCHMARKS.sh`, with duplicates removed, plus the local squares workload.
Select by group, stem or relative file name. The reduced run passes the
string `1` to each program. Several programs ignore or rescale this value.
Use the reduced run only for correctness checks.

### Limits

On this Mac the reduced suite exposed five cases that still need work.

| Workload | Observed result |
| --- | --- |
| `other/moment` | Bigloo aborts during compilation. Using `-O1` reaches a failed UTC assertion. |
| `proxy/crypto-proxy` | The benchmark throws during its decryption check. |
| `micro/arguments` | Hop stringifies a function as `[Function]`. Node prints the source. |
| `proxy/sieve-proxy` | Node prints a proxy wrapper around the array. Hop prints the array. |
| `class/go` | Neither engine prints a result, so the harness marks it unverified. |

Several successful benchmarks print only progress or a final value. The
separate regression tests check coercion counts, getters, custom iterators,
integer limits, BigInt operations and IEEE-754 rounding. The optimizer
targets specific shapes of generated Scheme and JavaScript.

### Default workload measurements

Apple M2 Max, three recorded trials after one warm-up per engine, December
2026. This selection includes the workloads targeted during development
and two broader checks. Other builds were running on the machine during
part of the measurement. Small differences should be treated as noise.

| Program | Node (s) | Hopc (s) | hop-fast (s) | Node time / hop-fast time |
| --- | ---: | ---: | ---: |
| `squares.js` | 0.109 | 0.167 | 0.056 | 1.96× |
| `shootout/n-body.js` | 0.097 | 0.397 | 0.092 | 1.05× |
| `bglstone/qsort.js` | 5.855 | 5.294 | 5.233 | 1.12× |
| `micro/incop.js` | 4.144 | 14.327 | 0.063 | 65.72× |
| `micro/forofarr.js` | 0.345 | 1.253 | 0.052 | 6.61× |
| `micro/forofarrlarge.js` | 0.816 | 2.074 | 0.059 | 13.83× |
| `micro/fib42.js` | 9.015 | 5.848 | 0.058 | 156.70× |
| `micro/assiginc.js` | 6.902 | 15.884 | 0.065 | 106.26× |
| `micro/bitwise.js` | 6.957 | 0.055 | 0.055 | 127.19× |

The N-body row was remeasured after adding packed loops with five recorded
trials. Its previous hop-fast time was 0.440 s. The fresh-process result
includes startup and has a smaller margin than the warmed result above.

A separate program printing one integer took 43.6 ms on Node, 55.5 ms on
Hopc and 55.8 ms on hop-fast over nine fresh launches after one warm-up.
Several optimized programs spend most of their time starting up.
The largest speedups come from eliminating redundant computation. They
do not measure the speed of a single recursive call or property write.

The reduced check matched Node stdout on 107 of 112 inputs, including
the local squares workload. The five exceptions are listed above.
