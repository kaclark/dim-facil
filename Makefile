WASM_CC ?= clang-15
CFLAGS ?= -O2 -g0 -Wall -Wextra
all: dim web/app.wasm web/report.wasm

BACKEND = src/library.c src/accounts.c src/matching.c src/watch.c src/encode.c
server.o: src/server.c src/library.h vendor/fio-stl.h
	$(CC) $(CFLAGS) -std=gnu11 -isystem vendor -c -o $@ $<

dim: server.o $(BACKEND) src/library.h
	$(CC) $(CFLAGS) -std=gnu11 -isystem vendor -o $@ server.o $(BACKEND) -lsqlite3 -lsodium -lcurl -pthread -lm

web/%.wasm: src/%.c
	$(WASM_CC) --target=wasm32 -Oz -Wall -Wextra -nostdlib -fno-builtin -Wl,--no-entry -Wl,--strip-all -Wl,--export-dynamic -o $@ $<

clean:
	rm -f server.o dim web/app.wasm web/report.wasm
.PHONY: all clean

.PHONY: report
report:
	typst compile web/report.typ web/report.pdf
	typst compile --features html web/report.typ web/report.html
