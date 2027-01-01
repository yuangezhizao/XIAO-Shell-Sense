/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#define STORAGE_PATH_SIZE 40

// date 非零时为本地 YYYYMMDD、time 为 HHMMSS；否则 boot 为正启动号、time 为开机秒数。
typedef struct {
    uint32_t date, boot, time;
} storage_stamp_t;

// 均可重入。序号 0 无后缀，1..999 用于同秒重名。输出为以归档根为基准的相对路径。
bool storage_path(char out[STORAGE_PATH_SIZE], storage_stamp_t stamp, bool clip, unsigned seq);
bool storage_dir_valid(const char *dir);
bool storage_path_valid(const char *relative);
// 两个路径均须已通过校验。同秒同序号时先照片后录像。
bool storage_older(const char *a, const char *b);
// 剩余空间低于返回值时清理：取 limit_bytes 与总容量 10% 中的较小值。
uint64_t storage_threshold(uint64_t total_bytes, uint64_t limit_bytes);
