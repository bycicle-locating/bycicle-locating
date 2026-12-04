#pragma once

#include <stdint.h>

#include "esp_err.h"

/*
 * 设备身份与 MQTT 凭据从 NVS 读取；由 scripts/provision-device.py 写入。
 *
 * 不在 Kconfig 里放密码或真实设备 ID：sdkconfig 会被提交，NVS 不会。
 */
typedef struct {
    char device_id[32];
    char mqtt_host[64];
    uint16_t mqtt_port;
    char mqtt_user[32];
    char mqtt_pass[64];
} bkl_dev_config_t;

/* 读取 namespace bkl 下的 device_id/mqtt_host/mqtt_port/mqtt_user/mqtt_pass。
 * 缺失或超长返回 ESP_ERR_NOT_FOUND/ESP_ERR_INVALID_SIZE。 */
esp_err_t bkl_dev_config_load(bkl_dev_config_t *out);
