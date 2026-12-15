#!/bin/sh
# Compare the statically linked executables with the same golden files as run.sh.
set -eu
cd "$(dirname "$0")/.."
mode=
case "$*" in
  '') ;;
  --compact) mode=--compact ;;
  *) echo 'usage: tests/aot.sh [--compact]' >&2; exit 2 ;;
esac
compile_program() {
  ./scheme-aot $mode "$@"
}
tmp=$(mktemp -d "${TMPDIR:-/tmp}/test-aot.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
for source in tests/scheme/*.scm; do
  compile_program "$source" -o "$tmp/program"
  "$tmp/program" >"$tmp/out" 2>&1
  diff -u "${source%.scm}.out" "$tmp/out"
  case "$source" in
    */gc-small.scm|*/control-small.scm|*/first.scm|*/let-test.scm|*/regressions.scm)
      SCHEME_GC_STRESS=1 "$tmp/program" >"$tmp/out" 2>&1
      diff -u "${source%.scm}.out" "$tmp/out" ;;
  esac
  echo "ok $source"
done
compile_program tests/r7rs/r7rs-tests.scm -o "$tmp/program"
"$tmp/program" >"$tmp/out" 2>&1
grep -F 'FAIL: (string->number "#x4000000000000001/3e1")' "$tmp/out"
test "$(tail -1 "$tmp/out")" = '1239 passed, 1 failed'
echo 'ok R7RS (known disagreement)'

