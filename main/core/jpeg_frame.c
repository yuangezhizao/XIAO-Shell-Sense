/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "jpeg_frame.h"

static unsigned be16(const uint8_t *p)
{
    return (unsigned)p[0] << 8 | p[1];
}

bool jpeg_frame_matches(const uint8_t *jpeg, size_t size, unsigned width, unsigned height)
{
    if (!jpeg || size < 4 || be16(jpeg) != 0xffd8 || be16(jpeg + size - 2) != 0xffd9)
        return false;
    size_t end = size - 2;
    for (size_t pos = 2; end - pos >= 4;) {
        if (jpeg[pos] != 0xff)
            return false;
        // 标记前可填充任意个 FF，跳过后仍须容得下标记码和两字节段长。
        while (pos < end && jpeg[pos] == 0xff)
            ++pos;
        if (end - pos < 3 || jpeg[pos] == 0 || jpeg[pos] == 0xda)
            return false;
        unsigned marker = jpeg[pos++];
        unsigned len = be16(jpeg + pos);
        if (len < 2 || len > end - pos)
            return false;
        if (marker == 0xc0)
            return len >= 8 && be16(jpeg + pos + 3) == height && be16(jpeg + pos + 5) == width;
        pos += len;
    }
    return false;
}
