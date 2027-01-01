/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "sd_storage.h"
#include "esp_vfs_fat.h"
#include "freertos/task.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define ROOT SD_STORAGE_ROOT
#define SNAP ROOT "/XIAO-Shell-Sense_snap.part"
#define CLIP ROOT "/XIAO-Shell-Sense_clip.part"
#define OLD ROOT "/boot_2/0000000001_snap.jpg"
#define NEXT ROOT "/boot_2/0000000002_clip.avi"
#define LATER ROOT "/boot_10/0000000000_snap.jpg"
#define DATE ROOT "/20270101/000000_snap.jpg"

TaskHandle_t fake_task = (void *)1;
static uint64_t space = 200000000;
static bool fail_capacity;
static const char *fault;
static int fault_code, temp_fd;
static unsigned attempts, deleted;
static const char *const *expected_order;
static uint8_t image[] = {0xff, 0xd8, 0, 0xff, 0xd9};

esp_err_t esp_vfs_fat_info(const char *path, uint64_t *total, uint64_t *available)
{
    (void)path;
    *total = 1000000000;
    *available = space;
    return fail_capacity ? ESP_FAIL : ESP_OK;
}

int __wrap_rename(const char *from, const char *to)
{
    // Linux 的普通 rename 会覆盖已有文件，FatFs 不会。
    return renameat2(AT_FDCWD, from, AT_FDCWD, to, RENAME_NOREPLACE);
}

FILE *__real_fdopen(int fd, const char *mode);
FILE *__wrap_fdopen(int fd, const char *mode)
{
    temp_fd = fd;
    return __real_fdopen(fd, mode);
}

int __real_unlink(const char *path);
int __wrap_unlink(const char *path)
{
    if (expected_order)
        assert(expected_order[attempts] && !strcmp(path, expected_order[attempts]));
    ++attempts;
    if (fault && !strcmp(path, fault)) {
        if (fault_code == ENOENT)
            assert(!__real_unlink(path));
        errno = fault_code;
        return -1;
    }
    // Linux 由父目录权限控制删除，模拟 FAT 文件的只读属性。
    struct stat st;
    if (!stat(path, &st) && !(st.st_mode & S_IWUSR)) {
        errno = EACCES;
        return -1;
    }
    int rc = __real_unlink(path);
    if (!rc) {
        ++deleted;
        space += 1000000;
    }
    return rc;
}

static void touch(const char *path)
{
    FILE *f = fopen(path, "wb");
    assert(f && !fclose(f));
}

static bool exists(const char *path)
{
    return !access(path, F_OK);
}

static bool online(void)
{
    sd_storage_status_t status;
    assert(sd_storage_status(&status) == ESP_OK);
    return status.sd;
}

static esp_err_t snapshot(void)
{
    return sd_storage_snapshot(image, sizeof image, NULL, NULL);
}

static void archive(void)
{
    touch(SNAP);
    touch(CLIP);
    touch(ROOT "/user.part");
    assert(sd_storage_init() == ESP_OK);
    assert(!exists(SNAP) && !exists(CLIP) && exists(ROOT "/user.part"));
    char path[STORAGE_PATH_SIZE];
    uint8_t out[sizeof image];
    size_t n;
    assert(sd_storage_copy(0, out, sizeof out, &n) == ESP_ERR_NOT_FOUND);
    for (int i = 0; i < 10; ++i) {
        image[2] = i;
        assert(sd_storage_snapshot(image, sizeof image, NULL, path) == ESP_OK);
    }
    assert(!strcmp(path, "boot_1/0000000007_009_snap.jpg"));
    FILE *first = fopen(ROOT "/boot_1/0000000007_snap.jpg", "rb");
    assert(first && fread(out, 1, sizeof out, first) == sizeof out && !fclose(first));
    assert(out[2] == 0);
    for (unsigned i = 0; i < 8; ++i) {
        assert(sd_storage_copy(i, NULL, 0, &n) == ESP_ERR_INVALID_SIZE && n == sizeof out);
        assert(sd_storage_copy(i, out, sizeof out, &n) == ESP_OK && out[2] == 9 - i);
        memset(out, 0, sizeof out);
    }
}

static void clip(void)
{
    char path[STORAGE_PATH_SIZE];
    assert(sd_storage_clip_begin(NULL) == ESP_OK);
    fake_task = (void *)2;
    assert(sd_storage_clip_abort() == ESP_ERR_INVALID_STATE);
    fake_task = (void *)1;
    assert(sd_storage_clip_append(image, sizeof image) == ESP_OK);
    assert(sd_storage_clip_finish(125, path) == ESP_OK);
    assert(!strcmp(path, "boot_1/0000000007_clip.avi"));
    assert(exists(ROOT "/boot_1/0000000007_clip.avi") && !exists(CLIP));
    assert(sd_storage_clip_begin(NULL) == ESP_OK);
    space = 99000000;
    assert(sd_storage_clip_append(image, sizeof image) == ESP_OK);
    assert(exists(CLIP) && !exists(ROOT "/boot_1/0000000007_clip.avi"));
    assert(sd_storage_clip_abort() == ESP_OK && !exists(CLIP));

    assert(sd_storage_clip_begin(NULL) == ESP_OK);
    int sink = open("/dev/full", O_WRONLY);
    assert(sink >= 0 && dup2(sink, temp_fd) >= 0 && !close(sink));
    assert(sd_storage_clip_append(image, sizeof image) == ESP_ERR_NOT_FINISHED);
    assert(sd_storage_clip_abort() == ESP_OK && online());
    assert(sd_storage_clip_begin(NULL) == ESP_OK && sd_storage_clip_abort() == ESP_OK);
}

