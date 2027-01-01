/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "sd_storage.h"
#include "avi_writer.h"
#include "board_pins.h"
#include "driver/sdspi_host.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// NVS 命名空间最长 15 个字符，放不下仓库名。
#define STORAGE_NVS_NAMESPACE "shell_storage"
#define MOUNT "/sdcard"
#define ROOT SD_STORAGE_ROOT
#define SNAP_TEMP ROOT "/XIAO-Shell-Sense_snap.part"
#define CLIP_TEMP ROOT "/XIAO-Shell-Sense_clip.part"

typedef char full_path_t[sizeof ROOT + STORAGE_PATH_SIZE];
typedef struct {
    size_t length;
    uint8_t data[SD_STORAGE_MAX_JPEG];
} photo_t;

static SemaphoreHandle_t lock;
static photo_t *album;
static unsigned next_slot, used;
static uint32_t boot;
static bool online;
static avi_writer_t writer;
static TaskHandle_t owner;
static storage_stamp_t clip_stamp;
static esp_err_t clip_error;

static esp_err_t next_boot(void)
{
    esp_err_t err = nvs_flash_init();
    if (err != ESP_OK)
        return err;
    nvs_handle_t handle;
    err = nvs_open(STORAGE_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK)
        return err;
    err = nvs_get_u32(handle, "boot", &boot);
    if (err == ESP_ERR_NVS_NOT_FOUND)
        boot = 0;
    else if (err != ESP_OK)
        goto done;
    if (boot == UINT32_MAX) {
        err = ESP_ERR_INVALID_STATE;
        goto done;
    }
    err = nvs_set_u32(handle, "boot", ++boot);
    if (err == ESP_OK)
        err = nvs_commit(handle);
done:
    nvs_close(handle);
    return err;
}

static esp_err_t io_error(void)
{
    // 保留挂载句柄到重启，不能在其他任务仍持有下载文件或录制流时卸载 VFS。
    online = false;
    return ESP_FAIL;
}

static esp_err_t file_error(int code)
{
    switch (code) {
    case ENOSPC:
        // 仅在尚可重放整个文件时重试，不能依赖 fclose/unlink 之后的 errno。
        return -ENOSPC;
    case EEXIST:
    case EACCES: // FatFs 目录无可用项、只读或文件正在被读取时也可能返回 FR_DENIED。
        return ESP_ERR_NOT_ALLOWED;
    case ENOMEM:
    case ENFILE:
    case EMFILE:
        return ESP_ERR_NO_MEM;
    default:
        return io_error();
    }
}

static esp_err_t discard(const char *temp)
{
    if (unlink(temp) == 0 || errno == ENOENT)
        return ESP_OK;
    return file_error(errno);
}

static esp_err_t rollback(const char *temp, esp_err_t err)
{
    if (!online)
        return ESP_FAIL;
    esp_err_t removed = discard(temp);
    return removed == ESP_OK ? err : removed;
}

static esp_err_t recover(const char *temp)
{
    struct stat st;
    if (stat(temp, &st))
        return errno == ENOENT ? ESP_OK : file_error(errno);
    // FatFs 的 unlink 也能删除空目录。
    return S_ISREG(st.st_mode) ? discard(temp) : ESP_ERR_INVALID_STATE;
}

