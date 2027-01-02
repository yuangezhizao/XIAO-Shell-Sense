/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

// 只核对相机基线 JPEG 的首尾标记和 SOF0 尺寸，不验证熵编码内容。
bool jpeg_frame_matches(const uint8_t *jpeg, size_t size, unsigned width, unsigned height);
