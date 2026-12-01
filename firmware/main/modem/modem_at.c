#include "modem_at.h"

#include <string.h>

#include "at_parser.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "bkl.at";

#define BKL_AT_URC_MAX 4
#define BKL_AT_READ_CHUNK 256
#define BKL_AT_PROBE_TIMEOUT_MS 2000

static int s_uart_num = -1;
static bool s_uart_ready;
static bool s_modem_ready;

/* 串行化调用方；响应状态由 s_state_lock 保护。 */
static SemaphoreHandle_t s_cmd_lock;
static SemaphoreHandle_t s_state_lock;
static SemaphoreHandle_t s_resp_sem;

static portMUX_TYPE s_urc_lock = portMUX_INITIALIZER_UNLOCKED;
static bkl_urc_handler_t s_urc_handlers[BKL_AT_URC_MAX];
static void *s_urc_ctx[BKL_AT_URC_MAX];
static size_t s_urc_count;

/* 读任务拥有累加器；超时重试时由命令方请求复位。 */
static portMUX_TYPE s_acc_lock = portMUX_INITIALIZER_UNLOCKED;
static volatile bool s_acc_reset_req;

static struct {
    bool pending;
    const char *expect_prefix;
    bool got_line;
    bool got_ok;
    bool got_error;
    char line[BKL_AT_LINE_MAX];
} s_cmd_state;

static const char *skip_ws(const char *s)
{
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') {
        s++;
    }
    return s;
}

static bool line_matches(const char *line, const char *prefix)
{
    if (prefix == NULL || *prefix == '\0') {
        return false;
    }
    line = skip_ws(line);
    return strncmp(line, prefix, strlen(prefix)) == 0;
}

static void copy_state_line(const char *line)
{
    size_t n = strlen(line);
    if (n >= sizeof(s_cmd_state.line)) {
        n = sizeof(s_cmd_state.line) - 1;
    }
    memcpy(s_cmd_state.line, line, n);
    s_cmd_state.line[n] = '\0';
}

static void dispatch_urc(const char *line)
{
    bkl_urc_handler_t handlers[BKL_AT_URC_MAX];
    void *ctx[BKL_AT_URC_MAX];
    size_t count;

    taskENTER_CRITICAL(&s_urc_lock);
    count = s_urc_count;
    memcpy(handlers, s_urc_handlers, sizeof(handlers));
    memcpy(ctx, s_urc_ctx, sizeof(ctx));
    taskEXIT_CRITICAL(&s_urc_lock);

    for (size_t i = 0; i < count; i++) {
        if (handlers[i] != NULL) {
            (void)handlers[i](line, ctx[i]);
        }
    }
}

static void handle_line(const char *line)
{
    bkl_at_line_kind_t kind = bkl_at_classify_line(line, NULL);
    bool consumed = false;

    xSemaphoreTake(s_state_lock, portMAX_DELAY);
    if (s_cmd_state.pending &&
        !s_cmd_state.got_line && !s_cmd_state.got_ok && !s_cmd_state.got_error) {
        if (line_matches(line, s_cmd_state.expect_prefix)) {
            copy_state_line(line);
            s_cmd_state.got_line = true;
            consumed = true;
        } else if (kind == BKL_AT_LINE_OK &&
                   (s_cmd_state.expect_prefix == NULL ||
                    s_cmd_state.expect_prefix[0] == '\0' ||
                    strcmp(s_cmd_state.expect_prefix, "OK") == 0)) {
            copy_state_line(line);
            s_cmd_state.got_ok = true;
            consumed = true;
        } else if (kind == BKL_AT_LINE_ERROR) {
            copy_state_line(line);
            s_cmd_state.got_error = true;
            consumed = true;
        }
    }
    xSemaphoreGive(s_state_lock);

    if (consumed) {
        xSemaphoreGive(s_resp_sem);
    } else if (kind == BKL_AT_LINE_URC) {
        dispatch_urc(line);
    }
}

static void reader_task(void *arg)
{
    (void)arg;
    uint8_t chunk[BKL_AT_READ_CHUNK];
    char line[BKL_AT_LINE_MAX];
    bkl_at_line_acc_t acc;
    bkl_at_line_acc_reset(&acc);

    for (;;) {
        int n = uart_read_bytes(s_uart_num, chunk, sizeof(chunk), pdMS_TO_TICKS(20));
        for (int i = 0; i < n; i++) {
            taskENTER_CRITICAL(&s_acc_lock);
            bool reset = s_acc_reset_req;
            s_acc_reset_req = false;
            taskEXIT_CRITICAL(&s_acc_lock);
            if (reset) {
                bkl_at_line_acc_reset(&acc);
            }

            int r = bkl_at_line_acc_feed(&acc, (char)chunk[i], line, sizeof(line));
            if (r == 1) {
                handle_line(line);
            } else if (r < 0) {
                ESP_LOGW(TAG, "AT line dropped (too long)");
            }
        }
    }
}

static void request_acc_reset(void)
{
    taskENTER_CRITICAL(&s_acc_lock);
    s_acc_reset_req = true;
    taskEXIT_CRITICAL(&s_acc_lock);
}

