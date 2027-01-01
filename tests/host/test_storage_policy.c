/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "storage_policy.h"
#include <assert.h>
#include <string.h>

static void paths(void)
{
    char path[STORAGE_PATH_SIZE];
    storage_stamp_t t = {.date = 20240229, .time = 10203};
    assert(storage_path(path, t, false, 0));
    assert(!strcmp(path, "20240229/010203_snap.jpg"));
    assert(storage_path_valid(path));
    assert(storage_path(path, t, true, 9));
    assert(!strcmp(path, "20240229/010203_009_clip.avi"));
    assert(storage_path_valid(path));
    assert(!storage_path(path, t, true, 1000));
    t.date = 21000229;
    assert(!storage_path(path, t, true, 1));
    t = (storage_stamp_t){.boot = 4, .time = 86400};
    assert(storage_path(path, t, true, 0));
    assert(!strcmp(path, "boot_4/0000086400_clip.avi"));
    assert(storage_path_valid(path));
    t.boot = t.time = UINT32_MAX;
    assert(storage_path(path, t, false, 999));
    assert(!strcmp(path, "boot_4294967295/4294967295_999_snap.jpg"));
    assert(storage_path_valid(path));
    assert(!storage_path(path, (storage_stamp_t){0}, false, 0));
    assert(storage_dir_valid("boot_1") && storage_dir_valid("20000229"));
    assert(!storage_dir_valid("boot_01") && !storage_dir_valid("20010229"));
}

static void reject(void)
{
    const char *bad[] = {
        NULL, "", "../20270304/120000_snap.jpg", "/20270304/120000_snap.jpg",
        "20270304//120000_snap.jpg", "20270304\\120000_snap.jpg",
        "20270304/120000_snap.jpg/..", "20270304/120000_snap.jpg\n",
        "20270304/1200\t0_snap.jpg", "20270304/120000_snap.jpg.tmp",
        "20270304/120000_clip.jpg", "20270304/120000_SNAP.JPG",
        "20270304/120000_000_snap.jpg", "20270304/120000_1_snap.jpg",
        "20270304/240000_snap.jpg", "20270304/126000_clip.avi",
        "20270304/120060_snap.jpg", "20270431/010203_snap.jpg",
        "20270001/000000_clip.avi", "20271301/000000_clip.avi",
        "boot_0/0000000001_snap.jpg", "boot_-1/0000000001_snap.jpg",
        "boot_4294967296/0000000001_snap.jpg", "boot_1/4294967296_snap.jpg",
        "boot_1/000001_snap.jpg", "boot_1/00000000000_snap.jpg",
        "boot_1111111111111111111111111111111111/0000000000_001_clip.avi",
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        assert(!storage_path_valid(bad[i]));
}

int main(void)
{
    paths();
    reject();
    assert(storage_threshold(0, 100000000) == 0);
    assert(storage_threshold(999999999, 100000000) == 99999999);
    assert(storage_threshold(UINT64_MAX, 100000000) == 100000000);
    const char *sorted[] = {
        "boot_2/0000000009_snap.jpg", "boot_2/0000000010_clip.avi",
        "boot_10/0000000000_snap.jpg", "20261231/235959_snap.jpg",
        "20270101/000000_snap.jpg", "20270101/000000_clip.avi",
        "20270101/000000_001_snap.jpg", "20270101/000000_010_clip.avi"
    };
    for (size_t i = 0; i < sizeof sorted / sizeof *sorted; ++i)
        for (size_t j = 0; j < sizeof sorted / sizeof *sorted; ++j)
            assert(storage_older(sorted[i], sorted[j]) == (i < j));
}
