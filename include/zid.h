/*
 * zid C API.
 *
 * One fixed id profile, the same in every build of this library:
 * 41 timestamp bits, 10 node bits, 12 sequence bits, counting milliseconds
 * from 2025-01-01T00:00:00Z. Ids are plain uint64_t values; strings are
 * 13 characters of Crockford's Base32 alphabet (strict: uppercase only).
 *
 * Every fallible function returns ZID_OK (0) or a negative zid_error_t
 * value, and writes results through out-pointers. Passing NULL where a
 * pointer is required returns ZID_ERR_INVALID_ARG instead of crashing.
 * Callers that inspect error codes must treat unrecognized negative
 * values as fatal. Future versions may add new error codes.
 *
 * Generators live in caller-owned storage (on the stack, in a struct, in
 * a global). The library never allocates.
 *
 * One owner per generator: never copy a zid_generator_t or a
 * zid_atomic_generator_t after initializing it (no struct assignment,
 * no memcpy). A copy continues from the same last id, so the two can
 * issue the same id. Pass pointers instead.
 *
 * An unrecoverable failure inside zid (an invariant violation, such as
 * an id that would not strictly increase) invokes Zig's panic handler,
 * which aborts the process by default. This is not a recoverable C API
 * error and cannot be returned as an error code.
 */
#ifndef ZID_H
#define ZID_H

#include <stdalign.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Bumped on every change that breaks code compiled against an older
 * header: the profile, the storage sizes, the error codes, a signature. */
#define ZID_ABI_VERSION 1

/* The id profile. Checked against the Zig side when the library builds. */
#define ZID_TIMESTAMP_BITS 41
#define ZID_NODE_BITS 10
#define ZID_SEQUENCE_BITS 12
#define ZID_NODE_MAX 1023
#define ZID_EPOCH_UNIX_MILLIS 1735689600000ULL /* 2025-01-01T00:00:00Z */

/* Length of an encoded id, and the buffer size zid_to_string needs. */
#define ZID_STR_LEN 13
#define ZID_STR_BUFFER_SIZE (ZID_STR_LEN + 1)

typedef enum zid_error {
  ZID_OK = 0,
  /* zid_*_next: the clock reads earlier than the last id. */
  ZID_ERR_CLOCK_MOVED_BACKWARDS = -1,
  /* zid_*_next: this millisecond's 4096 ids are used up; try again. */
  ZID_ERR_SEQUENCE_EXHAUSTED = -2,
  ZID_ERR_BEFORE_EPOCH = -3,
  ZID_ERR_TIMESTAMP_OVERFLOW = -4,
  /* zid_generator_init_after: the last id was issued for another node. */
  ZID_ERR_NODE_MISMATCH = -5,
  /* A raw id has bits set outside the profile's 63 bits. */
  ZID_ERR_RESERVED_BITS_SET = -6,
  /* A string isn't ZID_STR_LEN long, or a buffer is too small. */
  ZID_ERR_INVALID_LENGTH = -7,
  ZID_ERR_INVALID_CHARACTER = -8,
  ZID_ERR_VALUE_TOO_LARGE = -9,
  /* A required pointer was NULL. */
  ZID_ERR_INVALID_ARG = -10,
  /* A node id above ZID_NODE_MAX. */
  ZID_ERR_INVALID_NODE = -11,
  /* The atomic generator isn't available on this target (32-bit). */
  ZID_ERR_UNSUPPORTED = -12
} zid_error_t;

typedef struct zid_parts {
  uint64_t timestamp_millis; /* Unix milliseconds */
  uint16_t node;
  uint16_t sequence;
} zid_parts_t;

/*
 * Opaque, caller-owned generator storage. Large enough for the Zig
 * generator, checked when the library builds. Don't read or write the
 * bytes, and don't copy an initialized one (see the top of this file).
 */
typedef struct zid_generator {
  alignas(8) uint8_t _storage[64];
} zid_generator_t;

typedef struct zid_atomic_generator {
  alignas(8) uint8_t _storage[64];
} zid_atomic_generator_t;

/* The ZID_ABI_VERSION the linked library was built with. If it differs
 * from the header's, the header and the library don't belong together. */
int zid_abi_version(void);

/* --- Single-threaded generator: use from one thread at a time. -------- */

/* Re-initializes the generator, resetting its state. */
int zid_generator_init(zid_generator_t *gen, uint16_t node);

/* Re-initializes the generator to continue after `last_id`, an id this
 * node issued earlier (for example before a restart): every new id is
 * greater. Only safe if no other generator uses the same node meanwhile. */
int zid_generator_init_after(zid_generator_t *gen, uint16_t node,
                             uint64_t last_id);

int zid_generator_next(zid_generator_t *gen, uint64_t *out_id);

/* --- Atomic generator: one instance shared by many threads. ----------- */

/* Returns 1 if the atomic generator works on this target, else 0; when 0,
 * the zid_atomic_generator_* functions return ZID_ERR_UNSUPPORTED. */
int zid_atomic_supported(void);

/* Re-initializes the generator. Only safe when no other thread can be
 * calling into it: re-initializing while other threads are using it is
 * a data race. */
int zid_atomic_generator_init(zid_atomic_generator_t *gen, uint16_t node);

/* Safe to call from any number of threads on the same generator. */
int zid_atomic_generator_next(zid_atomic_generator_t *gen, uint64_t *out_id);

/* --- Ids: strings and fields. ----------------------------------------- */

/* Writes ZID_STR_LEN characters and a terminating NUL into `buf`, which
 * must hold at least ZID_STR_BUFFER_SIZE bytes. */
int zid_to_string(uint64_t id, char *buf, size_t buf_len);

/* Parses exactly `len` characters (no NUL needed). `str` may be NULL only
 * if `len` is 0, which is an invalid length. */
int zid_parse(const char *str, size_t len, uint64_t *out_id);

/* timestamp_millis is Unix time: milliseconds since 1970-01-01T00:00:00Z,
 * not since the id profile's 2025-01-01 epoch. */
int zid_unpack(uint64_t id, zid_parts_t *out_parts);

#ifdef __cplusplus
}
#endif

#endif /* ZID_H */