static esp_err_t mount_card(void)
{
    spi_bus_config_t bus = {
        .mosi_io_num = SD_MOSI, .miso_io_num = SD_MISO, .sclk_io_num = SD_SCK,
        .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = 8192,
    };
    esp_err_t err = spi_bus_initialize(SPI2_HOST, &bus, SDSPI_DEFAULT_DMA);
    if (err != ESP_OK)
        return err;
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI2_HOST;
    sdspi_device_config_t device = SDSPI_DEVICE_CONFIG_DEFAULT();
    device.host_id = SPI2_HOST;
    device.gpio_cs = SD_CS;
    const esp_vfs_fat_mount_config_t config = {
        .format_if_mount_failed = false, .max_files = 6,
    };
    sdmmc_card_t *card = NULL;
    err = esp_vfs_fat_sdspi_mount(MOUNT, &host, &device, &config, &card);
    if (err == ESP_OK) {
        // 临时文件被占用只影响对应类型；另一种仍可写，下次创建时再试。
        err = recover(SNAP_TEMP);
        if (err == ESP_OK || err == ESP_ERR_NOT_ALLOWED)
            err = recover(CLIP_TEMP);
        if (err == ESP_OK || err == ESP_ERR_NOT_ALLOWED)
            return ESP_OK;
        esp_vfs_fat_sdcard_unmount(MOUNT, card);
    }
    spi_bus_free(SPI2_HOST);
    return err;
}

esp_err_t sd_storage_init(void)
{
    if (lock)
        return ESP_ERR_INVALID_STATE;
    esp_err_t err = next_boot();
    lock = xSemaphoreCreateMutex();
    if (!lock)
        return ESP_ERR_NO_MEM;
    album = heap_caps_malloc(SD_STORAGE_SLOTS * sizeof *album, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!album) {
        vSemaphoreDelete(lock);
        lock = NULL;
        return ESP_ERR_NO_MEM;
    }
    if (err == ESP_OK)
        err = mount_card();
    online = err == ESP_OK;
    return err;
}

static esp_err_t capacity(uint64_t *total, uint64_t *available)
{
    return esp_vfs_fat_info(MOUNT, total, available) == ESP_OK ? ESP_OK : io_error();
}

esp_err_t sd_storage_status(sd_storage_status_t *out)
{
    if (!out)
        return ESP_ERR_INVALID_ARG;
    if (!lock)
        return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (online)
        capacity(&out->total_bytes, &out->free_bytes);
    out->sd = online;
    if (!online) {
        out->total_bytes = SD_STORAGE_SLOTS * SD_STORAGE_MAX_JPEG;
        out->free_bytes = (SD_STORAGE_SLOTS - used) * SD_STORAGE_MAX_JPEG;
    }
    xSemaphoreGive(lock);
    return ESP_OK;
}

esp_err_t sd_storage_copy(unsigned age, uint8_t *out, size_t capacity, size_t *length)
{
    if (!length || age >= SD_STORAGE_SLOTS)
        return ESP_ERR_INVALID_ARG;
    if (!lock)
        return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t err = ESP_ERR_NOT_FOUND;
    if (age < used) {
        photo_t *p = &album[(next_slot + SD_STORAGE_SLOTS - age - 1) % SD_STORAGE_SLOTS];
        *length = p->length;
        if (out && capacity >= p->length) {
            memcpy(out, p->data, p->length);
            err = ESP_OK;
        } else {
            err = ESP_ERR_INVALID_SIZE;
        }
    }
    xSemaphoreGive(lock);
    return err;
}

enum { DELETE_LIMIT = 64, PAGE_LIMIT = 4 };
typedef struct {
    char after[STORAGE_PATH_SIZE];
    bool denied;
} cleanup_cursor_t;

static cleanup_cursor_t cursor;

typedef struct {
    unsigned count, visited;
    bool more;
    char paths[DELETE_LIMIT][STORAGE_PATH_SIZE];
} candidates_t;

// 只保留最早的一批，既不按卡上文件数分配内存，也不为每个待删文件重新扫描。
static void consider(candidates_t *list, const char *path)
{
    if (*cursor.after && !storage_older(cursor.after, path))
        return;
    if (list->count == DELETE_LIMIT)
        list->more = true;
    unsigned pos = list->count;
    while (pos && storage_older(path, list->paths[pos - 1]))
        --pos;
    if (pos == DELETE_LIMIT)
        return;
    if (list->count < DELETE_LIMIT)
        ++list->count;
    memmove(&list->paths[pos + 1], &list->paths[pos],
            (list->count - pos - 1) * sizeof list->paths[0]);
    strcpy(list->paths[pos], path);
}

