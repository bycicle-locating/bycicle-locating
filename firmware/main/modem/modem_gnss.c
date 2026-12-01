#include "modem_gnss.h"

#include <string.h>

#include "esp_log.h"

#include "gnss_parse.h"
#include "modem_at.h"

static const char *TAG = "bkl.gnss";

esp_err_t bkl_gnss_init(void)
{
    esp_err_t err = bkl_at_cmd("AT+QGPS=1", "OK", NULL, 0, 5000);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "AT+QGPS=1 失败（%s）", esp_err_to_name(err));
        return err;
    }
    ESP_LOGI(TAG, "GNSS 已打开");
    return ESP_OK;
}

esp_err_t bkl_gnss_power(bool on)
{
    return bkl_at_cmd(on ? "AT+QGPS=1" : "AT+QGPS=0", "OK", NULL, 0, 5000);
}

esp_err_t bkl_gnss_read(bkl_gnss_fix_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    out->valid = false;
    out->satellites = 0;
    out->sample.fix = BKL_FIX_NONE;

    char line[BKL_AT_LINE_MAX];
    line[0] = '\0';
    esp_err_t err = bkl_at_cmd("AT+QGPSLOC?", "+QGPSLOC:", line, sizeof(line), 5000);

    /* 室内未定位是正常状态，不是故障。 */
    if (err == ESP_ERR_INVALID_RESPONSE && strstr(line, "516") != NULL) {
        return ESP_ERR_NOT_FOUND;
    }
    if (err != ESP_OK) {
        return err;
    }

    bkl_point_t point = {0};
    uint8_t satellites = 0;
    err = bkl_gnss_parse_qgpsloc(line, &point, &satellites);
    if (err != ESP_OK) {
        return err;
    }

    out->sample = point;
    out->satellites = satellites;
    out->valid = bkl_point_is_valid(&point);
    return out->valid ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}
