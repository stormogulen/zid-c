/*
 * One zid_atomic_generator_t shared by several threads: every id must be
 * unique across all of them, and increasing within each thread. Run by
 * `zig build test` on targets with pthreads (not Windows).
 */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "zid.h"

#define THREADS 4
#define PER_THREAD 20000

static zid_atomic_generator_t shared; /* one instance, shared by pointer */
static uint64_t ids[THREADS * PER_THREAD];
static int errors[THREADS];

static void *worker(void *arg) {
    const int index = *(const int *)arg;
    uint64_t previous = 0;
    for (int i = 0; i < PER_THREAD; i++) {
        uint64_t id = 0;
        int rc;
        while ((rc = zid_atomic_generator_next(&shared, &id)) == ZID_ERR_SEQUENCE_EXHAUSTED) {
        }
        if (rc != ZID_OK) {
            errors[index] = rc;
            return NULL;
        }
        if (id <= previous) {
            errors[index] = 1; /* not increasing within this thread */
            return NULL;
        }
        previous = id;
        ids[index * PER_THREAD + i] = id;
    }
    return NULL;
}

static int compare_ids(const void *a, const void *b) {
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

int main(void) {
    if (!zid_atomic_supported()) {
        printf("skipped: the atomic generator needs 64-bit atomics\n");
        return 0;
    }
    if (zid_atomic_generator_init(&shared, 1) != ZID_OK) {
        fprintf(stderr, "init failed\n");
        return 1;
    }

    pthread_t threads[THREADS];
    int indices[THREADS];
    for (int t = 0; t < THREADS; t++) {
        indices[t] = t;
        if (pthread_create(&threads[t], NULL, worker, &indices[t]) != 0) {
            fprintf(stderr, "pthread_create failed\n");
            return 1;
        }
    }
    for (int t = 0; t < THREADS; t++) pthread_join(threads[t], NULL);

    for (int t = 0; t < THREADS; t++) {
        if (errors[t]) {
            fprintf(stderr, "thread %d failed: %d\n", t, errors[t]);
            return 1;
        }
    }

    /* Across threads: sorted, every id strictly greater than the one before. */
    qsort(ids, THREADS * PER_THREAD, sizeof ids[0], compare_ids);
    for (int i = 1; i < THREADS * PER_THREAD; i++) {
        if (ids[i] <= ids[i - 1]) {
            fprintf(stderr, "duplicate id across threads\n");
            return 1;
        }
    }

    printf("%d threads x %d ids = %d, all unique\n", THREADS, PER_THREAD, THREADS * PER_THREAD);
    return 0;
}
