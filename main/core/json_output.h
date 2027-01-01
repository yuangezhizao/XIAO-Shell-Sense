/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "cJSON.h"
#include <stdbool.h>
#include <string.h>

// cJSON_PrintPreallocated 会多要求若干字节，不能保证刚好容纳 JSON 和 NUL 时成功。
static inline bool json_output(const cJSON *root, char *out, size_t capacity)
{
    char *text = cJSON_PrintUnformatted(root);
    if (!text)
        return false;
    size_t size = strlen(text) + 1;
    if (size <= capacity)
        memcpy(out, text, size);
    cJSON_free(text);
    return size <= capacity;
}