static esp_err_t scan(candidates_t *list, const char *dir)
{
    full_path_t path;
    if (dir)
        snprintf(path, sizeof path, ROOT "/%s", dir);
    DIR *stream = opendir(dir ? path : ROOT);
    if (!stream)
        return errno == ENOENT ? ESP_ERR_NOT_FINISHED : file_error(errno);
    esp_err_t err = ESP_OK;
    while (err == ESP_OK) {
        if (++list->visited % 64 == 0)
            vTaskDelay(1);
        errno = 0;
        struct dirent *entry = readdir(stream);
        if (!entry) {
            if (errno)
                err = file_error(errno);
            break;
        }
        if (!dir) {
            if (entry->d_type == DT_DIR && storage_dir_valid(entry->d_name))
                err = scan(list, entry->d_name);
        } else if (entry->d_type == DT_REG) {
            char relative[STORAGE_PATH_SIZE];
            int n = snprintf(relative, sizeof relative, "%s/%s", dir, entry->d_name);
            if (n > 0 && (size_t)n < sizeof relative && storage_path_valid(relative))
                consider(list, relative);
        }
    }
    if (closedir(stream))
        err = file_error(errno);
    return err;
}

static esp_err_t make_room(size_t pending)
{
    uint64_t total, available;
    if (capacity(&total, &available) != ESP_OK)
        return ESP_FAIL;
    uint64_t target = storage_threshold(total, CONFIG_XIAO_SHELL_SENSE_CLEANUP_MB * 1000000ULL);
    if (target < pending)
        target = pending;
    if (available >= target) {
        cursor = (cleanup_cursor_t){0};
        return ESP_OK;
    }
    candidates_t *list = calloc(1, sizeof *list);
    if (!list)
        return ESP_ERR_NO_MEM;
    // 每次至多扫描 4 页（每页遍历目录一次、尝试 64 项），最多实际删除 64 件。
    // 若页数用尽，下一次从最后尝试的键之后继续；达到目标或走到末尾再从头检查已解锁文件。
    esp_err_t err = ESP_OK;
    unsigned deleted = 0;
    bool resume = false;
    for (unsigned page = 0; page < PAGE_LIMIT; ++page) {
        list->count = 0;
        list->more = false;
        err = scan(list, NULL);
        if (err != ESP_OK)
            break;
        for (unsigned i = 0; i < list->count; ++i) {
            full_path_t path;
            snprintf(path, sizeof path, ROOT "/%s", list->paths[i]);
            if (!unlink(path)) {
                ++deleted;
                err = capacity(&total, &available);
            } else if (errno == EACCES) {
                cursor.denied = true;
            } else if (errno != ENOENT) {
                err = file_error(errno);
            }
            vTaskDelay(1);
            if (err != ESP_OK || available >= target || deleted == DELETE_LIMIT)
                break;
        }
        if (err != ESP_OK || available >= target || deleted == DELETE_LIMIT || !list->more)
            break;
        strcpy(cursor.after, list->paths[list->count - 1]);
        resume = page + 1 == PAGE_LIMIT;
    }
    free(list);
    if (err == ESP_OK && available < target)
        err = cursor.denied ? ESP_ERR_NOT_ALLOWED : ESP_ERR_NOT_FINISHED;
    if (!resume)
        cursor = (cleanup_cursor_t){0};
    return err;
}

static bool timestamp(storage_stamp_t *stamp, const struct tm *local)
{
    if (!local) {
        *stamp = (storage_stamp_t){ .boot = boot, .time = esp_timer_get_time() / 1000000 };
        return true;
    }
    if (local->tm_year < 70 || local->tm_year > 8099 || local->tm_mon < 0 || local->tm_mon > 11 ||
        local->tm_mday < 1 || local->tm_mday > 31 || local->tm_hour < 0 || local->tm_hour > 23 ||
        local->tm_min < 0 || local->tm_min > 59 || local->tm_sec < 0 || local->tm_sec > 59)
        return false;
    *stamp = (storage_stamp_t){
        .date = (local->tm_year + 1900) * 10000 + (local->tm_mon + 1) * 100 + local->tm_mday,
        .time = local->tm_hour * 10000 + local->tm_min * 100 + local->tm_sec,
    };
    char path[STORAGE_PATH_SIZE];
    return storage_path(path, *stamp, false, 0);
}

