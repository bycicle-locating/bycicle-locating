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

/*
 * 单条命令的响应状态机（纯函数）。
 *
 * 关键语义：数据行命中（MATCH）后不立即完成，要等终端 OK/ERROR 被消费；
 * 这样下一条命令不会把上一条的 trailing OK 当成自己的完成。OK 先于 URC
 * 的命令（QMTOPEN/QMTCONN）会先记 ok_seen，URC 命中即完成。
 */
typedef enum {
    BKL_AT_ACTION_IGNORE = 0,
    BKL_AT_ACTION_MATCH,    /* 数据行命中；调用方缓存该行并继续等 */
    BKL_AT_ACTION_COMPLETE, /* 命令成功；have_match 时用缓存行，否则当前行是 OK */
    BKL_AT_ACTION_ERROR,    /* 命令失败；当前行是错误行 */
    BKL_AT_ACTION_URC,      /* 非本次命令的 URC；交给上层分发 */
} bkl_at_action_t;

typedef struct {
    bool pending;
    bool expect_ok;   /* 命令只等 OK（expect_prefix 为空或 "OK"） */
    bool have_match;  /* 已缓存数据行 */
    bool ok_seen;     /* 数据行之前先收到 OK */
} bkl_at_cmd_state_t;

void bkl_at_state_begin(bkl_at_cmd_state_t *st, bool expect_ok);
bkl_at_action_t bkl_at_state_step(bkl_at_cmd_state_t *st, bkl_at_line_kind_t kind,
                                  bool matches_prefix);
