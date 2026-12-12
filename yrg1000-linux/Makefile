CC      ?= cc
CFLAGS  ?= -O2 -std=c11 -Wall -Wextra -Wpedantic
PREFIX  ?= /usr/local
DESTDIR ?=

all: build/yrg-inspect

build/yrg-inspect: src/yrg-inspect.c
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ $<

test: build/yrg-inspect
	@./tests/run.sh

clean:
	rm -rf build

install: build/yrg-inspect
	install -Dm755 build/yrg-inspect $(DESTDIR)$(PREFIX)/bin/yrg-inspect

.PHONY: all test clean install
