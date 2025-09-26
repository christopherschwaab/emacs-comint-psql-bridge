all:
	x86_64-w64-mingw32-gcc -O2 -municode -o emacs-comint-psql-pty-bridge.exe main.c -luser32 -lkernel32 -mconsole

PHONY: all
