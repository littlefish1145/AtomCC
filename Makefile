CC ?= cc
TCC ?= tcc
XZ ?= xz
CFLAGS ?= -Oz -flto -flto-partition=one -Wall -Wextra -Wpedantic
SIZEFLAGS = -fno-unwind-tables -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections
HEADERS = src/unicode_data.h src/atom.h src/decimal_helpers.h src/decimal_runtime_text.h src/builtin_header_packed.h src/frontend_diagnostics.h
SOURCES = src/core.c src/decimal_engine.c src/decimal_helpers.c src/lex.c src/pp.c src/x64.c src/parse.c src/abi.c src/ir.c src/opt.c src/dynamic.c src/elf.c src/object.c src/atomic_runtime.c src/memory.c src/runtime.c src/main.c

.PHONY: all test sanitize bootstrap size dist clean conformance conformance-strict test-headers
all: build/atomcc

build:
	mkdir -p $@

build/seed.c: $(SOURCES) | build
	cat $(SOURCES) > $@

build/atomcc: build/seed.c $(HEADERS)
	$(CC) -std=c2x -D_DEFAULT_SOURCE -include unistd.h -Isrc $(CPPFLAGS) $(CFLAGS) $(SIZEFLAGS) $< $(LDFLAGS) -Wl,--gc-sections,--build-id=none,-z,noseparate-code -s -o $@

build/stage2: build/atomcc build/seed.c $(HEADERS)
	build/atomcc -Isrc -Oz build/seed.c -o $@

build/stage3: build/stage2 build/seed.c $(HEADERS)
	build/stage2 -Isrc -Oz build/seed.c -o $@

bootstrap: build/stage3
	cmp build/stage2 build/stage3

test: bootstrap
	sh tests/check.sh build/atomcc
	sh tests/check.sh build/stage3

build/atomcc-sanitize: build/seed.c $(HEADERS)
	$(CC) -std=c2x -D_DEFAULT_SOURCE -include unistd.h -Isrc $(CPPFLAGS) -O1 -g -Wall -Wextra -Wpedantic -Wshadow -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie $< $(LDFLAGS) -o $@

sanitize: build/atomcc-sanitize build/stage2
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 sh tests/check.sh build/atomcc-sanitize
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 build/atomcc-sanitize -Isrc -Oz build/seed.c -o build/sanitized-stage2
	cmp build/stage2 build/sanitized-stage2

build/stage2-O0: build/atomcc build/seed.c $(HEADERS)
	build/atomcc -Isrc -O0 build/seed.c -o $@

size: bootstrap build/stage2-O0
	wc -c build/atomcc build/stage2 build/stage3 build/stage2-O0
	@if command -v "$(TCC)" >/dev/null; then wc -c "$$(command -v "$(TCC)")"; fi

build/atomcc-linux-x86_64.tar.xz: build/stage3 Makefile
	set -eu; trap 'rm -f "$@.tar.tmp" "$@.tmp"' EXIT; \
	tar --mtime=@0 --owner=0 --group=0 --numeric-owner --transform='s/^stage3$$/atomcc/' -C build -cf "$@.tar.tmp" stage3; \
	$(XZ) --threads=1 --x86 --lzma2=preset=9e,dict=512KiB,lc=4,lp=0,pb=1,nice=96 -c "$@.tar.tmp" >"$@.tmp"; \
	mv "$@.tmp" "$@"

dist: bootstrap build/atomcc-linux-x86_64.tar.xz
	wc -c build/stage3 build/atomcc-linux-x86_64.tar.xz

clean:
	rm -rf build

# Development checks only. The compiler and bootstrap do not require Python.
conformance: bootstrap
	python3 tests/c23/run.py build/atomcc --report build/c23-seed.json
	python3 tests/c23/run.py build/stage3 --report build/c23-stage3.json

conformance-strict: bootstrap
	python3 tests/c23/run.py build/stage3 --strict --report build/c23-strict.json

# Set RESOURCE_DIR to test an explicit Clang resource installation.
test-headers: bootstrap
	python3 tests/headers.py build/atomcc $(if $(RESOURCE_DIR),--resource-dir "$(RESOURCE_DIR)")
	python3 tests/headers.py build/stage3 $(if $(RESOURCE_DIR),--resource-dir "$(RESOURCE_DIR)")
