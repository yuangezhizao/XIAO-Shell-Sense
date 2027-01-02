/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "boot_policy.h"

enum { DEBOUNCE_MS = 30, HOLD_MS = 5000 };

boot_action_t boot_sample(boot_policy_t *p, int64_t now, bool pressed)
{
    if (pressed != p->raw) {
        p->raw = pressed;
        p->edge = now;
    }
    if (now - p->edge < DEBOUNCE_MS)
        return BOOT_NONE;
    if (!pressed) {
        p->armed = true;
        if (!p->held)
            return BOOT_NONE;
        p->held = false;
        return p->edge - p->down >= HOLD_MS ? BOOT_LONG : BOOT_SHORT;
    }
    if (!p->armed)
        return BOOT_NONE;
    if (!p->held) {
        p->held = true;
        p->down = p->edge;
    }
    if (now - p->down < HOLD_MS)
        return BOOT_NONE;
    p->armed = p->held = false;
    return BOOT_LONG;
}
