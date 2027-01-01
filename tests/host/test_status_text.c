/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "status_text.h"
#include <assert.h>
#include <string.h>

int main(void)
{
    status_lines_t lines;
    status_values_t s = {
        .state = "SCAN", .address = "192.168.1.42", .mqtt = true, .sd = true,
        .free_bytes = 12450000000ULL, .today = 12, .last = "15:07"
    };
    status_text(&lines, &s);
    assert(!strcmp(lines.row[0], "ShellSense SCAN"));
    assert(!strcmp(lines.row[1], "192.168.1.42"));
    assert(!strcmp(lines.row[2], "MQTT:OK SD:12.4G"));
    assert(!strcmp(lines.row[3], "TODAY: 12 15:07"));
    s.mqtt = false;
    status_text(&lines, &s);
    assert(!strcmp(lines.row[2], "MQTT:OFFSD:12.4G"));
    s = (status_values_t){.state = "AP", .address = "XIAO-Shell-Sense-123456"};
    status_text(&lines, &s);
    assert(!strcmp(lines.row[0], "ShellSense AP"));
    assert(!strcmp(lines.row[1], "XIAO-Shell-Sense"));
    assert(!strcmp(lines.row[2], "MQTT:OFF RAM"));
    assert(!strcmp(lines.row[3], "TODAY: 0 --:--"));
    s.address = "\x01\xff\nxyz";
    s.last = s.state = "123456789abcdefghijk";
    s.today = UINT32_MAX;
    s.sd = true;
    s.free_bytes = UINT64_MAX;
    status_text(&lines, &s);
    assert(!strcmp(lines.row[1], "???xyz"));
    for (size_t i = 0; i < 4; ++i) {
        assert(memchr(lines.row[i], 0, 17));
        for (const char *p = lines.row[i]; *p; ++p)
            assert(*p >= ' ' && *p <= '~');
    }
}
