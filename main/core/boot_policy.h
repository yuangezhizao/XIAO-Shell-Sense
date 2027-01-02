/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum { BOOT_NONE, BOOT_SHORT, BOOT_LONG } boot_action_t;

typedef struct {
    int64_t edge, down;
    bool raw, armed, held;
} boot_policy_t;

// 状态由调用者清零并独占。按单调毫秒定期采样；启动后须先稳定松开才接受按键。
// 连续稳定 30 ms 确认边沿；按住 5 秒返回一次长按，否则在松开时返回一次短按。
boot_action_t boot_sample(boot_policy_t *p, int64_t now, bool pressed);
