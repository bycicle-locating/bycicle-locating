#pragma once

#include <stdint.h>

#include "app_types.h"
#include "esp_err.h"

/*
 * 解析 AT+QGPSLOC? 的响应行。
 *
 * 字段顺序取自 Quectel ECx00x/EG800K/EG810M/EG915N/EG950A GNSS
 * Application Note：
 *   +QGPSLOC: <UTC>,<latitude>,<longitude>,<HDOP>,<altitude>,<fix>,<COG>,
 *             <spkm>,<spkn>,<date>,<nsat>
 *
 * 支持模式 0（ddmm.mmmmN/S、dddmm.mmmmE/W）与模式 2（带符号十进制度）；
 * 模式 1（半球单独占一列）不在 M1a 范围。字段顺序仍需室外真机样本确认
 * （plan Task 12）。
 *
 * 返回 ESP_OK 时写入 out 与 satellites；无定位返回 ESP_ERR_NOT_FOUND；
 * 格式错误返回 ESP_ERR_INVALID_ARG。解析器不写 out->seq。
 */
esp_err_t bkl_gnss_parse_qgpsloc(const char *response, bkl_point_t *out,
                                 uint8_t *satellites);
