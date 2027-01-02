/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define AVI_MAX_FRAMES 256

typedef enum {
    AVI_OK, AVI_INVALID, AVI_LIMIT, AVI_IO_ERROR, AVI_EMPTY
} avi_status_t;

typedef struct {
    FILE *file;
    uint16_t width, height;
    uint32_t count, end, largest;
    uint32_t sizes[AVI_MAX_FRAMES];
    bool failed;
} avi_writer_t;

// file 必须是刚以 wb 打开的、可定位的空文件。成功后由 writer 接管，失败由调用者关闭并删除。
avi_status_t avi_begin(avi_writer_t *w, FILE *file, uint16_t width, uint16_t height);
// 不保留 JPEG 指针。AVI_LIMIT 或 AVI_IO_ERROR 后停止追加，仍须调用 avi_finish。
avi_status_t avi_append(avi_writer_t *w, const uint8_t *jpeg, size_t size);
// 传入已录片段的实际毫秒数。无论结果均关闭文件；非 AVI_OK 时由调用者删除。
avi_status_t avi_finish(avi_writer_t *w, uint32_t duration_ms);
