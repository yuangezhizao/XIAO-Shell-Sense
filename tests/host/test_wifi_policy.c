/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "wifi_policy.h"
#include <assert.h>

static void switching(void)
{
    wifi_policy_t p;
    wifi_policy_init(&p, true, 0, 60000);
    wifi_policy_online(&p);
    assert(wifi_policy_configure(&p, true, 1000));
    assert(!wifi_policy_connect(&p, 1000));
    assert(!wifi_policy_connect(&p, 2999));
    assert(wifi_policy_connect(&p, 3000));
    wifi_policy_started(&p, 3000);
    // 两秒后才到的主动离开，以及旧连接的延迟失址，都不能中断新尝试。
    assert(!wifi_policy_link(&p, WIFI_LINK_LEAVE, 3100));
    assert(!wifi_policy_link(&p, WIFI_LINK_LOST_IP, 3300));
    assert(!wifi_policy_connect(&p, 4500));
    assert(!wifi_policy_link(&p, WIFI_LINK_DOWN, 5500));
    assert(!wifi_policy_connect(&p, 6499) && wifi_policy_connect(&p, 6500));

    wifi_policy_started(&p, 6500);
    assert(wifi_policy_configure(&p, true, 6700));
    assert(!wifi_policy_configure(&p, true, 6800));
    assert(!wifi_policy_link(&p, WIFI_LINK_GOT_IP, 6900) && !p.online);
    assert(!wifi_policy_connect(&p, 6900));
    assert(!wifi_policy_link(&p, WIFI_LINK_LEAVE, 7000));
    assert(wifi_policy_connect(&p, 7000));
    wifi_policy_started(&p, 7000);
    assert(!wifi_policy_link(&p, WIFI_LINK_GOT_IP, 7100) && p.online);
    assert(wifi_policy_link(&p, WIFI_LINK_LOST_IP, 7200));
    assert(!wifi_policy_link(&p, WIFI_LINK_DOWN, 7400));
    assert(!wifi_policy_connect(&p, 8199) && wifi_policy_connect(&p, 8200));
    wifi_policy_started(&p, 8200);
    assert(!wifi_policy_link(&p, WIFI_LINK_NONE, 38199));
    assert(wifi_policy_link(&p, WIFI_LINK_NONE, 38200));
    assert(!wifi_policy_connect(&p, 40199) && wifi_policy_connect(&p, 40200));
}

int main(void)
{
    switching();
    wifi_policy_t p;
    wifi_policy_init(&p, false, 1000, 60000);
    assert(wifi_policy_ap(&p, 1000) && !wifi_policy_connect(&p, 500000));
    wifi_policy_init(&p, true, 1000, 60000);
    assert(!wifi_policy_ap(&p, 60999) && wifi_policy_ap(&p, 61000));
    assert(wifi_policy_connect(&p, 1000));
    int delays[] = {1, 2, 4, 8, 16, 30, 30};
    int64_t now = 1000;
    for (int i = 0; i < 7; ++i) {
        wifi_policy_failed(&p, now);
        now += delays[i] * 1000;
        assert(!wifi_policy_connect(&p, now - 1) && wifi_policy_connect(&p, now));
    }
    assert(wifi_policy_ap(&p, now));
    wifi_policy_online(&p);
    assert(!wifi_policy_ap(&p, now) && !wifi_policy_connect(&p, now));
    wifi_policy_failed(&p, now);
    assert(!wifi_policy_connect(&p, now + 999) && wifi_policy_connect(&p, now + 1000));
    assert(!wifi_policy_ap(&p, now + 59999) && wifi_policy_ap(&p, now + 60000));
    // 配网热点已经有人在用，改填另一组凭据后不能提前关热点。
    wifi_policy_configure(&p, true, now + 61000);
    assert(wifi_policy_ap(&p, now + 61000) && wifi_policy_connect(&p, now + 61000));
    wifi_policy_online(&p);
    wifi_policy_configure(&p, false, now + 62000);
    assert(wifi_policy_ap(&p, now + 62000) && !wifi_policy_connect(&p, now + 62000));
    assert(!wifi_policy_link(&p, WIFI_LINK_LEAVE, now + 62250));
    wifi_policy_configure(&p, true, now + 63000);
    assert(wifi_policy_ap(&p, now + 63000) && wifi_policy_connect(&p, now + 63000));
}
