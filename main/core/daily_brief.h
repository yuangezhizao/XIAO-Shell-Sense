/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    const char *device_name;
    uint32_t captures;
    const char *first_active, *last_active;  // 本地时间文本，未知传 NULL 或空串
    uint32_t recorded_seconds;
} daily_stats_t;

typedef enum {
    BRIEF_COMPLETE, BRIEF_INCOMPLETE, BRIEF_TRUNCATED,
    BRIEF_INVALID, BRIEF_BAD_JSON, BRIEF_MISSING, BRIEF_WRONG_TYPE
} brief_status_t;

// 只生成请求体，不接触认证信息。容量均按字节计，含输出结尾的 NUL。
bool daily_brief_request(const daily_stats_t *stats, char *out, size_t capacity);
// 仅用于非流式响应。length 不含 NUL，输入无需以 NUL 结尾。
// INCOMPLETE 保留已有文本；TRUNCATED 保留能放下的完整 UTF-8 前缀。仅 COMPLETE 可当作完整简报。
brief_status_t daily_brief_parse(const char *body, size_t length, char *text, size_t text_capacity,
                                 char *reason, size_t reason_capacity);
