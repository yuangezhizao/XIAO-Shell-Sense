/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

enum { CAM_GRAY_W = 80, CAM_GRAY_H = 60, CAM_GRAY_SIZE = CAM_GRAY_W * CAM_GRAY_H };
typedef enum { CAM_VGA, CAM_XGA } cam_size_t;
typedef esp_err_t (*cam_consumer_t)(const uint8_t *jpeg, size_t length, void *context);

// 启动阶段单任务初始化一次。型号名为只读常量；失败时取帧返回 ESP_ERR_INVALID_STATE。
esp_err_t cam_hal_init(bool ov5640_low_heat);
const char *cam_hal_model(void);

// 任务间串行，等待相机锁至多 1 秒。回调同步持锁，不可重入或保留指针，返回值原样传回。
// CAM_XGA 用于单次抓拍，释放锁前尝试切回 VGA（不等帧），失败只记日志，下次取帧重试。
// 每次驱动取帧最多等约 4 秒；切换后先丢弃两帧，连同坏帧最多重取 5 次。
esp_err_t cam_hal_frame(cam_size_t size, cam_consumer_t consume, void *context);
// 同样持锁取一帧 VGA，按 1/8 解码至调用者的 80×60 紧密灰度缓冲。可选耗时只含解码与亮度转换。
esp_err_t cam_hal_gray(uint8_t gray[CAM_GRAY_SIZE], uint32_t *decode_us);
