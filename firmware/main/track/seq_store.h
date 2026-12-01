#pragma once

#include <stdint.h>

#include "esp_err.h"

/*
 * 设备级单调 seq（NVS namespace "bkl"，key "seq"）。
 *
 * bkl_seq_next 先把新值写入 NVS 并 commit，成功后才返回；失败时 out 不变，
 * 调用方不得使用该号。重启后从最后成功持久化的值继续，避免被后端按
 * (device_id, seq) 去重吞点。
 */

esp_err_t bkl_seq_init(void);
esp_err_t bkl_seq_next(uint32_t *out);
