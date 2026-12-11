#include "modem_gnss.h"

#include <string.h>

#include "esp_log.h"

#include "gnss_parse.h"
#include "modem_at.h"

static const char *TAG = "bkl.gnss";
static bool s_gnss_on;

esp_err_t bkl_gnss_init(void)
{
    char line[BKL_AT_LINE_MAX] = {0};
    esp_err_t err = bkl_at_cmd("AT+QGPS=1", "OK", line, sizeof(line), 5000);
    if (err == ESP_ERR_INVALID_RESPONSE && strstr(line, "504") != NULL) {
        /* 504：GPS 已经打开，视为成功。 */
        s_gnss_on = true;
        ESP_LOGI(TAG, "GNSS 已处于开启状态");
        return ESP_OK;
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "AT+QGPS=1 失败（%s）", esp_err_to_name(err));
        return err;
    }
    s_gnss_on = true;
    ESP_LOGI(TAG, "GNSS 已打开");
    return ESP_OK;
}

esp_err_t bkl_gnss_power(bool on)
{
    esp_err_t err = bkl_at_cmd(on ? "AT+QGPS=1" : "AT+QGPS=0", "OK", NULL, 0, 5000);
    if (err == ESP_OK) {
        s_gnss_on = on;
    }
    return err;
}

esp_err_t bkl_gnss_read(bkl_gnss_fix_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    out->valid = false;
    out->satellites = 0;
    out->sample.fix = BKL_FIX_NONE;

    /* 启动时模组可能还没就绪；链路恢复后在这里补开 GNSS。
     * 有些固件在 GPS 已开启时对 AT+QGPS=1 回 ERROR，所以失败也继续查询。 */
    if (!s_gnss_on) {
        (void)bkl_gnss_init();
    }

    char line[BKL_AT_LINE_MAX];
    line[0] = '\0';
    esp_err_t err = bkl_at_cmd("AT+QGPSLOC?", "+QGPSLOC:", line, sizeof(line), 5000);

    /* 室内未定位是正常状态，不是故障。 */
    if (err == ESP_ERR_INVALID_RESPONSE && strstr(line, "516") != NULL) {
        s_gnss_on = true; /* 能报 516 说明 GNSS 已开 */
        return ESP_ERR_NOT_FOUND;
    }
    if (err != ESP_OK) {
        /* 模组复位或 GPS 被关闭时，下次读取会重新 AT+QGPS=1。 */
        if (err == ESP_ERR_INVALID_RESPONSE || err == ESP_ERR_TIMEOUT) {
            s_gnss_on = false;
        }
        return err;
    }
    s_gnss_on = true;

    bkl_point_t point = {0};
    uint8_t satellites = 0;
    err = bkl_gnss_parse_qgpsloc(line, &point, &satellites);
    if (err != ESP_OK) {
        return err;
    }

    out->sample = point;
    out->satellites = satellites;
    /* 解析阶段还没有分配 seq，这里只校验坐标与 fix。 */
    out->valid = bkl_point_coords_valid(&point);
    return out->valid ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}
