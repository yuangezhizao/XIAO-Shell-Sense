/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    const char *state, *address, *last;  // 状态最多 5 个字符；最近触发为 HH:MM，未校时传 NULL
    bool mqtt, sd;
    uint64_t free_bytes;
    uint32_t today;
} status_values_t;

typedef struct {
    char row[4][17];
} status_lines_t;

// 可重入；输入字符串只在调用期间借用，超出可打印 ASCII 范围的字节替换为 '?'。
void status_text(status_lines_t *out, const status_values_t *values);
