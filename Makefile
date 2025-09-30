IMPL_SRCS = ansi_escape_evaluator.c parser.c log.c
IMPL_OBJS = $(IMPL_SRCS:.c=.o)
CFLAGS = -O2 -municode -mconsole -D_WIN32_WINNT=0x0A00
LDFLAGS = -luser32 -lkernel32
CC = x86_64-w64-mingw32-gcc

all: emacs-comint-psql-pty-bridge.exe

%.o: %.c
	$(CC) -c -o $@ $< $(CFLAGS)

emacs-comint-psql-pty-bridge.exe: program.o $(IMPL_OBJS)
	$(CC) -o $@ $^ $(CFLAGS) $(LDFLAGS)

test.exe: test.o $(IMPL_OBJS)
	$(CC) -o $@ $^ $(CFLAGS)  $(LDFLAGS)

test: test.exe
	./test.exe

clean:
	rm -f *.o *.exe

.PHONY: all test clean
