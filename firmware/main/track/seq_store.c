#include "seq_store.h"

#include <stdbool.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

#include "seq_core.h"

static const char *TAG = "bkl.seq";

#define BKL_SEQ_NAMESPACE "bkl"
#define BKL_SEQ_KEY "seq"

static SemaphoreHandle_t s_lock;
static bkl_seq_core_t s_core;
static bool s_loaded;

static int persist_nvs(void *ctx, uint32_t value)
{
    (void)ctx;
    nvs_handle_t h;
    esp_err_t err = nvs_open(BKL_SEQ_NAMESPACE, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open 失败: %s", esp_err_to_name(err));
        return -1;
    }

    err = nvs_set_u32(h, BKL_SEQ_KEY, value);
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "持久化 seq=%u 失败: %s", (unsigned)value, esp_err_to_name(err));
        return -1;
    }
    return 0;
}

esp_err_t bkl_seq_init(void)
{
    if (s_lock == NULL) {
        s_lock = xSemaphoreCreateMutex();
        if (s_lock == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }

    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_loaded = false;

    nvs_handle_t h;
    esp_err_t err = nvs_open(BKL_SEQ_NAMESPACE, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        xSemaphoreGive(s_lock);
        return err;
    }

    uint32_t last = 0;
    err = nvs_get_u32(h, BKL_SEQ_KEY, &last);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        last = 0;
        err = ESP_OK;
    }
    nvs_close(h);

    if (err == ESP_OK) {
        bkl_seq_core_init(&s_core, last, NULL, persist_nvs);
        s_loaded = true;
        ESP_LOGI(TAG, "seq last=%u", (unsigned)last);
    }
    xSemaphoreGive(s_lock);
    return err;
}

esp_err_t bkl_seq_next(uint32_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_lock == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (!s_loaded) {
        xSemaphoreGive(s_lock);
        return ESP_ERR_INVALID_STATE;
    }

    int rc = bkl_seq_core_next(&s_core, out);
    xSemaphoreGive(s_lock);
    return rc == 0 ? ESP_OK : ESP_FAIL;
}
