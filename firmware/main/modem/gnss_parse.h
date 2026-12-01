#pragma once

#include <stdint.h>

#include "app_types.h"
#include "esp_err.h"

/*
 * 解析 AT+QGPSLOC? 的响应行。
 *
 * 字段顺序、南北纬/西经符号、km/h→m/s 的换算必须以真机样本为准
 * （plan Task 12）；拿到样本前本实现返回 ESP_ERR_NOT_SUPPORTED，
 * 不按“常见 Quectel 顺序”猜。
 *
 * 返回 ESP_OK 时写入 out 与 satellites；无定位返回 ESP_ERR_NOT_FOUND；
 * 格式错误返回 ESP_ERR_INVALID_ARG。
 */
esp_err_t bkl_gnss_parse_qgpsloc(const char *response, bkl_point_t *out,
                                 uint8_t *satellites);
