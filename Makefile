.PHONY: aot
aot: build/scheme-asm build/scheme-runtime.a build/scheme-abi.h

sources := $(shell find src -type f ! -path 'src/hopc/*' ! -path 'src/js/*') Coil.toml

build/compact-calls-test: tests/compact-calls.coil $(sources)
	mkdir -p build
	coil build $< -O1 -o $@

.PHONY: test-aot-compact
test-aot-compact: build/compact-calls-test coil-js
	./build/compact-calls-test
	tests/aot-compact.sh --with-coil-js

frontend := out/js/coil-frontend/hl/.ready
$(frontend): src/js/prepare.sh src/js/hl-current.patch
	src/js/prepare.sh

js_sources := $(frontend) $(wildcard src/js/*.coil src/js/*.syntax src/js/*.jsops) src/js/Coil.toml src/hopc/coil/ops.def src/hopc/coil/standalone.host src/hopc/coil/native.methods

build/coil-js: $(js_sources) src/rt/escape.coil
	mkdir -p build
	cd src/js && coil build main.coil --release -O3 -o ../../$@

.PHONY: coil-js
coil-js: build/coil-js aot build/js-runtime.a build/js-scheme-runtime.a

# Only the JavaScript image includes the translator used by eval and
# the string constructors. Scheme-only binaries stay independent of hl.
build/js-scheme-runtime.a: $(js_sources) $(sources)
	mkdir -p build
	cd src/js && coil build embedded.coil --lib --release -O3 -o ../../$@

build/scheme-asm: $(sources)
	mkdir -p build
	coil build src/aot.coil --release -O3 -o $@

build/scheme-runtime.a: $(sources)
	mkdir -p build
	coil build src/startup.coil --lib --release -O3 -o $@

build/hop-optimize: src/hopc/optimize.scm
	mkdir -p build
	cp $< build/hop-optimize.scm
	bigloo -O3 build/hop-optimize.scm -o $@

build/read-hop: src/hopc/coil/read-hop.scm
	mkdir -p build
	cp $< build/read-hop.scm
	bigloo -O3 build/read-hop.scm -o $@

# The compiler also changes for optimizations and diagnostics. Preserve
# the header timestamp when those edits leave the runtime ABI intact.
build/scheme-abi.h: build/scheme-asm
	@set -e; tmp="$@.$$$$"; \
	  $< --abi-header > "$$tmp"; \
	  if cmp -s "$$tmp" "$@"; then rm -f "$$tmp"; else mv -f "$$tmp" "$@"; fi

PCRE2_PREFIX ?= /opt/homebrew/opt/pcre2
ADA_PREFIX ?= /opt/homebrew/opt/ada-url
ICU_PREFIX ?= /opt/homebrew/opt/icu4c
jsdir := src/hopc/coil
jsobjects := $(patsubst $(jsdir)/%.cc,build/js-%.o,$(wildcard $(jsdir)/*.cc $(jsdir)/temporal/*.cc))
jsflags := -MMD -MP -std=c++20 -Wall -Wextra -O3 -mcpu=native -ffp-contract=off \
           -Ibuild -I$(PCRE2_PREFIX)/include -I$(ADA_PREFIX)/include
-include $(jsobjects:.o=.d)
# Header dependencies alone cannot see a change of include path. ICU in
# particular gives symbols versioned names, so keep the compiler and paths
# that produced the runtime alongside its objects.
.PHONY: js-config-force
build/js-config build/js-icu-config: js-config-force
	@mkdir -p build
	@set -e; tmp="$@.$$$$"; \
	  printf '%s\n' "$(CXX)" "$(jsflags)" "$(icu_config)" > "$$tmp"; \
	  if cmp -s "$$tmp" "$@"; then rm -f "$$tmp"; else mv -f "$$tmp" "$@"; fi

build/js-icu-config: icu_config = $(ICU_PREFIX) $(realpath $(ICU_PREFIX))
icu_objects := build/js-case.o build/js-regexp.o build/js-temporal/zones.o
$(icu_objects): build/js-icu-config
$(icu_objects): icu_flags = -I$(ICU_PREFIX)/include
$(filter build/js-temporal/%,$(jsobjects)): | build/js-temporal
build/js-temporal:
	mkdir -p $@
build/js-%.o: $(jsdir)/%.cc build/scheme-abi.h build/js-config
	$(CXX) $(jsflags) $(icu_flags) -c $< -o $@

build/js-runtime.a: $(jsobjects)
	ar rcs $@ $^

.PHONY: js-aot
js-aot: aot build/read-hop build/js-runtime.a
