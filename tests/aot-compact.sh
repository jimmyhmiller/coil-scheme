#!/bin/sh
# Exercise the same large lexical environments that a compiler produces.
# Check both native writers and run each executable after removing its input.
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d "${TMPDIR:-/tmp}/test-compact.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT

python3 - "$tmp/large.scm" <<'PY'
from pathlib import Path
import sys

n = 4200
plain = ' '.join(f'(x{i} {i})' for i in range(n))
recursive = ' '.join(f'(x{i} {i})' for i in range(1, n))
effects = ' '.join(f'(x{i} (step {i}))' for i in range(n))
args = ' '.join(f'(step {i})' for i in range(1, n))
middle_args = ' '.join(str(i) for i in range(1, 130))
internal = '\n'.join(f'(define x{i} (+ x{i-1} 1))' for i in range(1, n))
middle = ' '.join(f'(x{i} (+ 1 {i}))' for i in range(1, 128))
Path(sys.argv[1]).write_text(r'''
(define (print x) (write x) (newline))
(%define-constant unit)
(%define-constant names #("one" "two"))
(%define-constant tag 'test)
(print (list (eq? unit (if #f #f)) (%vector-ref/u names 1)
             (let ((tag 'other)) tag) tag
             (eval '(vector-ref names 0) (interaction-environment))))
(print (and (equal? #u8"A\x0;λ𝄞\n\\\"" #u8(65 0 206 187 240 157 132 158 10 92 34))
            (equal? #u8x"00aFfF807e" #u8(0 175 255 128 126))
            (equal? #u8x"" #u8())))
(print (%source-map #("example.js" "outer")
         (%source-at #(0 11 9 1 2 3)
           (let ((x 51))
             (%source-map #("inner.js" "inner") (%source-at #(0 1 4 1 1 1) (- x 9)))))))
; A packed location may use the largest 20-bit coordinates or fall
; back to a vector. Nested maps change both dictionaries together.
(print (%source-map #("outer.js" "outer" "second") #(0 1 1 1 0 2 2 8)
        (%source-at 2199023255551
          (let ((v 23))
            (+ (%source-map #("inner.js" "inner") #(0 1 1 1)
                (%source-at 1048577 v))
               (%source-at #(0 2000000 10 1 1 1) v))))))
; Fragments expand at the reference site and can refer to earlier entries.
(print (%fragments #((+ x 1) (let ((x 5)) (%fragment 0)))
         (let ((x 9)) (list (%fragment 1) (%fragment 0)))))
(print (%fragments #((lambda () x) (lambda (v) (set! x (cons v x))))
         (let* ((x '(initial)) (get (%fragment 0)) (put! (%fragment 1)))
           (put! 'first)
           (let ((y (get))) (put! 'second) (list y (get) x)))))
(define (make y)
  (let ((x0 y))
    (let ((outer x0) ''' + plain + r''')
      (let ((get (lambda () (list outer x0 x4199)))
            (put (lambda (v) (set! x4199 v))))
        (set! x0 (+ 1 x0))
        (lambda (v) (put (cons v '())) (get))))))
(define a (make 7))
(define b (make 13))
(print (a 91))
(print (b 92))
(print (a 93))
(print (letrec ((read-tail (lambda () x4199)) ''' + recursive + r''')
         (set! x4199 (list 'changed x1))
         (read-tail)))
(define counter 0)
(define (step n) (set! counter (+ counter 1)) (+ n counter))
(print (let (''' + effects + r''')
         (let ((read (lambda () (list counter x0 x95 x96 x4199))))
           (set! x96 7)
           (read))))
(print (let ()
         (define (last) x4199)
         (define x0 1)
         ''' + internal + r'''
         (set! x4199 (+ (last) 2))
         (last)))
; Save two initializer continuations. Reenter the earlier one, then the
; original later one. Each closure must see only its own mutated frame.
(define k1 #f)
(define k2 #f)
(define results '())
(define (resume)
  (let ((x0 (call/cc (lambda (k) (set! k1 k) 10)))
        ''' + middle + r'''
        (end (call/cc (lambda (k) (unless k2 (set! k2 k)) 20))))
    (set! x0 (+ x0 1))
    (set! results (cons (lambda () (list x0 end)) results))
    (case (length results)
      ((1) (k1 30))
      ((2) (k2 40))
      (else (map (lambda (f) (f)) results)))))
(print (resume))
; Evaluate the operator before effectful operands even when lowering
; a large call to a packed vector. Local aliases must not intercept it.
(define (collect . xs) (list (length xs) (car xs) (list-ref xs 96) (list-ref xs 4199) counter))
(define callee collect)
(set! counter 0)
(print (let ((%apply-vector #f) (apply #f))
         (callee (begin (set! callee #f) (step 0)) ''' + args + r''')))
(print (list callee (%apply-vector list '#()) (%apply-vector list '#(a b c) 1)
             (%apply-vector (lambda () 4) '#(1) 1)))
(print (map (lambda (thunk) (guard (e (#t 'rejected)) (thunk)))
            (list (lambda () (%apply-vector #f '#()))
                  (lambda () (%apply-vector list 'bad))
                  (lambda () (%apply-vector list '#() -1))
                  (lambda () (%apply-vector list '#() 1))
                  (lambda () (%apply-vector list '#() 0.0)))))
; Re-enter an element initializer and verify the original result
; remains mutable and independent of the newly completed vector.
(define reenter #f)
(define saved #f)
(define (packed)
  (let ((v (%vector-values (call/cc (lambda (k) (set! reenter k) 8)) ''' + middle_args + r''')))
    (if saved (list (vector-ref saved 0) (vector-ref v 0) (vector-ref v 129))
        (begin (set! saved v) (vector-set! saved 0 77) (reenter 11)))))
(print (packed))
; Exercise checked native entries with arguments in registers and on
; the Scheme stack, including calls made through an unknown procedure.
(define (checked proc args)
  (guard (e (#t 'arity)) (apply proc args)))
(define (fixed a b c d e f) (list a f))
(define (rest a b . more) (list b more))
(define multi (case-lambda (() 'zero) ((x) x)))
(print (list (checked fixed '(1 2 3 4 5))
             (checked fixed '(1 2 3 4 5 6))
             (checked fixed '(1 2 3 4 5 6 7))
             (checked rest '(1))
             (checked rest '(1 2))
             (checked rest '(1 2 3 4 5))
             (checked multi '())
             (checked multi '(one))
             (checked multi '(one two))
             (checked (lambda () 'none) '(one))))
; All capture counts in the native argument registers, plus the first
; larger closure. Mutate the shared location after the closures escape.
(define (captures a b c d e f g)
  (letrec ((even (lambda (n) (if (= n 0) a (odd (- n 1)))))
           (odd (lambda (n) (if (= n 0) g (even (- n 1))))))
    (list (lambda (v) (set! a v))
          (lambda () (list a))
          (lambda () (list a b))
          (lambda () (list a b c))
          (lambda () (list a b c d))
          (lambda () (list a b c d e))
          (lambda () (list a b c d e f))
          (lambda () (list a b c d e f g))
          (lambda () (list (odd 20) (even 20))))))
(define captured (captures 1 (list 2) 3 (list 4) 5 (list 6) 7))
((car captured) 9)
(print (map (lambda (thunk) (thunk)) (cdr captured)))
; Allocating any one of these boxes can move the other arguments,
; including the rest list and the argument received on the stack.
(define (rotate a b c d e . rest)
  (lambda ()
    (let ((old a))
      (set! a b)
      (set! b c)
      (set! c d)
      (set! d e)
      (set! e (car rest))
      (set! rest (list old))
      (list a b c d e rest))))
(define rotate-once (rotate (list 1) (list 2) (list 3) (list 4) (list 5) (list 6)))
(print (rotate-once))
(print (rotate-once))
; Keep all four register arguments and both stack arguments intact
; across the shared dynamic dispatch, for ordinary and tail calls.
(define (dispatch f) (f 1 (list 2) 3 (list 4) 5 (list 6)))
(define (interpret f) (cons 'got (f 7 8 9 10 11 12)))
(print (dispatch list))
(print (interpret list))
(print (guard (e (#t (error-object-irritants e))) (dispatch 27)))
(define (call-unbound) (not-yet-defined 'arg))
(print (guard (e (#t (error-object-irritants e))) (call-unbound)))
(define not-yet-defined list)
(print (call-unbound))
''', encoding='utf8')
PY

