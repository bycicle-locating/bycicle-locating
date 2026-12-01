#include "gnss_parse.h"

#include "esp_log.h"

static const char *TAG = "bkl.gnss";

esp_err_t bkl_gnss_parse_qgpsloc(const char *response, bkl_point_t *out,
                                 uint8_t *satellites)
{
    (void)response;
    if (out == NULL || satellites == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    out->fix = BKL_FIX_NONE;
    *satellites = 0;

    /* TODO(Task 12)：抓真实 AT+QGPSLOC? 样本后按实际字段顺序实现。 */
    static bool logged;
    if (!logged) {
        ESP_LOGW(TAG, "QGPSLOC 解析器未实现（等待真机样本）");
        logged = true;
    }
    return ESP_ERR_NOT_SUPPORTED;
}
