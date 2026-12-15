#!/bin/bash
# Multiple OS threads enter the same AOT image. Each barrier occurs after
# global writes and before reads, so shared mutable cells would lose data.
set -euo pipefail
cd "$(dirname "$0")/.."
build=${SCHEME_AOT_BUILD:-build}
if [ -z "${SCHEME_AOT_BUILD:-}" ]; then make -s aot build/scheme-abi.h; fi
asm=$build/scheme-asm
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT

for unit in base part; do
  cat >"$d/$unit.scm" <<'SCM'
(define id (%host 1 0 0 0 0 0 0))
(define total 0)
; Both component-local code and data carry tagged references to this literal.
(%host 8 "A\x0;🚀" #("A\x0;🚀") "A_0_🚀" "A\x0;🌏" 0 0)
(define history '())
(define (remember x)
  (set! total (+ total x))
  (set! history (cons x history)))
(let loop ((n 0))
  (if (< n 100)
      (begin (remember (+ n id)) (loop (+ n 1)))))
(%host 2 0 0 0 0 0 0)
(%host 3 id total (car history) (length history) 0 0)
SCM
  if [ "$unit" = part ]; then
    cat >>"$d/$unit.scm" <<'SCM'
(define first car)
(define data (delay (map first '((17 18) (21 22)))))
(%host 4 (car (force data)) (cadr (force data)) (eq? first car) 0 0 0)
(%define-constant missing)
(%host 5 id missing #t #f missing #t)
(%host 5 id missing #f #t missing #f)
(%host 6 #t #f missing)
(%host 7 missing #f #t #t #f missing)
SCM
  fi
  args=(--bundle-part "$unit")
  if [ "$unit" = base ]; then args=(--bundle-base); fi
  "$asm" "$d/$unit.scm" "${args[@]}" >"$d/$unit.s"
  clang -c "$d/$unit.s" -o "$d/$unit.o"
done

cat >"$d/table.s" <<'DATA'
.data
.p2align 3
.private_extern _scheme_components
_scheme_components:
.quad _scheme_component_part, 0
DATA
cat >"$d/run.cc" <<'CC'
#include "scheme.hh"
#include <barrier>
#include <cassert>
#include <pthread.h>

using namespace sc;
constexpr unsigned count = 4;
std::barrier checkpoint(count);
thread_local int64_t id;
thread_local int checked;
thread_local V literal;

V dispatch(Context *ctx, int64_t op, V a, V b, V c, V d, V e, V f) {
    switch (op) {
    case 1: return fix(id);
    case 2:
        checkpoint.arrive_and_wait();
        scheme_collect(ctx);
        checkpoint.arrive_and_wait();
        return undef;
    case 3:
        assert(a == fix(id) && b == fix(id * 100 + 4950));
        assert(c == fix(id + 99) && d == fix(100));
        ++checked;
        return undef;
    case 4:
        assert(a == fix(17) && b == fix(21) && c == yes);
        assert(checked == 2);
        ++checked;
        return undef;
    case 5:
        assert(a == fix(id) && b == undef && e == undef);
        assert(c == f && c == boolean(checked == 3) && d == boolean(checked == 4));
        ++checked;
        return undef;
    case 6:
        assert(a == yes && b == no && c == undef && !d && !e && !f);
        ++checked;
        return undef;
    case 7:
        assert(a == undef && b == no && c == yes && d == yes && e == no && f == undef);
        ++checked;
        return undef;
    case 8: {
        assert(size(a)==3 && data(b)[0]==a && c!=a && d!=a);
        auto units=reinterpret_cast<const char32_t*>(data(a));
        assert(units[0]=='A' && units[1]==0 && units[2]==0x1f680);
        if (checked==0) literal=a;
        else assert(checked==1 && literal==a);
        return undef;
    }
    case 9:
        assert(a == fix(id + 7) && b == fix(701) && c == fix(1359));
        assert(d == fix(id + 1399) && e == fix(1400) && f == fix(id + 1401));
        return undef;
    default: abort();
    }
}
void *run(void *data) {
    id = reinterpret_cast<intptr_t>(data);
    auto *ctx = scheme_context_new();
    scheme_run_context(ctx, scheme_image);
    assert(checked == 7);
    scheme_context_free(ctx);
    return nullptr;
}
int main() {
    scheme_install_host(dispatch);
    pthread_attr_t attr;
    assert(!pthread_attr_init(&attr));
    assert(!pthread_attr_setstacksize(&attr, 16 << 20));
    for (int round = 0; round < 3; ++round) {
        pthread_t threads[count];
        for (intptr_t i = 0; i < count; ++i)
            assert(!pthread_create(&threads[i], &attr, run, reinterpret_cast<void *>(i + 1)));
        for (auto thread : threads) assert(!pthread_join(thread, nullptr));
    }
    assert(!pthread_attr_destroy(&attr));
}
CC
c++ -std=c++20 -Isrc/hopc/coil -I"$build" -c "$d/run.cc" -o "$d/run.o"
link_parts() {
  c++ "$d/run.o" "$d"/{base,part}.o "$d"/table.s "$build/scheme-runtime.a" -Wl,-dead_strip -o "$d/run"
}
link_parts
"$d/run"
SCHEME_GC_STRESS=1 "$d/run"

echo 'ok open bundle on independent threads'

# Cross the ARM64 scaled load range with mutable globals. Read values
# from both groups in one function after an intervening call and GC.
python3 - >>"$d/part.scm" <<'CELLS'
for i in range(1402):
    print(f"(define slot-{i} {i})")
print("""
(define (check-slots)
  (%host 9 slot-7 slot-701 slot-1359 slot-1399 slot-1400 slot-1401))
(set! slot-7 (+ slot-7 id))
(set! slot-1399 (+ slot-1399 id))
(set! slot-1401 (+ slot-1401 id))
(%host 2 0 0 0 0 0 0)
(check-slots)
""")
CELLS

# Each part reports its own dependencies, including macro expansions
# and first-class primitive values. Take the union in source order.
base=$("$asm" "$d/base.scm" --prelude-uses)
part=$("$asm" "$d/part.scm" --prelude-uses)
plan=$(python3 - "$base" "$part" <<'MASK'
import sys
base, part = sys.argv[1:]
assert len(base) == len(part) and set(base+part) == set("01")
assert base != part
print(''.join(map(max, zip(base, part))))
MASK
)
echo '(eval (quote name) (interaction-environment))' >"$d/eval.scm"
test "$("$asm" "$d/eval.scm" --prelude-uses)" = open
if "$asm" "$d/part.scm" --bundle-part part --prelude-set "$base" >"$d/log" 2>&1; then
  echo 'compiled a component with missing prelude dependencies' >&2
  exit 1
fi
grep -q 'missing a dependency' "$d/log"
# The primitive was called directly in the original source. Only a
# first-class read of the same primitive requires a procedure wrapper.
printf '%s\n' '(car (cons 1 2))' >"$d/direct.scm"
printf '%s\n' '(define first car)' >"$d/procedure.scm"
direct=$("$asm" "$d/direct.scm" --prelude-uses)
if "$asm" "$d/procedure.scm" --bundle-part part --prelude-set "$direct" >"$d/log" 2>&1; then
  echo 'missing primitive procedure accepted' >&2
  exit 1
fi
grep -q 'missing a dependency on a primitive procedure' "$d/log"
for format in object assembly; do
  for unit in base part; do
    args=(--bundle-part part --compact)
    if [ "$unit" = base ]; then args=(--bundle-static-base); fi
    if [ "$format" = assembly ]; then
      "$asm" "$d/$unit.scm" "${args[@]}" --prelude-set "$plan" >"$d/$unit.s"
      clang -c "$d/$unit.s" -o "$d/$unit.o"
    else
      "$asm" "$d/$unit.scm" "${args[@]}" --prelude-set "$plan" --object "$d/$unit.o"
    fi
  done
  link_parts
  "$d/run"
  SCHEME_GC_STRESS=1 "$d/run"
  echo "ok selected $format prelude, compact component, default base and independent threads"
done
# Mixing two separately valid layouts is a link error.
"$asm" "$d/base.scm" --bundle-static-base --prelude-set "$base" --object "$d/base.o"
if link_parts >"$d/log" 2>&1; then
  echo 'linked incompatible bundle layouts' >&2
  exit 1
fi
grep -q '_scheme_shared_' "$d/log"
echo 'ok rejected incompatible prelude layouts'

# A change in another consumer's operations leaves this part reusable.
# The owner can accept several profiles. A missing one must fail to link
# even if the shared Scheme binding positions are otherwise identical.
for unit in base part; do
  { echo '(%bundle-dispatch ctx_ops 2 #(collect context_new context_free missing_ctx_op))'
    cat "$d/$unit.scm"
  } >"$d/host-$unit.scm"
done
base_ops=$("$asm" "$d/host-base.scm" --prelude-uses)
part_ops=$("$asm" "$d/host-part.scm" --prelude-uses)
test "${base_ops#*.}" = 1010
test "${part_ops#*.}" = 1110
emit_host() {
  local unit=$1 profile=$2
  local args=(--bundle-part part --compact)
  if [ "$unit" = base ]; then args=(--bundle-static-base); fi
  args+=(--prelude-set "$plan.$profile")
  if [ "$format" = assembly ]; then
    "$asm" "$d/host-$unit.scm" "${args[@]}" >"$d/$unit.s"
    clang -c "$d/$unit.s" -o "$d/$unit.o"
  else
    "$asm" "$d/host-$unit.scm" "${args[@]}" --object "$d/$unit.o"
  fi
}
for format in object assembly; do
  emit_host part 1110
  emit_host base 1010.1110
  link_parts
  SCHEME_GC_STRESS=1 "$d/run"
  emit_host base 1010
  if link_parts >"$d/log" 2>&1; then
    echo 'linked a consumer with missing host operations' >&2
    exit 1
  fi
  grep -q '_ops_1110' "$d/log"
  echo "ok $format host operation contract and stale object rejection"
done
