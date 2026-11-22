/*
 * The zid C API from C: every function, including the NULL and bad-input
 * paths. Run by `zig build test` and `zig build run-c`.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "zid.h"

static int failures = 0;

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__,      \
                    __LINE__, #cond);                                   \
            failures++;                                                 \
        }                                                               \
    } while (0)

/* The C idiom for a full millisecond: just ask again. */
static int next_retrying(zid_generator_t *gen, uint64_t *out) {
    int rc;
    while ((rc = zid_generator_next(gen, out)) == ZID_ERR_SEQUENCE_EXHAUSTED) {
    }
    return rc;
}

int main(void) {
    zid_generator_t gen;
    uint64_t first = 0, second = 0;

    /* The header and the linked library belong together. */
    CHECK(zid_abi_version() == ZID_ABI_VERSION);

    /* Bad arguments are codes, not crashes. */
    CHECK(zid_generator_init(NULL, 1) == ZID_ERR_INVALID_ARG);
    CHECK(zid_generator_init(&gen, ZID_NODE_MAX + 1) == ZID_ERR_INVALID_NODE);

    CHECK(zid_generator_init(&gen, 7) == ZID_OK);
    CHECK(zid_generator_next(&gen, NULL) == ZID_ERR_INVALID_ARG);
    CHECK(next_retrying(&gen, &first) == ZID_OK);
    CHECK(next_retrying(&gen, &second) == ZID_OK);
    CHECK(second > first);

    /* Fields. */
    zid_parts_t parts;
    CHECK(zid_unpack(first, NULL) == ZID_ERR_INVALID_ARG);
    CHECK(zid_unpack(first, &parts) == ZID_OK);
    CHECK(parts.node == 7);
    CHECK(parts.timestamp_millis >= ZID_EPOCH_UNIX_MILLIS);
    CHECK(zid_unpack(1ULL << 63, &parts) == ZID_ERR_RESERVED_BITS_SET);

    /* Strings: a round trip, and order is kept. */
    char a[ZID_STR_BUFFER_SIZE], b[ZID_STR_BUFFER_SIZE], small[ZID_STR_LEN];
    CHECK(zid_to_string(first, NULL, sizeof a) == ZID_ERR_INVALID_ARG);
    CHECK(zid_to_string(first, small, sizeof small) == ZID_ERR_INVALID_LENGTH);
    CHECK(zid_to_string(1ULL << 63, a, sizeof a) == ZID_ERR_RESERVED_BITS_SET);
    CHECK(zid_to_string(first, a, sizeof a) == ZID_OK);
    CHECK(zid_to_string(second, b, sizeof b) == ZID_OK);
    CHECK(strlen(a) == ZID_STR_LEN);
    CHECK(strcmp(a, b) < 0);

    uint64_t parsed = 0;
    CHECK(zid_parse(a, strlen(a), &parsed) == ZID_OK);
    CHECK(parsed == first);
    CHECK(zid_parse(a, strlen(a), NULL) == ZID_ERR_INVALID_ARG);
    CHECK(zid_parse(NULL, 0, &parsed) == ZID_ERR_INVALID_LENGTH);
    CHECK(zid_parse(NULL, ZID_STR_LEN, &parsed) == ZID_ERR_INVALID_ARG);
    CHECK(zid_parse("TOOSHORT", 8, &parsed) == ZID_ERR_INVALID_LENGTH);
    CHECK(zid_parse("000000000000a", ZID_STR_LEN, &parsed) == ZID_ERR_INVALID_CHARACTER);
    CHECK(zid_parse("G000000000000", ZID_STR_LEN, &parsed) == ZID_ERR_VALUE_TOO_LARGE);
    CHECK(zid_parse("8000000000000", ZID_STR_LEN, &parsed) == ZID_ERR_RESERVED_BITS_SET);

    /* Resuming after a restart: every new id is above the saved one. */
    zid_generator_t resumed;
    uint64_t after = 0;
    CHECK(zid_generator_init_after(NULL, 7, second) == ZID_ERR_INVALID_ARG);
    CHECK(zid_generator_init_after(&resumed, 8, second) == ZID_ERR_NODE_MISMATCH);
    CHECK(zid_generator_init_after(&resumed, 7, 1ULL << 63) == ZID_ERR_RESERVED_BITS_SET);
    CHECK(zid_generator_init_after(&resumed, 7, second) == ZID_OK);
    CHECK(next_retrying(&resumed, &after) == ZID_OK);
    CHECK(after > second);

    /* The atomic generator, where the target has 64-bit atomics. */
    zid_atomic_generator_t shared;
    if (zid_atomic_supported()) {
        uint64_t previous = 0, id = 0;
        CHECK(zid_atomic_generator_init(NULL, 3) == ZID_ERR_INVALID_ARG);
        CHECK(zid_atomic_generator_init(&shared, 3) == ZID_OK);
        CHECK(zid_atomic_generator_next(&shared, NULL) == ZID_ERR_INVALID_ARG);
        for (int i = 0; i < 10000; i++) {
            int rc;
            while ((rc = zid_atomic_generator_next(&shared, &id)) == ZID_ERR_SEQUENCE_EXHAUSTED) {
            }
            CHECK(rc == ZID_OK);
            CHECK(id > previous);
            previous = id;
        }
    } else {
        CHECK(zid_atomic_generator_init(&shared, 3) == ZID_ERR_UNSUPPORTED);
    }

    printf("first:  %s\nsecond: %s\n", a, b);
    if (failures) {
        fprintf(stderr, "%d C API check(s) failed\n", failures);
        return 1;
    }
    printf("all C API checks passed\n");
    return 0;
}
