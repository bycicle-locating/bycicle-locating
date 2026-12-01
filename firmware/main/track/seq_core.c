#include "seq_core.h"

#include <stddef.h>

void bkl_seq_core_init(bkl_seq_core_t *seq, uint32_t last, void *ctx,
                       bkl_seq_persist_fn persist)
{
    if (seq == NULL) {
        return;
    }
    seq->last = last;
    seq->ctx = ctx;
    seq->persist = persist;
}

int bkl_seq_core_next(bkl_seq_core_t *seq, uint32_t *out)
{
    if (seq == NULL || out == NULL || seq->persist == NULL) {
        return -1;
    }
    if (seq->last == UINT32_MAX) {
        return -1;
    }

    uint32_t next = seq->last + 1;
    if (seq->persist(seq->ctx, next) != 0) {
        return -1;
    }

    seq->last = next;
    *out = next;
    return 0;
}
