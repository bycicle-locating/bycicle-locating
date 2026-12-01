#pragma once

#include <stdbool.h>
#include <stddef.h>

/*
 * AT 响应行分类（纯函数，可在主机单测）。
 *
 * 只回答“这一行是什么”，不维护命令状态、不碰 UART；modem_at.c 负责等待
 * 匹配与超时。expect_prefix 预留给需要区分“匹配响应/其它 URC”的调用方。
 */
typedef enum {
    BKL_AT_LINE_OTHER = 0, /* echo、空行、未知负载 */
    BKL_AT_LINE_OK,
    BKL_AT_LINE_ERROR,     /* ERROR 或 +CME ERROR */
    BKL_AT_LINE_URC,       /* 以 + 开头的 URC/匹配响应 */
} bkl_at_line_kind_t;

bkl_at_line_kind_t bkl_at_classify_line(const char *line, const char *expect_prefix);

/*
 * 增量行组装：UART 读任务按字节喂入，返回完整行（去掉 CR/LF）。
 * 超长行丢弃到下一个换行，避免把半行当响应匹配。
 */
#define BKL_AT_LINE_ACC_MAX 256

typedef struct {
    char buf[BKL_AT_LINE_ACC_MAX];
    size_t len;
    bool overflow;
} bkl_at_line_acc_t;

void bkl_at_line_acc_reset(bkl_at_line_acc_t *acc);

/* 返回 1=完整行已写入 out（NUL 结尾、去掉结尾 CR）；0=还需要更多字节；
 * -1=本行被丢弃（超过累加器容量或 out_cap），累加器已复位。 */
int bkl_at_line_acc_feed(bkl_at_line_acc_t *acc, char c, char *out, size_t out_cap);
