#include <stdint.h>
#include <stdio.h>

#include "seq_core.h"

static int g_failures = 0;

#define CHECK(cond)                                                         \
    do {                                                                    \
        if (!(cond)) {                                                      \
            fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            g_failures++;                                                   \
        }                                                                   \
    } while (0)

static int g_calls;
static int g_fail;
static uint32_t g_persisted;
static uint32_t g_last_seen_by_persist;

static int fake_persist(void *ctx, uint32_t value)
{
    bkl_seq_core_t *seq = ctx;
    g_calls++;
    g_last_seen_by_persist = seq->last;
    if (g_fail) {
        return -1;
    }
    g_persisted = value;
    return 0;
}

static void reset_counters(void)
{
    g_calls = 0;
    g_fail = 0;
    g_persisted = 0;
    g_last_seen_by_persist = 0;
}

int main(void)
{
    bkl_seq_core_t seq;
    uint32_t out = 0;

    reset_counters();
    bkl_seq_core_init(&seq, 0, &seq, fake_persist);
    CHECK(bkl_seq_core_next(&seq, &out) == 0);
    CHECK(out == 1);
    CHECK(g_persisted == 1);
    CHECK(g_last_seen_by_persist == 0); /* 先持久化，再推进内存状态 */
    CHECK(seq.last == 1);

    CHECK(bkl_seq_core_next(&seq, &out) == 0);
    CHECK(out == 2);
    CHECK(g_persisted == 2);
    CHECK(seq.last == 2);

    /* 写失败：不推进、不交付；下一次重试同一个值。 */
    g_fail = 1;
    out = 99;
    CHECK(bkl_seq_core_next(&seq, &out) == -1);
    CHECK(out == 99);
    CHECK(seq.last == 2);
    g_fail = 0;
    CHECK(bkl_seq_core_next(&seq, &out) == 0);
    CHECK(out == 3);
    CHECK(g_persisted == 3);

    /* 从已持久化的值继续，不重复上一个值。 */
    reset_counters();
    bkl_seq_core_init(&seq, 41, &seq, fake_persist);
    CHECK(bkl_seq_core_next(&seq, &out) == 0);
    CHECK(out == 42);

    /* 计数器耗尽：不调用持久化，也不回绕到 0。 */
    reset_counters();
    bkl_seq_core_init(&seq, UINT32_MAX, &seq, fake_persist);
    CHECK(bkl_seq_core_next(&seq, &out) == -1);
    CHECK(g_calls == 0);

    CHECK(bkl_seq_core_next(NULL, &out) == -1);
    CHECK(bkl_seq_core_next(&seq, NULL) == -1);
    bkl_seq_core_init(&seq, 0, &seq, NULL);
    CHECK(bkl_seq_core_next(&seq, &out) == -1);
    bkl_seq_core_init(NULL, 0, NULL, fake_persist);

    if (g_failures == 0) {
        printf("seq core tests passed\n");
        return 0;
    }
    fprintf(stderr, "失败 %d 项\n", g_failures);
    return 1;
}
