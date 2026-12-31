WASM_CC ?= clang-15
CFLAGS ?= -O2 -g0 -Wall -Wextra
all: dim web/app.wasm web/report.wasm

dim: src/server.c src/library.c src/library.h vendor/fio-stl.h
	$(CC) $(CFLAGS) -std=gnu11 -isystem vendor -o $@ src/server.c src/library.c -lsqlite3 -pthread -lm

web/%.wasm: src/%.c
	$(WASM_CC) --target=wasm32 -Oz -Wall -Wextra -nostdlib -fno-builtin -Wl,--no-entry -Wl,--strip-all -Wl,--export-dynamic -o $@ $<

clean:
	rm -f dim web/app.wasm web/report.wasm
.PHONY: all clean

.PHONY: report
report:
	typst compile web/report.typ web/report.pdf
	typst compile --features html web/report.typ web/report.html
