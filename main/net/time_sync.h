/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include <time.h>

// esp_netif 与默认事件循环就绪后、Wi-Fi 启动前调用一次。失败返回 IDF 错误。
// 可选通知在默认事件任务（校时）或设置调用任务（改时区）中锁外调用，
// 可能并发；仅做唤醒，不可阻塞、递归改时区。联网变化由 Wi-Fi 层另行通知。
esp_err_t time_sync_init(const char *zone, void (*notify)(void));
// 以下为任务接口。由应用层按顺序转交 STA 获取/失去 IPv4；重新联网会重启 SNTP。
esp_err_t time_sync_network(bool online);
// 仅本模块写 TZ。非法字符或长度返回 ESP_ERR_INVALID_ARG，未初始化返回
// ESP_ERR_INVALID_STATE，环境变量分配失败返回 ESP_ERR_NO_MEM。
esp_err_t time_sync_set_zone(const char *zone);
// 可并发；校时后断网仍使用本地时钟。未校时、UTC 年份不足 2027 或初始化失败返回 NULL。
// 成功返回调用者提供的 out，可直接把返回值传给存储模块。
struct tm *time_sync_local(struct tm *out);
