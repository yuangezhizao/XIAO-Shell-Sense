/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include "esp_err.h"
#include "storage_policy.h"

#ifndef SD_STORAGE_ROOT
#define SD_STORAGE_ROOT "/sdcard/XIAO-Shell-Sense"
#endif
#define SD_STORAGE_SLOTS 8
#define SD_STORAGE_MAX_JPEG (256 * 1024)

typedef struct {
    bool sd;
    uint64_t total_bytes, free_bytes;  // PSRAM 模式按相册槽位计，不是系统堆余量
} sd_storage_status_t;

// 单任务启动一次。返回挂载或初始化错误时仍可查询状态；若相册也不可用则查询返回 INVALID_STATE。
// 其余接口仅限任务上下文，内部串行，可能等待 SD I/O。禁止其他模块写入归档根目录。
// 硬件错误后本次启动不再访问卡；读取历史文件前检查模式和 storage_path_valid。
esp_err_t sd_storage_init(void);
esp_err_t sd_storage_status(sd_storage_status_t *out);

// local 为已校时的本地时间，未校时传 NULL。可选 relative 至少 STORAGE_PATH_SIZE 字节，
// 仅存卡成功时填入路径。合法照片总是先入相册；纯内存模式成功返回 OK。
// SD 失败时仍可读相册。清理遇占用或只读会跳过；空间仍不足时，若曾跳过受限文件则返回
// NOT_ALLOWED，否则 NOT_FINISHED。临时文件受限也返回 NOT_ALLOWED，重名耗尽返回 NOT_FINISHED。
esp_err_t sd_storage_snapshot(const uint8_t *jpeg, size_t size, const struct tm *local,
                              char *relative);
// age=0 为最新，7 为最旧。复制到调用者缓冲；不足时设置所需长度并返回 INVALID_SIZE。
esp_err_t sd_storage_copy(unsigned age, uint8_t *out, size_t capacity, size_t *length);

// 仅支持一个 VGA 分片。无卡 begin 返回 NOT_SUPPORTED；成功后由同一任务追加和结束。
// append 失败后停止追加，必须 abort；finish 或 abort 均关闭文件、释放所有权。
// finish 的 relative 语义同抓拍，duration_ms 为实际录制时长。
esp_err_t sd_storage_clip_begin(const struct tm *local);
esp_err_t sd_storage_clip_append(const uint8_t *jpeg, size_t size);
esp_err_t sd_storage_clip_finish(uint32_t duration_ms, char *relative);
esp_err_t sd_storage_clip_abort(void);
