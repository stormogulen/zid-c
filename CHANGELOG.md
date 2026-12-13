# Changelog

## Unreleased

### Changed
- Builds on Zig 0.17.1 as well as 0.16.0. The standalone `cc` check takes
  the header and `libzid.a` from the build graph instead of the install
  prefix, which 0.17 no longer exposes to build scripts.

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

### Documentation
- `zid.h`: document that each init function re-initializes the
  generator, that re-initializing the atomic generator while other
  threads may call into it is a data race, that callers inspecting
  error codes must treat unrecognized negative values as fatal, that a
  panic is not a recoverable C API error (it invokes Zig's panic
  handler, which aborts by default), and that `zid_unpack`'s timestamp
  is Unix time, not time since the 2025 epoch.
- `c_api.zig`: explain why clock reads do not access mutable Threaded
  state in the inspected `std.Io.Threaded` implementation (an
  implementation detail of that std version, not a guarantee of the
  std.Io interface), and state the panic behavior precisely.
