# Makefile for tidecount.  Targets: build (default), test, windows, clean.

CC      = gcc
CFLAGS  = -std=c11 -O2 -Wall -Wextra -Wpedantic
MINGW   = x86_64-w64-mingw32-gcc
PREFIX  = $(HOME)/.local

build: tidecount

tidecount: tidecount.c
	$(CC) $(CFLAGS) tidecount.c -lm -o tidecount

test: tidecount
	./test_tidecount.sh ./tidecount

windows: tidecount.exe

tidecount.exe: tidecount.c
	$(MINGW) -std=c11 -O2 -Wall -Wextra tidecount.c -o tidecount.exe

install: tidecount
	install -D -m 755 tidecount $(PREFIX)/bin/tidecount

clean:
	rm -f tidecount tidecount.exe

.PHONY: build test windows install clean
