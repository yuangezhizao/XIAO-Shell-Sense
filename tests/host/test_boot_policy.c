/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "boot_policy.h"
#include <assert.h>

int main(void)
{
    boot_policy_t p = {0};
    // 软件重启时仍按住，不应再次清除或在松开时抓拍。
    assert(boot_sample(&p, 0, true) == BOOT_NONE);
    assert(boot_sample(&p, 5100, true) == BOOT_NONE);
    assert(boot_sample(&p, 5200, false) == BOOT_NONE);
    assert(boot_sample(&p, 5230, false) == BOOT_NONE);

    // 按下和松开都要消抖。
    assert(boot_sample(&p, 5300, true) == BOOT_NONE);
    assert(boot_sample(&p, 5310, false) == BOOT_NONE);
    assert(boot_sample(&p, 5350, false) == BOOT_NONE);
    assert(boot_sample(&p, 5400, true) == BOOT_NONE);
    assert(boot_sample(&p, 5430, true) == BOOT_NONE);
    assert(boot_sample(&p, 5500, false) == BOOT_NONE);
    assert(boot_sample(&p, 5520, true) == BOOT_NONE);
    assert(boot_sample(&p, 5530, false) == BOOT_NONE);
    assert(boot_sample(&p, 5560, false) == BOOT_SHORT);
    assert(boot_sample(&p, 5600, false) == BOOT_NONE);

    // 松开后等待消抖的时间不能计入按住时长。
    assert(boot_sample(&p, 6000, true) == BOOT_NONE);
    assert(boot_sample(&p, 6030, true) == BOOT_NONE);
    assert(boot_sample(&p, 10999, false) == BOOT_NONE);
    assert(boot_sample(&p, 11029, false) == BOOT_SHORT);
    assert(boot_sample(&p, 12000, true) == BOOT_NONE);
    assert(boot_sample(&p, 12030, true) == BOOT_NONE);
    assert(boot_sample(&p, 16999, true) == BOOT_NONE);
    assert(boot_sample(&p, 17000, true) == BOOT_LONG);
    assert(boot_sample(&p, 24000, true) == BOOT_NONE);
    assert(boot_sample(&p, 25000, false) == BOOT_NONE);
    assert(boot_sample(&p, 25030, false) == BOOT_NONE);

    assert(boot_sample(&p, 26000, true) == BOOT_NONE);
    assert(boot_sample(&p, 26030, true) == BOOT_NONE);
    assert(boot_sample(&p, 31000, false) == BOOT_NONE);
    assert(boot_sample(&p, 31030, false) == BOOT_LONG);
}
