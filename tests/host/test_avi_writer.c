/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define _POSIX_C_SOURCE 200809L
#include "avi_writer.h"
#include <assert.h>
#include <signal.h>
#include <stdbool.h>
#include <string.h>
#include <sys/resource.h>

static uint8_t jpeg[4096];
static size_t length;
static bool fail_flush, fail_close;

int __real_fflush(FILE *);
int __real_fclose(FILE *);

int __wrap_fflush(FILE *f)
{
    int rc = __real_fflush(f);
    return fail_flush ? EOF : rc;
}

int __wrap_fclose(FILE *f)
{
    int rc = __real_fclose(f);
    return fail_close ? EOF : rc;
}

static uint32_t le32(const uint8_t *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static avi_writer_t start(const char *path)
{
    avi_writer_t w;
    FILE *f = fopen(path, "wb");
    assert(f && avi_begin(&w, f, 64, 48) == AVI_OK);
    return w;
}

static void structure(void)
{
    avi_writer_t w = start("normal.avi");
    assert(avi_append(&w, NULL, 0) == AVI_INVALID);
    assert(avi_append(&w, jpeg, 1) == AVI_INVALID);
    assert(avi_append(&w, jpeg + 1, length - 1) == AVI_INVALID);
    for (int i = 0; i < 5; i++)
        assert(avi_append(&w, jpeg, length + i % 2) == AVI_OK);
    assert(avi_finish(&w, 1234) == AVI_OK);
    uint8_t b[32768];
    FILE *f = fopen("normal.avi", "rb");
    assert(f);
    size_t n = fread(b, 1, sizeof b, f);
    assert(fclose(f) == 0 && n >= 224 + 88);
    assert(!memcmp(b, "RIFF", 4) && le32(b + 4) == n - 8);
    assert(!memcmp(b + 8, "AVI LIST", 8) && !memcmp(b + 20, "hdrlavih", 8));
    assert(le32(b + 32) == 246800 && le32(b + 48) == 5);
    assert(!memcmp(b + 96, "strlstrh", 8) && !memcmp(b + 108, "vidsMJPG", 8));
    assert(!memcmp(b + 164, "strf", 4) && !memcmp(b + 188, "MJPG", 4));
    assert(!memcmp(b + 220, "movi", 4));
    size_t idx = n - 88;
    assert(le32(b + 216) == idx - 220 && !memcmp(b + idx, "idx1", 4));
    assert(le32(b + idx + 4) == 80);
    size_t pos = 224;
    for (int i = 0; i < 5; i++) {
        size_t size = length + i % 2;
        const uint8_t *entry = b + idx + 8 + 16 * i;
        assert(!memcmp(entry, "00dc", 4) && le32(entry + 4) == 16);
        assert(le32(entry + 8) == pos - 220 && le32(entry + 12) == size);
        assert(!memcmp(b + pos, "00dc", 4) && le32(b + pos + 4) == size);
        assert(!memcmp(b + pos + 8, jpeg, size));
        pos += 8 + size + (size & 1);
    }
    assert(pos == idx);
}

static void invalid_dimensions_and_duration(void)
{
    const uint16_t dimensions[][2] = {{0, 48}, {64, 0}, {32768, 48}, {64, 32768}};
    for (size_t i = 0; i < sizeof dimensions / sizeof dimensions[0]; i++) {
        avi_writer_t w;
        FILE *f = tmpfile();
        assert(f);
        assert(avi_begin(&w, f, dimensions[i][0], dimensions[i][1]) == AVI_INVALID);
        assert(fclose(f) == 0);
    }

    const uint32_t invalid[] = {0, UINT32_MAX / 1000 + 1};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; i++) {
        avi_writer_t w = start("invalid.avi");
        assert(avi_append(&w, jpeg, length) == AVI_OK);
        assert(avi_finish(&w, invalid[i]) == AVI_INVALID);
    }
}

static void limits(void)
{
    avi_writer_t w = start("empty.avi");
    assert(avi_finish(&w, 500) == AVI_EMPTY);
    w = start("limit.avi");
    assert(AVI_MAX_FRAMES > 240);
    for (int i = 0; i < AVI_MAX_FRAMES; i++)
        assert(avi_append(&w, jpeg, length) == AVI_OK);
    assert(avi_append(&w, jpeg, length) == AVI_LIMIT);
    assert(avi_finish(&w, 30000) == AVI_OK);
}

static void disk_full(int allowance, bool recover)
{
    avi_writer_t w = start(recover ? "saved.avi" : "failed.avi");
    assert(avi_append(&w, jpeg, length) == AVI_OK);
    struct rlimit old;
    assert(getrlimit(RLIMIT_FSIZE, &old) == 0);
    struct rlimit cap = old;
    long end = ftell(w.file);
    assert(end > 0);
    cap.rlim_cur = end + allowance;
    assert(setrlimit(RLIMIT_FSIZE, &cap) == 0);
    assert(avi_append(&w, jpeg, length) == AVI_IO_ERROR);
    if (allowance % 2)
        assert(setrlimit(RLIMIT_FSIZE, &old) == 0);
    assert(avi_finish(&w, 200) == (recover ? AVI_OK : AVI_IO_ERROR));
    assert(setrlimit(RLIMIT_FSIZE, &old) == 0);
    if (recover) {
        FILE *f = fopen("saved.avi", "rb");
        uint8_t header[8];
        assert(f && fread(header, 1, 8, f) == 8 && fseek(f, 0, SEEK_END) == 0);
        assert(ftell(f) == (long)le32(header + 4) + 8);
        assert(fclose(f) == 0);
    }
}

static void final_errors(void)
{
    for (int i = 0; i < 2; i++) {
        avi_writer_t w = start("failed.avi");
        assert(avi_append(&w, jpeg, length) == AVI_OK);
        fail_flush = i == 0;
        fail_close = i == 1;
        assert(avi_finish(&w, 200) == AVI_IO_ERROR);
        fail_flush = fail_close = false;
    }
}

int main(void)
{
    assert(signal(SIGXFSZ, SIG_IGN) != SIG_ERR);
    FILE *f = fopen("frame.jpg", "rb");
    assert(f);
    length = fread(jpeg, 1, sizeof jpeg, f);
    assert(length > 128 && length < sizeof jpeg && fclose(f) == 0);
    structure();
    invalid_dimensions_and_duration();
    limits();
    disk_full(129, true);
    disk_full(128, true);
    disk_full(12, false);
    final_errors();
}
