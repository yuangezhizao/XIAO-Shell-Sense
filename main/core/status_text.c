/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "status_text.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static void line(char out[17], const char *text)
{
    size_t i = 0;
    while (i < 16 && text[i]) {
        out[i] = text[i] >= ' ' && text[i] <= '~' ? text[i] : '?';
        ++i;
    }
    out[i] = 0;
}

void status_text(status_lines_t *out, const status_values_t *v)
{
    char buf[48];
    const char *state = v->state ? v->state : "";
    snprintf(buf, sizeof buf, "ShellSense %.5s", state);
    line(out->row[0], buf);
    line(out->row[1], v->address ? v->address : "");

    char storage[32] = "RAM";
    if (v->sd) {
        uint64_t tenths = v->free_bytes / 100000000;
        snprintf(storage, sizeof storage, "SD:%" PRIu64 ".%uG", tenths / 10, (unsigned)(tenths % 10));
    }
    const char *mqtt = v->mqtt ? "MQTT:OK" : "MQTT:OFF";
    snprintf(buf, sizeof buf, "%s%s%s", mqtt, strlen(mqtt) + strlen(storage) < 16 ? " " : "", storage);
    line(out->row[2], buf);
    snprintf(buf, sizeof buf, "TODAY: %" PRIu32 " %.5s", v->today, v->last ? v->last : "--:--");
    line(out->row[3], buf);
}
