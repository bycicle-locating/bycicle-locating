#include "at_parser.h"

#include <string.h>

static const char *skip_ws(const char *s)
{
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') {
        s++;
    }
    return s;
}

static size_t trimmed_len(const char *s)
{
    size_t len = strlen(s);
    while (len > 0) {
        char c = s[len - 1];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n') {
            break;
        }
        len--;
    }
    return len;
}

bkl_at_line_kind_t bkl_at_classify_line(const char *line, const char *expect_prefix)
{
    if (line == NULL) {
        return BKL_AT_LINE_OTHER;
    }
    const char *s = skip_ws(line);
    size_t len = trimmed_len(s);

    if (len == 2 && strncmp(s, "OK", 2) == 0) {
        return BKL_AT_LINE_OK;
    }
    if (len == 5 && strncmp(s, "ERROR", 5) == 0) {
        return BKL_AT_LINE_ERROR;
    }
    if (len >= 10 && strncmp(s, "+CME ERROR", 10) == 0) {
        return BKL_AT_LINE_ERROR;
    }
    if (len > 0 && s[0] == '+') {
        /* 匹配响应与其它 URC 都由上层按 expect_prefix 决定是否消费。 */
        (void)expect_prefix;
        return BKL_AT_LINE_URC;
    }
    return BKL_AT_LINE_OTHER;
}
