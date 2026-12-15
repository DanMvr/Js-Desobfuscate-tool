CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -O2
LDFLAGS ?= -lm

SRCS := src/buf.c src/codec.c src/scan.c src/passes.c src/deob.c src/selftest.c src/main.c

.PHONY: all test clean

all: jsdeob

jsdeob: $(SRCS) src/internal.h
	$(CC) $(CFLAGS) -o jsdeob $(SRCS) $(LDFLAGS)

test: jsdeob
	./jsdeob --selftest

clean:
	rm -f jsdeob