cat >"$tmp/want" <<'OUT'
(#t "two" other test "one")
#t
42
46
(6 10)
((first initial) (second first initial) (second first initial))
(7 1 (91))
(13 1 (92))
(7 1 (93))
(changed 1)
(4200 1 191 7 8399)
4202
((11 40) (31 20) (11 20))
(4200 1 193 8399 4200)
(#f () (b c) 4)
(rejected rejected rejected rejected rejected)
(77 11 129)
(arity (1 6) arity arity (2 ()) (2 (3 4 5)) zero one arity arity)
((9) (9 (2)) (9 (2) 3) (9 (2) 3 (4)) (9 (2) 3 (4) 5) (9 (2) 3 (4) 5 (6)) (9 (2) 3 (4) 5 (6) 7) (7 9))
((2) (3) (4) (5) (6) ((1)))
((3) (4) (5) (6) (1) ((2)))
(1 (2) 3 (4) 5 (6))
(got 7 8 9 10 11 12)
(27)
(not-yet-defined)
(arg)
OUT
for writer in object assembly; do
  for mode in optimized compact; do
    flag=
    if [ "$mode" = compact ]; then flag=--compact; fi
    cp "$tmp/large.scm" "$tmp/program.scm"
    SCHEME_AOT_FORMAT=$writer ./scheme-aot $flag "$tmp/program.scm" -o "$tmp/program"
    rm "$tmp/program.scm"
    "$tmp/program" >"$tmp/out"
    diff -u "$tmp/want" "$tmp/out"
    SCHEME_GC_STRESS=1 "$tmp/program" >"$tmp/out"
    diff -u "$tmp/want" "$tmp/out"
    echo "ok $writer $mode"
  done
done

reject() {
  printf '%s\n' "$1" > "$tmp/invalid.scm"
  if ./scheme-aot --compact "$tmp/invalid.scm" -o "$tmp/bad" >"$tmp/log" 2>&1; then
    echo "unexpectedly accepted $1" >&2
    exit 1
  fi
  grep -F "$2" "$tmp/log"
}
reject '#u8"\xd800;"' 'invalid Unicode scalar'
reject '#u8x"f"' 'incomplete hexadecimal byte'
reject '#u8x"0h"' 'invalid hexadecimal byte'
reject '#u8x"31' 'unterminated hexadecimal bytevector'
reject '(let ((v #3=(17 . #3#))) v)' 'expected a list'
reject '(quote (. 1))' 'a dot with nothing before it'
reject '(list 1 . 2 3)' 'more than one datum after a dot'
reject '(list #2=(a b)) (list #2#)' '#n# refers to no label'
reject '(%source-at 1 8)' 'frame index out of range'
reject '(%source-map #("x") #(0 0 1) 1)' 'groups of four'
reject '(%source-map #("x") #(0 1 2 3) 1)' 'name index out of range'
reject '(%source-map #("x") #(0 0 1 "1") 1)' 'integer frame positions'
reject '(%source-map #("x") #(0 0 1 1) (%source-at -1 1))' 'frame index out of range'
reject '(%source-map #("x") #(0 0 1 1) (%source-at 1099511627776 1))' 'frame index out of range'
reject '(%source-map #("x") #(0 0 1 1) (%source-map #("y") (%source-at 1 1)))' 'frame index out of range'
reject '(%source-map #("one") (%source-at #(0 1 1 1 2 3) 3))' 'name index out of range'
reject '(%define-constant x 1) (set! x 2)' 'not a variable'
reject '(%define-constant x 1) (define x 2)' 'redefinition of a constant'
reject '(define (early) x) (%define-constant x 1)' 'constant name already bound'
reject '(%define-constant x (+ 1 2))' 'expects a literal'
reject '(lambda () (%define-constant x 1) x)' 'must appear at top level'
reject '(%fragment 0)' '%fragment index out of range'
reject '(%fragments #(1) (%fragment -1))' '%fragment index out of range'
reject '(%fragments #((%fragment 0)) (%fragment 0))' '%fragment index out of range'
reject '(%fragments #((%fragment 1) 2) (%fragment 0))' '%fragment index out of range'
reject '(%fragments #(1) (%fragment "0"))' '%fragment needs an integer index'

# Optional JS coverage exercises the shared host primitive entry points
# and literal/source tables with each of the two AArch64 writers.
if [ "${1-}" = --with-coil-js ]; then
  python3 - "$tmp/literals.js" "$tmp/pack.js" "$tmp/blocks.js" <<'PY'
import json
import sys
from pathlib import Path
prefix = 'abcλ中' * 400
literals = [json.dumps(prefix, ensure_ascii=False),
            json.dumps(prefix + '\n\0γ'),
            json.dumps(prefix + '🎵', ensure_ascii=False),
            json.dumps(prefix + '\ud800z\udc00')]
fields = ' '.join(f'#slot{i};' for i in range(4200))
Path(sys.argv[1]).write_text('''"use strict";
// Non-ASCII text before and inside a nested function tests byte offsets.
const before = "🎵", raw = ''' + literals[0] + ''';
function outer(π) {
  function inner(λ) { /* 🎵 */ return [π, λ, raw, ''' + ', '.join(literals[1:]) + ''']; }
  return inner;
}
class Fields { ''' + fields + '''
  set(value) { this.#slot4199 = value; return [this.#slot0, this.#slot4199]; }
}
const fn = outer(21);
console.log(JSON.stringify(fn(2)), JSON.stringify(new Fields().set(12)));
console.log(outer.toString(), fn.toString());
''', encoding='utf8')
rows = ','.join(f'[{i}, bump({i})]' for i in range(750))
constants = ','.join(f'[0x{i:06X}, 0b{i:b}, 0o{i:o}]' for i in range(750))
Path(sys.argv[2]).write_text('''
"use strict";
let count = 0;
function bump(i) { if (count !== i) throw Error("order"); return ++count; }
const all = [''' + rows + '''];
console.log(count, all.length, all[0][1], all[749][1]);
function table() { return [''' + constants + ''']; }
const a = table(), b = table();
a[18][0] = "changed";
console.log(a[18][0], b[18][0], b[749][1], b[256][2]);
console.log(0x1f_ffff_ffff_ffff, 0x20_0000_0000_0001, 0X0, Object.is(-0B0, -0));
''', encoding='utf8')
# Start the source table at zero with an unescaped long literal. Include
# spans in the first, interior and trailing blocks. Split a four-byte
# scalar between the first two, then read a literal across two more.
source = 'function start(){return 2}\r\nfunction whole(){/*'
source += 'x' * (65534-len(source.encode())) + '🎵*/\r\n'
source += 'function middle(){return "Λ"}\r\n'
source += 'const table = "' + ('abcdefghijλ' * 13200) + '";\r\n'
source += 'function end(){return table.slice(-24)}\r\n'
source += 'return [middle, end, table.length, table.slice(0, 35)]}\r\n'
source += 'const [mid, last, n, prefix] = whole();\r\n'
source += 'console.log(whole.toString(),start.toString(),mid.toString(),last.toString());\r\n'
source += 'console.log(mid(), last(), n, prefix);\r\n'
Path(sys.argv[3]).write_bytes(source.encode())
PY
  for input in tests/coil-js/grouped-chains.js "$tmp/literals.js" "$tmp/pack.js" "$tmp/blocks.js"; do
    node "$input" >"$tmp/js-want"
    for writer in object assembly; do
      modes=compact
      case "$input" in "$tmp/pack.js"|"$tmp/blocks.js") modes="compact optimized";; esac
      for mode in $modes; do
        flag=
        if [ "$mode" = compact ]; then flag=--compact; fi
        cp "$input" "$tmp/app.js"
        SCHEME_AOT_FORMAT=$writer ./coil-js $flag "$tmp/app.js" -o "$tmp/app"
        rm "$tmp/app.js"
        SCHEME_GC_STRESS=1 "$tmp/app" >"$tmp/actual"
        diff -u "$tmp/js-want" "$tmp/actual"
        echo "ok $writer $mode $(basename "$input")"
      done
    done
  done
fi
