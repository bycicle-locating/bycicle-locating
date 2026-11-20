#pragma once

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