static esp_err_t create_temp(storage_stamp_t stamp, bool clip, size_t pending, FILE **file)
{
    // 同类型写者互斥，且录像在检查 owner 后才能进入这里，故不会碰到在写的流。
    const char *temp = clip ? CLIP_TEMP : SNAP_TEMP;
    esp_err_t err = recover(temp);
    if (err != ESP_OK)
        return err;
    err = make_room(pending);
    if (err != ESP_OK)
        return err;
    char relative[STORAGE_PATH_SIZE];
    if (!storage_path(relative, stamp, clip, 0))
        return ESP_ERR_INVALID_ARG;
    *strchr(relative, '/') = 0;
    full_path_t dir;
    snprintf(dir, sizeof dir, ROOT "/%s", relative);
    if ((mkdir(ROOT, 0755) && errno != EEXIST) || (mkdir(dir, 0755) && errno != EEXIST))
        return file_error(errno);
    int fd = open(temp, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0)
        return file_error(errno);
    *file = fdopen(fd, "wb");
    if (*file)
        return ESP_OK;
    err = file_error(errno);
    if (close(fd))
        err = file_error(errno);
    return rollback(temp, err);
}

// FatFs 的 f_rename 不覆盖已有目标，VFS 将 FR_EXIST 映射成 EEXIST。
static esp_err_t publish(storage_stamp_t stamp, bool clip, char *relative)
{
    char name[STORAGE_PATH_SIZE];
    for (unsigned seq = 0; storage_path(name, stamp, clip, seq); ++seq) {
        full_path_t dest;
        snprintf(dest, sizeof dest, ROOT "/%s", name);
        if (!rename(clip ? CLIP_TEMP : SNAP_TEMP, dest)) {
            if (relative)
                strcpy(relative, name);
            return ESP_OK;
        }
        if (errno != EEXIST)
            return file_error(errno);
        if (seq % 16 == 15)
            vTaskDelay(1);
    }
    return ESP_ERR_NOT_FINISHED;
}

static esp_err_t save_photo(const uint8_t *jpeg, size_t size, storage_stamp_t stamp, char *relative)
{
    FILE *file;
    esp_err_t err = create_temp(stamp, false, size, &file);
    if (err != ESP_OK)
        return err;
    errno = 0;
    if (fwrite(jpeg, 1, size, file) != size || ferror(file))
        err = file_error(errno);
    if (fclose(file))
        err = file_error(errno);
    if (err == ESP_OK)
        err = publish(stamp, false, relative);
    return err == ESP_OK ? err : rollback(SNAP_TEMP, err);
}

esp_err_t sd_storage_snapshot(const uint8_t *jpeg, size_t size, const struct tm *local,
                              char *relative)
{
    if (relative)
        *relative = 0;
    if (!lock)
        return ESP_ERR_INVALID_STATE;
    if (!jpeg || !size || size > SD_STORAGE_MAX_JPEG)
        return ESP_ERR_INVALID_ARG;
    storage_stamp_t stamp;
    if (!timestamp(&stamp, local))
        return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    photo_t *p = &album[next_slot];
    memcpy(p->data, jpeg, size);
    p->length = size;
    next_slot = (next_slot + 1) % SD_STORAGE_SLOTS;
    if (used < SD_STORAGE_SLOTS)
        ++used;
    esp_err_t err = ESP_OK;
    if (online) {
        err = save_photo(jpeg, size, stamp, relative);
        if (online && err == -ENOSPC)
            err = save_photo(jpeg, size, stamp, relative);
        if (err == -ENOSPC)
            err = ESP_ERR_NOT_FINISHED;
    }
    xSemaphoreGive(lock);
    return err;
}

