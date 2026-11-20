#include <stdio.h>

#include "at_parser.h"

static int g_failures = 0;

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

    if (g_failures == 0) {
        printf("AT parser tests passed\n");
        return 0;
    }
    fprintf(stderr, "失败 %d 项\n", g_failures);
    return 1;
}
