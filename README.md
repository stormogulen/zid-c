# zid-c

[![CI](https://github.com/stormogulen/zid-c/actions/workflows/main.yml/badge.svg)](https://github.com/stormogulen/zid-c/actions/workflows/main.yml)
[![Zig](https://img.shields.io/badge/zig-0.16.0%20%7C%200.17.1-orange)](https://ziglang.org/)

A C API for [zid](https://github.com/stormogulen/zid): time-ordered 64-bit
ids, generated without allocation, usable from C or anything that can
call C.

zid itself is about typed, compile-time-checked ids with layouts you
choose. This package trades that for reach: one fixed profile and plain
`uint64_t` ids. It lives apart from zid so that zid doesn't take on the
profile, the process-wide clock, or the ABI promises a C library makes.

**Status: experimental.** The profile and the generator storage size are
compiled into every C caller, so changing either breaks the ABI. Expect
that to happen before 1.0 if it has to. When it does, `ZID_ABI_VERSION`
goes up, and `zid_abi_version()` lets a program check at startup that its
header and the linked library match.

Works with Zig 0.16.0 and 0.17.1.

## Building

```sh
zig build                         # zig-out/lib/libzid.a, zig-out/include/zid.h
zig build test                    # build and run every example's checks
zig build check -Dtarget=x86-linux  # compile only, for any target
```

Then compile your C code against `zig-out/include` and link
`zig-out/lib/libzid.a`, with any C compiler: `examples/standalone` does
exactly that with a three-line Makefile (checked with GCC as well as
`zig cc`).

## Examples

Each one is also a test that `zig build test` runs:

- `examples/c`: every function from C, including NULL pointers and
  bad input (`zig build run`).
- `examples/cpp`: the header from C++, checking its `extern "C"` guards.
- `examples/c_threads`: one `zid_atomic_generator_t` shared by four
  pthreads, 80,000 ids, all unique. Not on Windows, which has no
  pthreads.
- `examples/standalone`: a plain C program built against the *installed*
  header and library, the way an outside project uses them.

## Using it

`zig build` installs a static library and its header,
`zig-out/lib/libzid.a` and `zig-out/include/zid.h`, for using zid from C
(or anything that calls C). It offers one fixed `OrderedId` profile: 41
timestamp bits, 10 node bits and 12 sequence bits from a 2025-01-01
epoch, with ids as plain `uint64_t`.

```c
#include "zid.h"

zid_generator_t gen;                 /* caller-owned, no allocation */
if (zid_generator_init(&gen, 7) != ZID_OK) { /* node above ZID_NODE_MAX */ }

uint64_t id;
int rc;
while ((rc = zid_generator_next(&gen, &id)) == ZID_ERR_SEQUENCE_EXHAUSTED) {
}  /* the millisecond is full: ask again */

char text[ZID_STR_BUFFER_SIZE];
zid_to_string(id, text, sizeof text);  /* 13 characters plus NUL */
```

- **Errors** are `ZID_OK` (0) or a negative `zid_error_t`; results come
  back through out-pointers. A NULL where a pointer is required returns
  `ZID_ERR_INVALID_ARG` rather than crashing. The one exception is zid's
  always-on "ids strictly increase" check, which aborts the process:
  continuing would hand out a duplicate id.
- **One owner per generator:** never copy an initialized
  `zid_generator_t` (no struct assignment, no `memcpy`). A copy continues
  from the same last id and can repeat ids.
- **Threads:** `zid_generator_*` is for one thread at a time;
  `zid_atomic_generator_*` is one instance shared by many threads. On
  32-bit targets the atomic generator isn't available:
  `zid_atomic_supported()` returns 0 and its functions return
  `ZID_ERR_UNSUPPORTED`.
- **The header is the source of truth.** The library builds its id
  profile from the header's constants and checks the header's sizes
  against its own when it compiles, so the two can't drift apart.

`examples/c/main.c` calls every function, including the bad-input paths;
`zig build test` runs it, and so does `zig build run`.

## Not (yet) included

- `RandomOrderedId`: C has no portable 128-bit integer, so it would need
  a `{hi, lo}` struct or a 16-byte array.
- An injectable clock, for deterministic tests in C.
- `initAfterTimestamp` (the reserve-ahead restart pattern).

These get added when a real user needs them.

## License

MIT, see [LICENSE](LICENSE).
