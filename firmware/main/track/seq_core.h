#pragma once

#include <stdint.h>

/*
 * 纯 seq 分配状态：只有 persist 回调成功后才推进 last。
 * 这样“先持久化再使用”的顺序可以在主机单测里验证，NVS 绑定留在 seq_store.c。
 */

typedef int (*bkl_seq_persist_fn)(void *ctx, uint32_t value);

typedef struct {
    uint32_t last;
    void *ctx;
    bkl_seq_persist_fn persist;
} bkl_seq_core_t;

void bkl_seq_core_init(bkl_seq_core_t *seq, uint32_t last, void *ctx,
                       bkl_seq_persist_fn persist);

/* 返回 0 成功并写入 out；-1 参数错误、持久化失败或计数器耗尽（不回绕到 0）。 */
int bkl_seq_core_next(bkl_seq_core_t *seq, uint32_t *out);
