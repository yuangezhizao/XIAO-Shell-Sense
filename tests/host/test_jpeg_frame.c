/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "jpeg_frame.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    uint8_t vga[] = {
        0xff,0xd8, 0xff,0xe0,0,4,0xff,0xc0,
        0xff,0xc0,0,17,8,1,224,2,128,3,1,34,0,2,17,1,3,17,1,
        0xff,0xd9
    };
    assert(jpeg_frame_matches(vga, sizeof vga, 640, 480));
    assert(!jpeg_frame_matches(vga, sizeof vga, 1024, 768));
    assert(!jpeg_frame_matches(NULL, sizeof vga, 640, 480));
    vga[1] = 0xd9;
    assert(!jpeg_frame_matches(vga, sizeof vga, 640, 480));
    vga[1] = 0xd8;
    vga[14] = 225; // 640×481
    assert(!jpeg_frame_matches(vga, sizeof vga, 640, 480));
    vga[14] = 224;
    vga[16] = 129; // 641×480
    assert(!jpeg_frame_matches(vga, sizeof vga, 640, 480));
    vga[16] = 128;
    vga[sizeof vga - 1] = 0xd8;
    assert(!jpeg_frame_matches(vga, sizeof vga, 640, 480));
    vga[sizeof vga - 1] = 0xd9;

    const uint8_t padded[] = {
        0xff,0xd8, 0xff,0xff,0xe0,0,4,0xff,0xc0,
        0xff,0xff,0xff,0xc0,0,17,8,1,224,2,128,3,1,34,0,2,17,1,3,17,1,
        0xff,0xd9
    };
    assert(jpeg_frame_matches(padded, sizeof padded, 640, 480));
    const uint8_t only_fill[] = {0xff,0xd8, 0xff,0xff,0xff,0xff, 0xff,0xd9};
    const uint8_t short_len[] = {0xff,0xd8, 0xff,0xff,0xc0,0, 0xff,0xd9};
    assert(!jpeg_frame_matches(only_fill, sizeof only_fill, 640, 480));
    assert(!jpeg_frame_matches(short_len, sizeof short_len, 640, 480));
    for (size_t n = 0; n < sizeof vga; ++n)
        assert(!jpeg_frame_matches(vga, n, 640, 480));
    vga[5] = 1;
    assert(!jpeg_frame_matches(vga, sizeof vga, 640, 480));
    vga[5] = 255;
    assert(!jpeg_frame_matches(vga, sizeof vga, 640, 480));
    vga[5] = 4;
    vga[3] = 0xda;
    assert(!jpeg_frame_matches(vga, sizeof vga, 640, 480));
    vga[3] = 0xe0;
    vga[11] = 6;
    assert(!jpeg_frame_matches(vga, sizeof vga, 640, 480));

    // 给已有的 FFmpeg 完整帧在 SOI 后插入两个 FF，余下码流不变。
    uint8_t frame[4096] = {0xff, 0xd8};
    FILE *f = fopen("frame.jpg", "rb");
    assert(f);
    size_t n = fread(frame + 2, 1, sizeof frame - 2, f);
    assert(!fclose(f) && jpeg_frame_matches(frame + 2, n, 64, 48));
    frame[3] = 0xff;
    assert(jpeg_frame_matches(frame, n + 2, 64, 48));
}