esp_err_t bkl_at_init(int uart_num, int tx_gpio, int rx_gpio, int baud)
{
    if (uart_num < 0 || baud <= 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_uart_ready) {
        return s_modem_ready ? ESP_OK : ESP_ERR_INVALID_STATE;
    }

    s_cmd_lock = xSemaphoreCreateMutex();
    s_state_lock = xSemaphoreCreateMutex();
    s_resp_sem = xSemaphoreCreateBinary();
    if (s_cmd_lock == NULL || s_state_lock == NULL || s_resp_sem == NULL) {
        ESP_LOGE(TAG, "无法创建 AT 引擎同步对象");
        return ESP_ERR_NO_MEM;
    }

    const uart_config_t cfg = {
        .baud_rate = baud,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    esp_err_t err = uart_driver_install(uart_num, 4096, 4096, 0, NULL, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "uart_driver_install(%d) 失败: %s", uart_num, esp_err_to_name(err));
        return err;
    }
    err = uart_param_config(uart_num, &cfg);
    if (err == ESP_OK) {
        err = uart_set_pin(uart_num, tx_gpio, rx_gpio, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "UART 配置失败: %s", esp_err_to_name(err));
        return err;
    }

    s_uart_num = uart_num;
    if (xTaskCreate(reader_task, "bkl_at_rx", 4096, NULL, 10, NULL) != pdPASS) {
        ESP_LOGE(TAG, "无法创建 AT 读任务");
        return ESP_ERR_NO_MEM;
    }
    s_uart_ready = true;

    err = bkl_at_cmd("AT", "OK", NULL, 0, BKL_AT_PROBE_TIMEOUT_MS);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "模组无应答（%s），UART 已就绪，稍后可重试", esp_err_to_name(err));
        return err;
    }
    (void)bkl_at_cmd("ATE0", "OK", NULL, 0, BKL_AT_PROBE_TIMEOUT_MS);

    ESP_LOGI(TAG, "AT ready (uart=%d tx=%d rx=%d baud=%d)", uart_num, tx_gpio, rx_gpio, baud);
    return ESP_OK;
}

esp_err_t bkl_at_cmd(const char *cmd, const char *expect_prefix,
                     char *out, size_t out_cap, uint32_t timeout_ms)
{
    if (cmd == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_uart_ready || s_cmd_lock == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_cmd_lock, pdMS_TO_TICKS(timeout_ms + 1000)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    esp_err_t result = ESP_ERR_TIMEOUT;
    TickType_t start = xTaskGetTickCount();

    for (int attempt = 0; attempt < 2; attempt++) {
        while (xSemaphoreTake(s_resp_sem, 0) == pdTRUE) {
        }
        xSemaphoreTake(s_state_lock, portMAX_DELAY);
        s_cmd_state.pending = true;
        s_cmd_state.expect_prefix = expect_prefix;
        s_cmd_state.got_line = false;
        s_cmd_state.got_ok = false;
        s_cmd_state.got_error = false;
        s_cmd_state.line[0] = '\0';
        xSemaphoreGive(s_state_lock);

        if (attempt > 0) {
            request_acc_reset();
            uart_flush_input(s_uart_num);
        }

        uart_write_bytes(s_uart_num, cmd, strlen(cmd));
        uart_write_bytes(s_uart_num, "\r\n", 2);

        TickType_t deadline = xTaskGetTickCount() + pdMS_TO_TICKS(timeout_ms);
        bool matched = false;
        while ((int32_t)(deadline - xTaskGetTickCount()) > 0) {
            TickType_t remaining = deadline - xTaskGetTickCount();
            if (xSemaphoreTake(s_resp_sem, remaining) != pdTRUE) {
                break;
            }

            bool got_line;
            bool got_ok;
            bool got_error;
            char line[BKL_AT_LINE_MAX];
            xSemaphoreTake(s_state_lock, portMAX_DELAY);
            got_line = s_cmd_state.got_line;
            got_ok = s_cmd_state.got_ok;
            got_error = s_cmd_state.got_error;
            memcpy(line, s_cmd_state.line, sizeof(line));
            if (got_line || got_ok || got_error) {
                s_cmd_state.pending = false;
                s_cmd_state.expect_prefix = NULL;
            }
            xSemaphoreGive(s_state_lock);

            if (!got_line && !got_ok && !got_error) {
                continue; /* 迟到的信号，继续等本次响应 */
            }

            if (out != NULL && out_cap > 0) {
                size_t n = strlen(line);
                if (n >= out_cap) {
                    n = out_cap - 1;
                }
                memcpy(out, line, n);
                out[n] = '\0';
            }
            if (got_line || got_ok) {
                result = ESP_OK;
                s_modem_ready = true;
            } else {
                result = ESP_ERR_INVALID_RESPONSE;
            }
            matched = true;
            break;
        }

        if (matched) {
            break;
        }

        ESP_LOGW(TAG, "AT 超时: %s（第 %d 次）", cmd, attempt + 1);
        xSemaphoreTake(s_state_lock, portMAX_DELAY);
        s_cmd_state.pending = false;
        s_cmd_state.expect_prefix = NULL;
        xSemaphoreGive(s_state_lock);
    }

    xSemaphoreGive(s_cmd_lock);

    if (result != ESP_OK) {
        ESP_LOGW(TAG, "AT 命令失败: %s -> %s (%lld ms)", cmd, esp_err_to_name(result),
                 (long long)((xTaskGetTickCount() - start) * portTICK_PERIOD_MS));
    }
    return result;
}

esp_err_t bkl_at_register_urc(bkl_urc_handler_t handler, void *ctx)
{
    if (handler == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = ESP_OK;
    taskENTER_CRITICAL(&s_urc_lock);
    if (s_urc_count >= BKL_AT_URC_MAX) {
        err = ESP_ERR_NO_MEM;
    } else {
        s_urc_handlers[s_urc_count] = handler;
        s_urc_ctx[s_urc_count] = ctx;
        s_urc_count++;
    }
    taskEXIT_CRITICAL(&s_urc_lock);
    return err;
}

bool bkl_at_ready(void)
{
    return s_modem_ready;
}
