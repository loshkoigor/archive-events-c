CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -Wpedantic -O2

archive: src/main.c
	$(CC) $(CFLAGS) -o archive src/main.c

test: archive
	sh tests/run_tests.sh

clean:
	rm -f archive archive.exe archive.txt
