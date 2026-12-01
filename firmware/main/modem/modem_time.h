#pragma once

#include <stdint.h>

#include "esp_err.h"

/*
 * TLS 前的时间门：优先网络时间，其次 GNSS 首次有效 UTC。
 * 时间无效时调用方不得启动 MQTT/TLS（证书校验需要正确的时间）。
 */

/* timeout_ms 是整个同步过程的总预算（QLTS / CCLK / 等 GNSS 共享）。
 * TLS 连接路径应以能覆盖 GNSS 首次定位（30–90 s）的预算重试调用。 */
esp_err_t bkl_time_sync(uint32_t timeout_ms);

/* 当前 UTC epoch 秒；未同步返回 0。同步后按 tick 单调推进。 */
int64_t bkl_time_now_s(void);
