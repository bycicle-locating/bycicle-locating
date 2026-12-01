#include <stdio.h>
#include <string.h>

#include "at_parser.h"

static int g_failures = 0;

static int feed_string(bkl_at_line_acc_t *acc, const char *s, char *out, size_t cap)
{
    for (; *s != '\0'; s++) {
        int r = bkl_at_line_acc_feed(acc, *s, out, cap);
        if (r != 0) {
            return r;
        }
    }
    return 0;
}

#define CHECK(cond)                                                         \
    do {                                                                    \
        if (!(cond)) {                                                      \
            fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            g_failures++;                                                   \
        }                                                                   \
    } while (0)

int main(void)
{
    CHECK(bkl_at_classify_line("OK", "+QMTOPEN:") == BKL_AT_LINE_OK);
    CHECK(bkl_at_classify_line("  OK\r\n", "+QMTOPEN:") == BKL_AT_LINE_OK);
    CHECK(bkl_at_classify_line("ERROR", "+QMTOPEN:") == BKL_AT_LINE_ERROR);
    CHECK(bkl_at_classify_line("+CME ERROR: 516", "+QGPSLOC:") == BKL_AT_LINE_ERROR);
    CHECK(bkl_at_classify_line("+QMTOPEN: 0,0", "+QMTOPEN:") == BKL_AT_LINE_URC);
    CHECK(bkl_at_classify_line("+QMTRECV: 0,1,\"v1/device/x/cmd\",42", "+QMTOPEN:") ==
          BKL_AT_LINE_URC);
    CHECK(bkl_at_classify_line("AT+QMTOPEN=0,\"h\",8883", "+QMTOPEN:") == BKL_AT_LINE_OTHER);
    CHECK(bkl_at_classify_line("", "+QMTOPEN:") == BKL_AT_LINE_OTHER);
    CHECK(bkl_at_classify_line(NULL, "+QMTOPEN:") == BKL_AT_LINE_OTHER);

    bkl_at_line_acc_t acc;
    char line[64];
    int r;

    bkl_at_line_acc_reset(&acc);
    CHECK(feed_string(&acc, "OK\r\n", line, sizeof(line)) == 1);
    CHECK(strcmp(line, "OK") == 0);

    bkl_at_line_acc_reset(&acc);
    CHECK(feed_string(&acc, "+QGPSLOC: 312304000,1214737000", line, sizeof(line)) == 0);
    CHECK(feed_string(&acc, "\r\n", line, sizeof(line)) == 1);
    CHECK(strcmp(line, "+QGPSLOC: 312304000,1214737000") == 0);

    bkl_at_line_acc_reset(&acc);
    CHECK(feed_string(&acc, "\r\n", line, sizeof(line)) == 1);
    CHECK(strcmp(line, "") == 0);

    bkl_at_line_acc_reset(&acc);
    CHECK(feed_string(&acc, "OK\n", line, sizeof(line)) == 1);
    CHECK(strcmp(line, "OK") == 0);

    bkl_at_line_acc_reset(&acc);
    r = 0;
    for (int i = 0; i < 300; i++) {
        r = bkl_at_line_acc_feed(&acc, 'A', line, sizeof(line));
        CHECK(r == 0);
    }
    CHECK(bkl_at_line_acc_feed(&acc, '\n', line, sizeof(line)) == -1);
    CHECK(feed_string(&acc, "OK\r\n", line, sizeof(line)) == 1);
    CHECK(strcmp(line, "OK") == 0);

    bkl_at_line_acc_reset(&acc);
    CHECK(feed_string(&acc, "HELLO\r\n", line, 4) == -1);
    CHECK(feed_string(&acc, "OK\r\n", line, sizeof(line)) == 1);
    CHECK(strcmp(line, "OK") == 0);

    bkl_at_line_acc_reset(&acc);
    CHECK(feed_string(&acc, "PART", line, sizeof(line)) == 0);
    bkl_at_line_acc_reset(&acc);
    CHECK(feed_string(&acc, "OK\r\n", line, sizeof(line)) == 1);
    CHECK(strcmp(line, "OK") == 0);

    CHECK(bkl_at_line_acc_feed(NULL, 'O', line, sizeof(line)) == -1);
    CHECK(bkl_at_line_acc_feed(&acc, 'O', NULL, 0) == -1);
    bkl_at_line_acc_reset(NULL);

    if (g_failures == 0) {
        printf("AT parser tests passed\n");
        return 0;
    }
    fprintf(stderr, "失败 %d 项\n", g_failures);
    return 1;
}
