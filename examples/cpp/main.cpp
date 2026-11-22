// zid.h from C++: the header's extern "C" guards and alignas must work
// here too. Run by `zig build test`.
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "zid.h"

int main() {
    int failures = 0;
    auto check = [&](bool ok, const char *what) {
        if (!ok) {
            std::fprintf(stderr, "check failed: %s\n", what);
            failures++;
        }
    };

    check(zid_abi_version() == ZID_ABI_VERSION, "header and library match");
    static_assert(alignof(zid_generator_t) >= 8, "generator storage is 8-byte aligned in C++ too");

    zid_generator_t gen;
    check(zid_generator_init(&gen, 5) == ZID_OK, "init");

    std::uint64_t id = 0;
    int rc;
    while ((rc = zid_generator_next(&gen, &id)) == ZID_ERR_SEQUENCE_EXHAUSTED) {
    }
    check(rc == ZID_OK, "next");

    char text[ZID_STR_BUFFER_SIZE];
    check(zid_to_string(id, text, sizeof text) == ZID_OK, "to_string");
    check(std::strlen(text) == ZID_STR_LEN, "13 characters");

    std::uint64_t parsed = 0;
    check(zid_parse(text, ZID_STR_LEN, &parsed) == ZID_OK && parsed == id, "round trip");

    if (failures) return 1;
    std::printf("C++: %s, all checks passed\n", text);
    return 0;
}