# A direct primitive call needs no wrapper. Reads from a definition, a
# higher-order call or a macro expansion must see the same procedure.
cat >"$tmp/values.scm" <<'SCM'
(define-syntax first (syntax-rules () ((first) car)))
(define get (first))
(define (pick f v) (f v))
(define (choose v) (if v get cdr))
(write (eq? get car)) (newline)
(write (pick (choose #t) '(17 23))) (newline)
(write (apply (choose #f) '((17 23)))) (newline)
(write (map (lambda (f) (f '(1 . 2))) (list (first) cdr))) (newline)
(write (let ((car cdr)) (car '(a . b)))) (newline)
SCM
compile_program "$tmp/values.scm" -o "$tmp/program"
SCHEME_GC_STRESS=1 "$tmp/program" >"$tmp/out" 2>&1
printf '%s\n' '#t' 17 '(23)' '(1 2)' b | diff -u - "$tmp/out"
echo 'ok first-class primitive references'

# Follow private prelude bindings through syntax templates and all
# generated record names, even when reached only by another macro.
cat >"$tmp/derived.scm" <<'SCM'
(define-record-type point (point-at n) point? (n point-n move!))
(define p (make-parameter 5))
(define-syntax defer
  (syntax-rules () ((_ e) (delay (guard (x ((point? x) (point-n x))) e)))))
(define q (defer (let ((pt (point-at (p)))) (move! pt (+ 3 (point-n pt))) (raise pt))))
(let ((a (parameterize ((p 11)) (force q)))) (write (list a (force q) (p)))) (newline)
SCM
compile_program "$tmp/derived.scm" -o "$tmp/program"
SCHEME_GC_STRESS=1 "$tmp/program" >"$tmp/out" 2>&1
printf '%s\n' '(14 14 5)' | diff -u - "$tmp/out"
echo 'ok closed prelude record and syntax dependencies'

# Use the raw display primitive so no current port, handler or other
# prelude procedure can accidentally root a missing dependency.
cat >"$tmp/base-edges.scm" <<'SCM'
(define-syntax pair-up
  (syntax-rules () ((_ x) (let-values (((a b) (values x 2))) (+ a b)))))
(define-values (a b) (values 10 20))
(define-record-type point (make-pt n) point? (n point-n))
(%display (point-n (make-pt (pair-up (+ a b)))))
(%display `#(x ,@'(1 2) y))
(%display (apply string-append '("a" "b")))
SCM
compile_program "$tmp/base-edges.scm" -o "$tmp/program"
SCHEME_GC_STRESS=1 "$tmp/program" >"$tmp/out"
printf '%s' '32#(x 1 2 y)ab' | diff -u - "$tmp/out"
cat >"$tmp/control-edges.scm" <<'SCM'
(define-syntax leave
  (syntax-rules () ((_ x) (call/cc (lambda (k)
    (dynamic-wind (lambda () (%display 1)) (lambda () (k x)) (lambda () (%display 2))))))))
(%display (leave 4))
SCM
compile_program "$tmp/control-edges.scm" -o "$tmp/program"
SCHEME_GC_STRESS=1 "$tmp/program" >"$tmp/out"
printf '%s' 124 | diff -u - "$tmp/out"
echo '(car 4)' >"$tmp/uncaught.scm"
compile_program "$tmp/uncaught.scm" -o "$tmp/program"
status=0
"$tmp/program" >"$tmp/out" 2>&1 || status=$?
test "$status" = 70
printf '%s
' 'Error: car: not a pair 4' | diff -u - "$tmp/out"
echo 'ok expansion roots, nonlocal exit and default exception handler'

# Compile in one directory and run without the source or include file.
cat >"$tmp/helper.scm" <<'SCM'
(define-syntax twice (syntax-rules () ((_ x) (+ x x))))
(define (answer x) (twice x))
SCM
cat >"$tmp/input.scm" <<'SCM'
(include "helper.scm")
(display (cadr (command-line))) (newline)
(write (eval '(twice (answer 10)) (interaction-environment))) (newline)
(write (eq? 'hello (string->symbol "hello"))) (newline)
(write (answer 1)) (newline)
(define (answer x) (- x))
(write (answer 1)) (newline)
SCM
compile_program "$tmp/input.scm" -o "$tmp/program"
rm "$tmp/input.scm" "$tmp/helper.scm"
"$tmp/program" --runtime >"$tmp/out"
printf '%s\n' --runtime 40 '#t' 2 -1 | diff -u - "$tmp/out"
echo 'ok source independence, arguments, eval and redefinition'

cat >"$tmp/library.scm" <<'SCM'
(import (scheme base) (scheme write) (scheme process-context) (scheme eval) (scheme read))
(define-library (sample arithmetic)
  (export add1)
  (import (scheme base))
  (begin (define (add1 a) (+ a 1))))
(write (eq? (read) 'λ)) (newline)
(write (eval '(add1 41) (environment '(sample arithmetic)))) (newline)
(write #u8(0 255 128 50)) (newline)
(write 9223372036854775808) (newline)
(exit 17)
SCM
compile_program "$tmp/library.scm" -o "$tmp/program"
status=0
echo λ | "$tmp/program" >"$tmp/out" || status=$?
test "$status" = 17
printf '%s\n' '#t' 42 '#u8(0 255 128 50)' 9223372036854775808 | diff -u - "$tmp/out"
echo 'ok stdin, library environment, literals and process status'

echo '(define)' >"$tmp/broken.scm"
if compile_program "$tmp/broken.scm" -o "$tmp/broken" >"$tmp/log" 2>&1; then
  echo 'invalid program compiled successfully' >&2
  exit 1
fi
grep -q 'define needs a name' "$tmp/log"
test ! -e "$tmp/broken"
echo 'ok syntax error at build time'

for invalid in '(%prim)' '(%prim 1)' '(%prim missing)' '(%prim %record-new)' \
               '(%prim %host 4)' '(%prim %host 4 0 0 0 0 0 0 0)'; do
  printf '%s\n' "$invalid" >"$tmp/broken.scm"
  if compile_program "$tmp/broken.scm" -o "$tmp/broken" >"$tmp/log" 2>&1; then
    echo "accepted invalid primitive call $invalid" >&2
    exit 1
  fi
  grep -Eq '%prim (needs|has)' "$tmp/log"
  test ! -e "$tmp/broken"
done
echo 'ok checked primitive layout before lowering'

# This template expands to 100 arguments. No input list or syntax
# template has 96 elements. Liveness must follow the expanded call.
cat >"$tmp/wide-call.scm" <<'SCM'
(define-syntax wide
  (syntax-rules ()
    ((wide f x ...)
      (f x ... x ... x ... x ... x ... x ... x ... x ... x ... x ...))))
(define (count . args) (length args))
(define (go) (wide count 1 2 3 4 5 6 7 8 9 10))
(write (go)) (newline)
SCM
compile_program "$tmp/wide-call.scm" -o "$tmp/program"
SCHEME_GC_STRESS=1 "$tmp/program" >"$tmp/out"
printf '%s\n' 100 | diff -u - "$tmp/out"
echo 'ok macro-generated wide application'

# A boxed select must not collect with an unrooted first operand.
# The CLI inputs keep the preceding arithmetic live until the selection.
cat >"$tmp/extrema.scm" <<'SCM'
(define x (inexact (string->number (cadr (command-line)))))
(define y (inexact (string->number (caddr (command-line)))))
(write (abs x)) (newline)
(write (* (/ 4294967296.0 y) (%js-fmax/u 2147483647.0 +inf.0))) (newline)
(write (- (/ 1.0 y) (%js-fmin/u 9007199254740991.0 1.0))) (newline)
SCM
compile_program "$tmp/extrema.scm" -o "$tmp/program"
"$tmp/program" -0.0 2e300 >"$tmp/out"
printf '%s\n' '0.0' '+inf.0' '-1.0' | diff -u - "$tmp/out"
SCHEME_GC_STRESS=1 "$tmp/program" -0.0 2e300 >"$tmp/out"
printf '%s\n' '0.0' '+inf.0' '-1.0' | diff -u - "$tmp/out"
echo 'ok live operands across floating-point selections'

cat >"$tmp/cycles.scm" <<'SCM'
(import (scheme base) (scheme write) (scheme load) (scheme process-context))
(define (f x) (+ x x))
(load (cadr (command-line)))
(write (f 9)) (newline)
(define once '#1=(ok . #1#))
(write (eq? once (cdr once))) (newline)
(define ring #1=#(#1#))
(write (eq? ring (vector-ref ring 0))) (newline)
SCM
compile_program "$tmp/cycles.scm" -o "$tmp/program"
echo '(define (f x) (* x x))' >"$tmp/runtime.scm"
"$tmp/program" "$tmp/runtime.scm" >"$tmp/out"
printf '%s\n' 81 '#t' '#t' | diff -u - "$tmp/out"
echo 'ok runtime load and cyclic literals'
