#!/bin/bash
# The r7rs-benchmarks suite (github.com/ecraven/r7rs-benchmarks) on this
# Scheme and on Chez Scheme. Each benchmark times itself (compile and
# startup are not counted) and prints `+!CSVLINE!+impl,name,seconds`.
#
#   bench/r7rs.sh [BENCHMARK…]      all of them by default
#   COIL_FLAGS=-O2 bench/r7rs.sh     options for this Scheme (its compiler's level)
#
# Results go to out/bench/results.csv, one line per run.
cd "$(dirname "$0")/.." || exit 1
SUITE=out/r7rs-benchmarks
LIMIT=${LIMIT:-120}
if [ ! -d "$SUITE" ]; then
  mkdir -p out && curl -sSL https://github.com/ecraven/r7rs-benchmarks/archive/refs/heads/master.tar.gz | tar xz -C out
  mv out/r7rs-benchmarks-master "$SUITE"
fi
ALL="browse deriv destruc diviter divrec puzzle triangl tak takl ntakl cpstak ctak
fib fibc fibfp sum sumfp fft mbrot mbrotZ nucleic pi pnpoly ray simplex
ack array1 string sum1 cat tail wc read1
compiler conform dynamic earley graphs lattice matrix maze mazefun nqueens paraffins parsing peval primes quicksort scheme slatex chudnovsky
nboyer sboyer gcbench mperm equal bv2string"
BENCHES=${*:-$ALL}
mkdir -p out/bench
RESULTS=out/bench/results.csv
: > "$RESULTS"
for b in $BENCHES; do
  for impl in coil chez; do
    file=out/bench/$b-$impl.scm
    # The benchmark's import first (a Chez program has one, at its start), then the name, then the rest.
    python3 - "$SUITE/src/$b.scm" "$SUITE/src/common.scm" "$SUITE/src/common-postlude.scm" "$impl" > "$file" <<'PY'
import sys
src = open(sys.argv[1]).read()
start = src.index("(import")
depth, i = 0, start
while True:
    c = src[i]
    if c == "(": depth += 1
    elif c == ")":
        depth -= 1
        if depth == 0: break
    i += 1
name = "coil-scheme" if sys.argv[4] == "coil" else "chez"
sys.stdout.write(src[:i + 1] + "\n(define (this-scheme-implementation-name) \"" + name + "\")\n" + src[i + 1:])
sys.stdout.write(open(sys.argv[2]).read() + open(sys.argv[3]).read())
PY
    # Benchmarks that read files expect to run in the suite's directory.
    (cd "$SUITE" && if [ $impl = coil ]; then
        timeout "$LIMIT" ../../build/scheme $COIL_FLAGS "../../$file" < "inputs/$b.input"
      else
        timeout "$LIMIT" chez --optimize-level 2 --libdirs ../../bench/chez-r7rs --program "../../$file" < "inputs/$b.input"
      fi) > "out/bench/$b-$impl.log" 2>&1
    status=$?
    line=$(grep -a '+!CSVLINE!+' "out/bench/$b-$impl.log" | tail -1 | sed 's/+!CSVLINE!+//')
    if [ -z "$line" ]; then
      if [ $status = 124 ]; then line="$impl,$b,TIMEOUT"; else line="$impl,$b,FAILED"; fi
    fi
    echo "$line" | tee -a "$RESULTS"
  done
done
