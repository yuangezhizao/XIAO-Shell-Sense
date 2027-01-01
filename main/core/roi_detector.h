/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum { ROI_PATROL, ROI_CONFIRM, ROI_CAPTURE, ROI_COOLDOWN } roi_state_t;

typedef struct {
    int x, y, w, h;  // 千分比；左上向下取整，右下向上取整
    int sensitivity, confirm_frames;
    uint32_t patrol_ms, confirm_ms, cooldown_ms;
} roi_config_t;

typedef struct {
    roi_state_t state;
    bool triggered;
    uint32_t next_ms;
    float changed_ratio;  // 越过差值阈值的面积占比，0..1；有可靠增益时用补偿后差值
    bool light_change;    // 开关灯重建背景，或未命中时按偏离 1 超过 4/64 的增益调整背景
} roi_result_t;

// 调用者持有，不直接修改字段。
typedef struct {
    roi_config_t config;
    uint16_t width, height, left, top, right, bottom;
    uint16_t *background;
    uint64_t cooldown_start;
    roi_state_t state;
    int hits;
    bool ready;
} roi_detector_t;

// 帧不超过 320 * 240 像素；背景由调用者提供并保持有效，至少每像素一个 uint16_t。
bool roi_init(roi_detector_t *d, uint16_t width, uint16_t height,
              uint16_t *background, const roi_config_t *config);
// 配置不合法则保留原配置。调整检测框或手动重置会中止确认，不打断抓拍或冷却。
bool roi_configure(roi_detector_t *d, const roi_config_t *config);
void roi_reset_background(roi_detector_t *d);
// gray 为紧密排列的整幅灰度图，按 next_ms 调度。时间均为单调毫秒。
// 仅用框外亮度比中位数估计 0.5..2 倍曝光。框外不足全图 5%、有效票不足两成
// 或补偿后框外仍有两成同向残差时按原始差值判定。框外不足 5% 时光照票改在框内统计。
// 无补偿或增益偏离 1 超过 12/64 时，若参考区六成同向变化至少 12 级，且框内差值
// 限幅到 ±32 后同向均值至少 10 级，按开关灯重建背景，可能忽略同时出现的目标。
// 其余情况按变化面积判定；未命中时先按增益调整背景再做 1/8 平滑。
roi_result_t roi_update(roi_detector_t *d, const uint8_t *gray, uint64_t now_ms);
// 仅在抓拍、录制和推送结束时调用；冷却到期的首帧用于重建背景。
void roi_capture_done(roi_detector_t *d, uint64_t now_ms);
