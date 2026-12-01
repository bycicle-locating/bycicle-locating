#pragma once

#include <stdint.h>

#include "esp_err.h"

/*
 * TLS 前的时间门：优先网络时间，其次 GNSS 首次有效 UTC。
 * 时间无效时调用方不得启动 MQTT/TLS（证书校验需要正确的时间）。
 */

/* timeout_ms 为每个阶段的上限：QLTS、CCLK、等待 GNSS 各一次。 */
esp_err_t bkl_time_sync(uint32_t timeout_ms);

/* 当前 UTC epoch 秒；未同步返回 0。同步后按 tick 单调推进。 */
int64_t bkl_time_now_s(void);
