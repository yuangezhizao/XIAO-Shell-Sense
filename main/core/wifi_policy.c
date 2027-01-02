/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "wifi_policy.h"

void wifi_policy_init(wifi_policy_t *p, bool configured, int64_t now, uint32_t fallback_ms)
{
    *p = (wifi_policy_t){
        .configured = configured, .fallback_ms = fallback_ms, .retry_ms = 1000,
        .retry_at = now, .fallback_at = configured ? now + fallback_ms : now,
    };
}

bool wifi_policy_configure(wifi_policy_t *p, bool configured, int64_t now)
{
    bool disconnect = p->online || p->connecting_until;
    int64_t wait = disconnect ? now + 2000 : p->disconnect_until;
    int64_t previous = p->fallback_at;
    bool offline = !p->online;
    wifi_policy_init(p, configured, now, p->fallback_ms);
    if (offline && configured)
        p->fallback_at = previous;
    p->disconnect_until = wait;
    return disconnect;
}

void wifi_policy_started(wifi_policy_t *p, int64_t now)
{
    p->connecting_until = now + 30000;
}

bool wifi_policy_link(wifi_policy_t *p, wifi_link_t event, int64_t now)
{
    bool active = p->online || p->connecting_until;
    if (event == WIFI_LINK_DOWN || event == WIFI_LINK_LEAVE) {
        // 等待超时后新连接可能已在扫描，此时迟到的主动离开仍属于上一轮。
        bool old = p->disconnect_until && event == WIFI_LINK_LEAVE;
        p->disconnect_until = 0;
        if (active && !old)
            wifi_policy_failed(p, now);
    } else if (event == WIFI_LINK_GOT_IP && active) {
        wifi_policy_online(p);
    } else if ((event == WIFI_LINK_LOST_IP && p->online) ||
               (p->connecting_until && now >= p->connecting_until)) {
        // LOST_IP 是延迟通知，不是正在连接的失败信号。
        wifi_policy_failed(p, now);
        p->disconnect_until = now + 2000;
        return true;
    }
    return false;
}

void wifi_policy_online(wifi_policy_t *p)
{
    p->online = true;
    p->connecting_until = p->disconnect_until = 0;
    p->retry_ms = 1000;
}

void wifi_policy_failed(wifi_policy_t *p, int64_t now)
{
    if (p->online)
        p->fallback_at = now + p->fallback_ms;
    p->online = false;
    p->connecting_until = 0;
    p->retry_at = now + p->retry_ms;
    p->retry_ms = p->retry_ms >= 15000 ? 30000 : 2 * p->retry_ms;
}

bool wifi_policy_ap(const wifi_policy_t *p, int64_t now)
{
    return !p->online && now >= p->fallback_at;
}

bool wifi_policy_connect(const wifi_policy_t *p, int64_t now)
{
    return p->configured && !p->online && !p->connecting_until &&
           now >= p->disconnect_until && now >= p->retry_at;
}
