/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    WIFI_LINK_NONE, WIFI_LINK_GOT_IP, WIFI_LINK_LOST_IP, WIFI_LINK_DOWN, WIFI_LINK_LEAVE
} wifi_link_t;

typedef struct {
    int64_t retry_at, fallback_at, connecting_until, disconnect_until;
    uint32_t fallback_ms, retry_ms;
    bool configured, online;
} wifi_policy_t;

// 单一调用者；统一使用单调毫秒。configured 指 SSID 非空，online 指已经拿到 IP。
void wifi_policy_init(wifi_policy_t *p, bool configured, int64_t now, uint32_t fallback_ms);
// configure 与 link 返回 true 时由调用者发起一次主动断开，等待离开事件或两秒。
bool wifi_policy_configure(wifi_policy_t *p, bool configured, int64_t now);
// 每轮调用，没事件传 NONE，LEAVE 表示主动离开的断线原因，其余断线传 DOWN。
bool wifi_policy_link(wifi_policy_t *p, wifi_link_t event, int64_t now);
// 驱动接受连接请求后调用，开始等待 IP；若驱动直接拒绝则改调 failed。
void wifi_policy_started(wifi_policy_t *p, int64_t now);
void wifi_policy_online(wifi_policy_t *p);
// 每次尝试失败或掉线时调用一次，不因重复尝试而推迟热点。
void wifi_policy_failed(wifi_policy_t *p, int64_t now);
bool wifi_policy_ap(const wifi_policy_t *p, int64_t now);
// 退避到期、无连接进行中且不再等待主动断开时才允许连接。
bool wifi_policy_connect(const wifi_policy_t *p, int64_t now);
