# Changelog

## Unreleased

### Added
- First version, moved out of zid so zid keeps its focus: `libzid.a` and
  `zid.h` with one fixed `OrderedId` profile (41/10/12 bits, 2025-01-01
  epoch), ids as `uint64_t`, generators in caller-owned storage, integer
  error codes and NULL-checked pointers.
- `ZID_ABI_VERSION` and `zid_abi_version()`, to detect a header and a
  library that don't belong together.
- The header is the single source of truth: the profile is built from
  its constants and its sizes are checked at compile time.
- `examples/c/main.c` (`zig build test`, `zig build run`) calls every
  function, including the bad-input paths.
- `examples/cpp`: the header compiled as C++ (`extern "C"`, `alignas`).
- `examples/c_threads`: one atomic generator shared by four pthreads;
  every id unique. Fails if a thread copies the generator instead.
- `examples/standalone`: a plain C build against the installed files,
  with a Makefile for any `cc`. `zig build test` builds it with
  `zig cc`.
