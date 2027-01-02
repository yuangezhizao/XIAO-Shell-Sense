/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    bool online, ap;
    char ip[16];       // STA 获得的 IPv4，离线为空
    char ap_ssid[16];  // 热点地址固定为 192.168.4.1
} wifi_mgr_status_t;

enum { WIFI_SCAN_LIMIT = 20 };
typedef struct {
    char ssid[33];
    int8_t rssi;
    bool secured;
} wifi_network_t;

// esp_netif 与默认事件循环就绪后单任务启动。失败释放本次资源并透传错误，
// 内存不足返回 ESP_ERR_NO_MEM；已启动再次调用返回 ESP_ERR_INVALID_STATE。
// 成功表示已启动，不等同联网。通知在管理任务中串行、锁外执行（首次及状态变化），
// 入参只在回调期间有效；勿阻塞或发起扫描。mDNS 失败只记日志，不妨碍 IP 访问。
esp_err_t wifi_mgr_init(const char *ssid, const char *password,
                        void (*notify)(const wifi_mgr_status_t *status));
// 任务接口，复制参数后异步应用，后一次覆盖尚未处理的请求；未启动返回
// ESP_ERR_INVALID_STATE，SSID/密码超过 32/63 字节或为空指针返回 ESP_ERR_INVALID_ARG。
// 切换时先等旧连接断开，最多等两秒。SSID 为空仅开热点；APSTA 下切换信道
// 可能导致已有热点客户端断开。
esp_err_t wifi_mgr_configure(const char *ssid, const char *password);
// 任务安全；未启动时返回全零。
void wifi_mgr_status(wifi_mgr_status_t *out);
// 同步扫描可能耗时数秒，只能在普通任务调用。仅热点时临时开启 STA 扫描，不连接。
// 调用者提供 WIFI_SCAN_LIMIT 个位置，按信号强度返回最多 20 条。忙或连接中返回
// ESP_ERR_WIFI_STATE，稍后重试；其他错误透传，失败 *count 为 0。SSID 是未经信任的字节串。
esp_err_t wifi_mgr_scan(wifi_network_t *out, size_t *count);
