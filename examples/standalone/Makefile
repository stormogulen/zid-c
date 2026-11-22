# A plain C build against an installed zid-c, with no Zig involved:
#
#     (cd ../.. && zig build)     # installs zig-out/lib/libzid.a and zig-out/include/zid.h
#     make && ./standalone
#
# ZID points at the install prefix; CC can be any C11 compiler.

ZID ?= ../../zig-out
CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -O2

standalone: main.c $(ZID)/include/zid.h $(ZID)/lib/libzid.a
	$(CC) $(CFLAGS) -I$(ZID)/include main.c $(ZID)/lib/libzid.a -o $@

clean:
	rm -f standalone

.PHONY: clean