static void batch(unsigned count, bool readonly)
{
    for (unsigned i = count; i; --i) {
        char path[80];
        snprintf(path, sizeof path, ROOT "/boot_2/%010u_snap.jpg", i);
        touch(path);
        if (readonly)
            assert(!chmod(path, 0444));
    }
}

static void cleanup(const char *name)
{
    assert(!mkdir(ROOT "/boot_2", 0755));
    assert(!mkdir(ROOT "/boot_10", 0755));
    assert(!mkdir(ROOT "/20270101", 0755));
    space = 99000000;
    if (!strcmp(name, "full")) {
        batch(80, false);
        space = 0;
        assert(snapshot() == ESP_ERR_NOT_FINISHED && online() && deleted == 64);
        assert(snapshot() == ESP_ERR_NOT_FINISHED && online() && deleted == 80);
    } else if (!strcmp(name, "fifo")) {
        touch(DATE);
        touch(LATER);
        touch(NEXT);
        touch(OLD);
        touch(ROOT "/boot_2/holiday.jpg");
        touch(ROOT "/boot_2/0000000000_snap.jpg.bak");
        assert(!mkdir(ROOT "/boot_2/0000000000_snap.jpg", 0755));
        const char *const sequence[] = {OLD, NEXT, LATER, NULL};
        expected_order = sequence;
        space = 97000000;
        assert(snapshot() == ESP_OK);
        assert(!exists(OLD) && !exists(NEXT) && !exists(LATER) && exists(DATE));
        assert(exists(ROOT "/boot_2/holiday.jpg") && exists(ROOT "/boot_2/0000000000_snap.jpg.bak"));
        assert(exists(ROOT "/boot_2/0000000000_snap.jpg") && attempts == 3);
    } else if (!strcmp(name, "many") || !strcmp(name, "resume")) {
        bool resume = !strcmp(name, "resume");
        unsigned count = resume ? 300 : 80;
        batch(count, true);
        touch(LATER);
        if (resume) {
            assert(snapshot() == ESP_ERR_NOT_ALLOWED && online());
            assert(attempts == 256 && !deleted);
        }
        assert(snapshot() == ESP_OK && online());
        assert(!exists(LATER) && exists(OLD) && deleted == 1 && attempts == count + 1);
    } else if (!strcmp(name, "blocked")) {
        batch(65, true);
        assert(snapshot() == ESP_ERR_NOT_ALLOWED && online() && attempts == 65);
        assert(!chmod(OLD, 0644));
        assert(snapshot() == ESP_OK && !exists(OLD));
    } else {
        touch(NEXT);
        touch(OLD);
        if (!strcmp(name, "readonly")) {
            assert(!chmod(OLD, 0444));
        } else {
            fault = OLD;
            if (!strcmp(name, "unlink_error")) {
                fault_code = EIO;
                assert(snapshot() == ESP_FAIL && !online() && exists(NEXT));
                return;
            }
            assert(!strcmp(name, "busy") || !strcmp(name, "missing"));
            fault_code = !strcmp(name, "busy") ? EACCES : ENOENT;
        }
        assert(snapshot() == ESP_OK && online());
        assert(exists(OLD) == (fault_code != ENOENT));
        assert(!exists(NEXT) && attempts == 2);
    }
}

static void run(const char *name)
{
    if (!strcmp(name, "archive")) {
        archive();
        return;
    }
    if (!strcmp(name, "temp_recovery")) {
        touch(CLIP);
        touch(SNAP);
        assert(!chmod(SNAP, 0444));
        assert(sd_storage_init() == ESP_OK && online() && !exists(CLIP));
        assert(snapshot() == ESP_ERR_NOT_ALLOWED && online() && exists(SNAP));
        assert(!chmod(SNAP, 0644));
        assert(snapshot() == ESP_OK && !exists(SNAP));
        return;
    }
    assert(sd_storage_init() == ESP_OK);
    if (!strcmp(name, "clip")) {
        clip();
    } else if (!strcmp(name, "temp_rollback")) {
        assert(sd_storage_clip_begin(NULL) == ESP_OK);
        fault = CLIP;
        fault_code = EACCES;
        assert(sd_storage_clip_abort() == ESP_ERR_NOT_ALLOWED && online());
        assert(sd_storage_clip_begin(NULL) == ESP_ERR_NOT_ALLOWED && online());
        assert(snapshot() == ESP_OK && exists(CLIP));
        fault = NULL;
        assert(sd_storage_clip_begin(NULL) == ESP_OK && sd_storage_clip_abort() == ESP_OK);
    } else if (!strcmp(name, "capacity_error")) {
        fail_capacity = true;
        assert(snapshot() == ESP_FAIL && !online());
        fail_capacity = false;
        uint8_t out[sizeof image];
        size_t length;
        assert(sd_storage_copy(0, out, sizeof out, &length) == ESP_OK);
        assert(length == sizeof image && !memcmp(image, out, length));
        assert(sd_storage_clip_begin(NULL) == ESP_ERR_NOT_SUPPORTED);
        assert(snapshot() == ESP_OK && !online());
    } else {
        cleanup(name);
    }
}

static int remove_entry(const char *path, const struct stat *st, int type, struct FTW *info)
{
    (void)st;
    (void)type;
    (void)info;
    return remove(path);
}

int main(int argc, char **argv)
{
    assert(argc == 2 && !strcmp(ROOT, "XIAO-Shell-Sense"));
    char dir[] = "/tmp/XIAO-Shell-Sense-storage-XXXXXX";
    assert(mkdtemp(dir) && !chdir(dir) && !mkdir(ROOT, 0755));
    run(argv[1]);
    assert(!chdir("/") && !nftw(dir, remove_entry, 8, FTW_PHYS | FTW_DEPTH));
}