static esp_err_t begin_clip(void)
{
    FILE *file;
    esp_err_t err = create_temp(clip_stamp, true, 4096, &file);
    if (err != ESP_OK)
        return err;
    errno = 0;
    if (avi_begin(&writer, file, 640, 480) == AVI_OK) {
        owner = xTaskGetCurrentTaskHandle();
        clip_error = ESP_OK;
        return ESP_OK;
    }
    err = file_error(errno);
    if (fclose(file))
        err = file_error(errno);
    return rollback(CLIP_TEMP, err);
}

esp_err_t sd_storage_clip_begin(const struct tm *local)
{
    if (!lock)
        return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t err;
    if (!online)
        err = ESP_ERR_NOT_SUPPORTED;
    else if (owner)
        err = ESP_ERR_INVALID_STATE;
    else if (!timestamp(&clip_stamp, local))
        err = ESP_ERR_INVALID_ARG;
    else {
        err = begin_clip();
        if (online && err == -ENOSPC)
            err = begin_clip();
        if (err == -ENOSPC)
            err = ESP_ERR_NOT_FINISHED;
    }
    xSemaphoreGive(lock);
    return err;
}

esp_err_t sd_storage_clip_append(const uint8_t *jpeg, size_t size)
{
    if (!lock)
        return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (owner == xTaskGetCurrentTaskHandle() && online && clip_error == ESP_OK) {
        if (!jpeg || !size || size > SD_STORAGE_MAX_JPEG) {
            err = ESP_ERR_INVALID_ARG;
        } else {
            // 短写会使 writer 进入失败态，必须在追加前为本帧和整个索引腾出空间。
            err = make_room(size + 18 + 16 * (writer.count + 1));
            if (err == ESP_OK) {
                errno = 0;
                avi_status_t result = avi_append(&writer, jpeg, size);
                if (result == AVI_IO_ERROR)
                    err = file_error(errno);
                else if (result != AVI_OK)
                    err = result == AVI_LIMIT ? ESP_ERR_INVALID_SIZE : ESP_ERR_INVALID_ARG;
            }
        }
        if (err == -ENOSPC)
            err = ESP_ERR_NOT_FINISHED;
        clip_error = err;
    }
    xSemaphoreGive(lock);
    return err;
}

static esp_err_t end_clip(bool cancel, uint32_t ms, char *relative)
{
    if (relative)
        *relative = 0;
    if (!lock)
        return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (owner == xTaskGetCurrentTaskHandle()) {
        err = online ? clip_error : ESP_FAIL;
        if (!cancel && err == ESP_OK)
            err = make_room(8 + 16 * writer.count);
        // append 已分类的短写会留下流错误位；只检查这次关闭是否又发生了错误，
        // 否则即使只是 ENOSPC，finish 也会带着空 errno 再次报告 AVI_IO_ERROR。
        if (writer.failed)
            clearerr(writer.file);
        errno = 0;
        // 零时长让 avi_finish 仅关闭流，不尝试修复明确放弃的片段。
        avi_status_t result = avi_finish(&writer, cancel || err != ESP_OK ? 0 : ms);
        owner = NULL;
        if (result == AVI_IO_ERROR)
            err = file_error(errno);
        else if (cancel)
            err = ESP_OK;
        else if (err == ESP_OK)
            err = result == AVI_OK ? publish(clip_stamp, true, relative) : ESP_ERR_INVALID_ARG;
        if (cancel || err != ESP_OK)
            err = rollback(CLIP_TEMP, err);
        if (err == -ENOSPC)
            err = ESP_ERR_NOT_FINISHED;
    }
    xSemaphoreGive(lock);
    return err;
}

esp_err_t sd_storage_clip_finish(uint32_t duration_ms, char *relative)
{
    return end_clip(false, duration_ms, relative);
}

esp_err_t sd_storage_clip_abort(void)
{
    return end_clip(true, 0, NULL);
}
