.PHONY: all aot test test-aot test-aot-compact
all: build/scheme aot
aot: build/scheme-asm build/scheme-runtime.a build/scheme-abi.h

sources := $(shell find src profile -type f) Coil.toml core/Coil.toml

build/scheme: src/main.coil $(sources)
	mkdir -p build
	coil build $< --release -O3 -o $@

build/scheme-asm: $(sources)
	mkdir -p build
	coil build src/aot.coil --release -O3 -o $@

build/scheme-runtime.a: $(sources)
	mkdir -p build
	coil build src/startup.coil --lib --release -O3 -o $@

# The compiler also changes for optimizations and diagnostics. Preserve
# the header timestamp when those edits leave the runtime ABI intact.
build/scheme-abi.h: build/scheme-asm
	@set -e; tmp="$@.$$$$"; \
	  $< --abi-header > "$$tmp"; \
	  if cmp -s "$$tmp" "$@"; then rm -f "$$tmp"; else mv -f "$$tmp" "$@"; fi

build/compact-calls-test: tests/compact-calls.coil $(sources)
	mkdir -p build
	coil build $< -O1 -o $@

test:
	tests/run.sh

test-aot: aot
	tests/aot.sh
	tests/aot-contexts.sh

test-aot-compact: aot build/compact-calls-test
	./build/compact-calls-test
	tests/aot.sh --compact
	tests/aot-compact.sh
