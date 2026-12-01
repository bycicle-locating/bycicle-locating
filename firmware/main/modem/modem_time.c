#include "modem_time.h"

#include <stdbool.h>
#include <stdio.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "modem_at.h"
#include "modem_gnss.h"
#include "modem_time_parse.h"

static const char *TAG = "bkl.time";

/*
 * 时间来源顺序（见《ECx00x&EG800K&EG810M&EG91xN&EG915K&EG950A Series AT Commands Manual》
 * 的时间章节；随附版本未入库，章节号待按采购版本补齐）：
 *   AT+QLTS=2                       网络侧 UTC
 *   AT+CCLK?                        模组时钟（网络同步后的本地时间）
 *   AT+CCLK="yy/MM/dd,hh:mm:ss±zz"  用 GNSS UTC 回写模组时钟
 * 模组 TLS 栈用自身时钟校验 broker 证书，所以 GNSS 回退必须写回成功。
 */

static portMUX_TYPE s_time_lock = portMUX_INITIALIZER_UNLOCKED;
static bool s_valid;
static int64_t s_epoch_s;
static TickType_t s_tick_at_sync;

static void store_time(int64_t epoch_s)
{
    TickType_t now = xTaskGetTickCount();
    taskENTER_CRITICAL(&s_time_lock);
    s_epoch_s = epoch_s;
    s_tick_at_sync = now;
    s_valid = true;
    taskEXIT_CRITICAL(&s_time_lock);
}

int64_t bkl_time_now_s(void)
{
    taskENTER_CRITICAL(&s_time_lock);
    bool valid = s_valid;
    int64_t epoch = s_epoch_s;
    TickType_t then = s_tick_at_sync;
    taskEXIT_CRITICAL(&s_time_lock);

    if (!valid) {
        return 0;
    }
    TickType_t now = xTaskGetTickCount();
    int64_t elapsed_ms = (int64_t)(now - then) * portTICK_PERIOD_MS;
    return epoch + elapsed_ms / 1000;
}

static esp_err_t set_module_clock(int64_t epoch_s)
{
    char ts[32];
    if (bkl_time_format_cclk(epoch_s, ts, sizeof(ts)) != 0) {
        return ESP_ERR_INVALID_ARG;
    }

    char cmd[48];
    int n = snprintf(cmd, sizeof(cmd), "AT+CCLK=\"%s\"", ts);
    if (n < 0 || (size_t)n >= sizeof(cmd)) {
        return ESP_ERR_INVALID_SIZE;
    }
    return bkl_at_cmd(cmd, "OK", NULL, 0, 2000);
}

esp_err_t bkl_time_sync(uint32_t timeout_ms)
{
    char line[BKL_AT_LINE_MAX];
    int64_t epoch = 0;

    if (bkl_at_cmd("AT+QLTS=2", "+QLTS:", line, sizeof(line), timeout_ms) == ESP_OK &&
        bkl_time_parse_qlts(line, &epoch) == 0) {
        store_time(epoch);
        ESP_LOGI(TAG, "time from QLTS: %lld", (long long)epoch);
        return ESP_OK;
    }

    epoch = 0;
    if (bkl_at_cmd("AT+CCLK?", "+CCLK:", line, sizeof(line), timeout_ms) == ESP_OK &&
        bkl_time_parse_cclk(line, &epoch) == 0) {
        store_time(epoch);
        ESP_LOGI(TAG, "time from CCLK: %lld", (long long)epoch);
        return ESP_OK;
    }

    TickType_t start = xTaskGetTickCount();
    do {
        bkl_gnss_fix_t fix;
        esp_err_t err = bkl_gnss_read(&fix);
        if (err == ESP_OK && fix.valid && fix.sample.ts_s > 0) {
            if (set_module_clock(fix.sample.ts_s) != ESP_OK) {
                ESP_LOGE(TAG, "GNSS UTC 有效但写入模组时钟失败，TLS 不能安全启动");
                return ESP_ERR_INVALID_RESPONSE;
            }
            store_time(fix.sample.ts_s);
            ESP_LOGI(TAG, "time from GNSS: %lld", (long long)fix.sample.ts_s);
            return ESP_OK;
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    } while ((uint32_t)((xTaskGetTickCount() - start) * portTICK_PERIOD_MS) < timeout_ms);

    ESP_LOGW(TAG, "time unavailable after %u ms", (unsigned)timeout_ms);
    return ESP_ERR_TIMEOUT;
}
