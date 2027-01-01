/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "avi_writer.h"

#include <limits.h>
#include <string.h>

enum { HEADER_SIZE = 224, MOVI = HEADER_SIZE - 4 };

static void le16(uint8_t *p, uint16_t value)
{
    p[0] = value;
    p[1] = value >> 8;
}

static void le32(uint8_t *p, uint32_t value)
{
    le16(p, value);
    le16(p + 2, value >> 16);
}

static bool write_bytes(FILE *f, const void *data, size_t size)
{
    return fwrite(data, 1, size, f) == size && !ferror(f);
}

static bool header(avi_writer_t *w, uint32_t file_size, uint32_t ms)
{
    // 按磁盘布局编码，避免宿主机与单片机的结构体填充、字节序差异。
    uint8_t b[HEADER_SIZE] = {0};
    memcpy(b, "RIFF", 4);
    le32(b + 4, file_size - 8);
    memcpy(b + 8, "AVI LIST", 8);
    le32(b + 16, 192);
    memcpy(b + 20, "hdrlavih", 8);
    le32(b + 28, 56);
    if (w->count)
        le32(b + 32, ((uint64_t)ms * 1000 + w->count / 2) / w->count);
    le32(b + 44, 0x10);  // AVIF_HASINDEX
    le32(b + 48, w->count);
    le32(b + 56, 1);
    le32(b + 60, w->largest);
    le32(b + 64, w->width);
    le32(b + 68, w->height);

    memcpy(b + 88, "LIST", 4);
    le32(b + 92, 116);
    memcpy(b + 96, "strlstrh", 8);
    le32(b + 104, 56);
    memcpy(b + 108, "vidsMJPG", 8);
    // 用有理数表示实际帧率，不将非整数帧率舍入。
    le32(b + 128, ms);
    le32(b + 132, w->count * 1000);
    le32(b + 140, w->count);
    le32(b + 144, w->largest);
    le32(b + 148, UINT32_MAX);
    le16(b + 160, w->width);
    le16(b + 162, w->height);

    memcpy(b + 164, "strf", 4);
    le32(b + 168, 40);
    le32(b + 172, 40);
    le32(b + 176, w->width);
    le32(b + 180, w->height);
    le16(b + 184, 1);
    le16(b + 186, 24);
    memcpy(b + 188, "MJPG", 4);
    le32(b + 192, (uint32_t)w->width * w->height * 3);
    memcpy(b + 212, "LIST", 4);
    le32(b + 216, w->end - MOVI);
    memcpy(b + MOVI, "movi", 4);
    return write_bytes(w->file, b, sizeof b);
}

avi_status_t avi_begin(avi_writer_t *w, FILE *file, uint16_t width, uint16_t height)
{
    if (!w || !file || !width || !height || width > INT16_MAX || height > INT16_MAX)
        return AVI_INVALID;
    // 短写必须在提交索引项之前可见，不能延迟到下一帧或关闭文件时。
    if (setvbuf(file, NULL, _IONBF, 0) != 0)
        return AVI_IO_ERROR;
    *w = (avi_writer_t){.file = file, .width = width, .height = height, .end = HEADER_SIZE};
    if (!header(w, HEADER_SIZE, 0)) {
        w->file = NULL;
        return AVI_IO_ERROR;
    }
    return AVI_OK;
}

avi_status_t avi_append(avi_writer_t *w, const uint8_t *jpeg, size_t size)
{
    if (!w || !w->file || !jpeg || size < 2 || jpeg[0] != 0xff || jpeg[1] != 0xd8)
        return AVI_INVALID;
    if (w->failed)
        return AVI_IO_ERROR;
    if (w->count == AVI_MAX_FRAMES ||
        size > INT32_MAX || (uint64_t)w->end + size + 9 + 8 + 16 * AVI_MAX_FRAMES > INT32_MAX)
        return AVI_LIMIT;

    uint8_t chunk[8] = "00dc";
    le32(chunk + 4, size);
    if (!write_bytes(w->file, chunk, sizeof chunk) || !write_bytes(w->file, jpeg, size) ||
        ((size & 1) && !write_bytes(w->file, "\0", 1))) {
        w->failed = true;
        return AVI_IO_ERROR;
    }
    w->sizes[w->count++] = size;
    w->end += 8 + size + (size & 1);
    if (w->largest < size)
        w->largest = size;
    return AVI_OK;
}

static bool finalize(avi_writer_t *w, uint32_t ms)
{
    FILE *f = w->file;
    uint32_t total = w->end + 8 + 16 * w->count;
    long physical_end = 0;
    if (w->failed) {
        clearerr(f);
        if (fseek(f, 0, SEEK_END) || (physical_end = ftell(f)) < 0 ||
            fseek(f, w->end, SEEK_SET))
            return false;
    }

    uint8_t index[8] = "idx1";
    le32(index + 4, 16 * w->count);
    if (!write_bytes(f, index, sizeof index))
        return false;
    uint32_t offset = 4;  // idx1 相对 movi 标识，不相对第一帧。
    for (uint32_t i = 0; i < w->count; i++) {
        uint8_t entry[16] = "00dc";
        le32(entry + 4, 0x10);
        le32(entry + 8, offset);
        le32(entry + 12, w->sizes[i]);
        if (!write_bytes(f, entry, sizeof entry))
            return false;
        offset += 8 + w->sizes[i] + (w->sizes[i] & 1);
    }

    // 标准 C 没有截短文件接口。用 RIFF 填充块收纳索引覆盖后剩余的半帧，避免被误解析。
    if ((uint32_t)physical_end > total) {
        uint8_t junk[8] = "JUNK";
        uint32_t padded = (physical_end + 1u) & ~1u;
        if (padded < total + 8)
            padded = total + 8;
        le32(junk + 4, padded - total - 8);
        if (!write_bytes(f, junk, sizeof junk))
            return false;
        if (padded > total + 8 && padded > (uint32_t)physical_end &&
            (fseek(f, physical_end, SEEK_SET) || !write_bytes(f, "\0", 1)))
            return false;
        total = padded;
    }
    return !fseek(f, 0, SEEK_SET) && header(w, total, ms);
}

avi_status_t avi_finish(avi_writer_t *w, uint32_t duration_ms)
{
    if (!w || !w->file)
        return AVI_INVALID;
    avi_status_t status = AVI_OK;
    if (!w->count)
        status = AVI_EMPTY;
    else if (!duration_ms || duration_ms > UINT32_MAX / 1000)
        status = AVI_INVALID;
    else if (!finalize(w, duration_ms))
        status = AVI_IO_ERROR;

    if (fflush(w->file) != 0 || ferror(w->file))
        status = AVI_IO_ERROR;
    if (fclose(w->file) != 0)
        status = AVI_IO_ERROR;
    w->file = NULL;
    return status;
}
