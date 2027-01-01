/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "storage_policy.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

uint64_t storage_threshold(uint64_t total_bytes, uint64_t limit_bytes)
{
    uint64_t tenth = total_bytes / 10;
    return tenth < limit_bytes ? tenth : limit_bytes;
}

static bool valid_date(uint32_t date)
{
    static const unsigned days[] = {0,31,28,31,30,31,30,31,31,30,31,30,31};
    unsigned y = date / 10000, m = date / 100 % 100, d = date % 100;
    bool leap = y % 4 == 0 && (y % 100 != 0 || y % 400 == 0);
    return y >= 1970 && y <= 9999 && m >= 1 && m <= 12 &&
           d >= 1 && d <= days[m] + (m == 2 && leap);
}

static bool valid_time(uint32_t time)
{
    return time / 10000 < 24 && time / 100 % 100 < 60 && time % 100 < 60;
}

bool storage_path(char out[STORAGE_PATH_SIZE], storage_stamp_t s, bool clip, unsigned seq)
{
    if (!out || seq > 999 || (s.date ? !valid_date(s.date) || !valid_time(s.time) : !s.boot))
        return false;
    char suffix[5] = "";
    if (seq)
        snprintf(suffix, sizeof suffix, "_%03u", seq);
    const char *ext = clip ? "_clip.avi" : "_snap.jpg";
    int n = snprintf(out, STORAGE_PATH_SIZE, s.date ? "%08" PRIu32 "/%06" PRIu32 "%s%s"
                                                  : "boot_%" PRIu32 "/%010" PRIu32 "%s%s",
                     s.date ? s.date : s.boot, s.time, suffix, ext);
    return n > 0 && n < STORAGE_PATH_SIZE;
}

static bool digits(const char *s, size_t count, uint32_t *out)
{
    uint64_t n = 0;
    if (!count || count > 10)
        return false;
    for (size_t i = 0; i < count; ++i) {
        if (s[i] < '0' || s[i] > '9')
            return false;
        n = n * 10 + (s[i] - '0');
    }
    *out = (uint32_t)n;
    return n <= UINT32_MAX;
}

static bool directory(const char *s, size_t len, storage_stamp_t *stamp)
{
    if (len > 5 && !memcmp(s, "boot_", 5))
        return s[5] != '0' && digits(s + 5, len - 5, &stamp->boot);
    return len == 8 && digits(s, len, &stamp->date) && valid_date(stamp->date);
}

bool storage_dir_valid(const char *dir)
{
    storage_stamp_t s = {0};
    return dir && directory(dir, strlen(dir), &s);
}

typedef struct {
    storage_stamp_t stamp;
    uint32_t seq;
    bool clip;
} record_t;

static bool parse(const char *path, record_t *r)
{
    if (!path || strlen(path) >= STORAGE_PATH_SIZE)
        return false;
    const char *p = strchr(path, '/');
    if (!p || !directory(path, p - path, &r->stamp))
        return false;
    ++p;
    size_t width = r->stamp.date ? 6 : 10;
    if (!digits(p, width, &r->stamp.time) || (r->stamp.date && !valid_time(r->stamp.time)))
        return false;
    p += width;
    if (*p == '_' && digits(p + 1, 3, &r->seq)) {
        if (!r->seq)
            return false;
        p += 4;
    }
    r->clip = !strcmp(p, "_clip.avi");
    return r->clip || !strcmp(p, "_snap.jpg");
}

bool storage_path_valid(const char *relative)
{
    record_t r = {0};
    return parse(relative, &r);
}

bool storage_older(const char *a, const char *b)
{
    record_t x = {0}, y = {0};
    if (!parse(a, &x) || !parse(b, &y))
        return false;
    if (x.stamp.date != y.stamp.date)
        return x.stamp.date < y.stamp.date;
    if (x.stamp.boot != y.stamp.boot)
        return x.stamp.boot < y.stamp.boot;
    if (x.stamp.time != y.stamp.time)
        return x.stamp.time < y.stamp.time;
    if (x.seq != y.seq)
        return x.seq < y.seq;
    return x.clip < y.clip;
}
