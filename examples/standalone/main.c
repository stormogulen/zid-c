/* A plain C program using an installed zid-c: see the Makefile next to it. */
#include <stdint.h>
#include <stdio.h>

#include "zid.h"

int main(void) {
    if (zid_abi_version() != ZID_ABI_VERSION) {
        fprintf(stderr, "zid.h and libzid.a don't match\n");
        return 1;
    }

    zid_generator_t gen;
    if (zid_generator_init(&gen, 1) != ZID_OK) return 1;

    for (int i = 0; i < 3; i++) {
        uint64_t id;
        int rc;
        while ((rc = zid_generator_next(&gen, &id)) == ZID_ERR_SEQUENCE_EXHAUSTED) {
        }
        if (rc != ZID_OK) return 1;

        char text[ZID_STR_BUFFER_SIZE];
        zid_to_string(id, text, sizeof text);

        zid_parts_t parts;
        zid_unpack(id, &parts);
        printf("%s  node=%u sequence=%u unix_ms=%llu\n", text, parts.node, parts.sequence,
               (unsigned long long)parts.timestamp_millis);
    }
    return 0;
}
