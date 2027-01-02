/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "esp_err.h"
#include "status_text.h"

// 启动时单任务调用一次，未应答释放总线并返回 ESP_ERR_NOT_FOUND，由主程序统一记录。
esp_err_t oled_hal_init(void);
// 可由多个任务调用，忙则丢弃这次刷新并返回 ESP_ERR_TIMEOUT。
// 传输失败后停用至重启，后续刷新与无屏一样直接返回 ESP_ERR_NOT_FOUND。
esp_err_t oled_hal_show(const status_values_t *values);
