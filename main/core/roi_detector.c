/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "roi_detector.h"

#include <stdlib.h>

enum {
    // 1/64 档的最大舍入误差不到 2 级灰度，覆盖 0.5 到 2 倍曝光。
    UNITY = 64, MIN_GAIN = UNITY / 2, MAX_GAIN = UNITY * 2,
    // 小波动只跟随曝光，保留缓慢爬入的目标；超过约 19% 再用开关灯判据排除大片阴影。
    REBUILD_STEP = 12,
    LOG_STEP = 4,       // 约 6% 以上才提示曝光调整，不为量化抖动刷屏。
    LIGHT_DELTA = 12,   // 高于常见噪声，光照票与目标灵敏度解耦。
};

typedef struct {
    int brighter, darker;
} votes_t;

typedef struct {
    int area, changed, gain;
    bool rebuild;
} comparison_t;

void roi_reset_background(roi_detector_t *d)
{
    d->ready = false;
    d->hits = 0;
    if (d->state == ROI_CONFIRM)
        d->state = ROI_PATROL;
}

bool roi_configure(roi_detector_t *d, const roi_config_t *c)
{
    if (!d || !c || c->x < 0 || c->y < 0 || c->w <= 0 || c->h <= 0 ||
        c->x > 1000 - c->w || c->y > 1000 - c->h ||
        c->sensitivity < 10 || c->sensitivity > 95 || c->confirm_frames < 1 ||
        !c->patrol_ms || !c->confirm_ms || !c->cooldown_ms)
        return false;

    const roi_config_t *old = &d->config;
    if (old->x != c->x || old->y != c->y || old->w != c->w || old->h != c->h)
        roi_reset_background(d);
    d->config = *c;
    d->left = c->x * d->width / 1000;
    d->top = c->y * d->height / 1000;
    d->right = ((c->x + c->w) * d->width + 999) / 1000;
    d->bottom = ((c->y + c->h) * d->height + 999) / 1000;
    return true;
}

bool roi_init(roi_detector_t *d, uint16_t width, uint16_t height,
              uint16_t *background, const roi_config_t *config)
{
    if (!d || !width || !height || !background || (uint32_t)width * height > 320 * 240)
        return false;
    *d = (roi_detector_t){.width = width, .height = height, .background = background};
    return roi_configure(d, config);
}

void roi_capture_done(roi_detector_t *d, uint64_t now_ms)
{
    if (d->state == ROI_CAPTURE) {
        d->state = ROI_COOLDOWN;
        d->cooldown_start = now_ms;
        roi_reset_background(d);
    }
}

static bool in_roi(const roi_detector_t *d, int x, int y)
{
    return x >= d->left && x < d->right && y >= d->top && y < d->bottom;
}

static int estimate_gain(const roi_detector_t *d, const uint8_t *gray, int outside)
{
    int bins[MAX_GAIN - MIN_GAIN + 1] = {0}, valid = 0;
    for (int y = 0; y < d->height; y++) {
        for (int x = 0; x < d->width; x++) {
            if (in_roi(d, x, y))
                continue;
            int i = y * d->width + x;
            int base = (d->background[i] + 8) / 16;
            // 给黑白两端留出 8 级噪声余量，背景即使减半也要能分辨。
            if (base < 16 || base >= 248 || gray[i] < 8 || gray[i] >= 248)
                continue;
            int gain = (gray[i] * UNITY + base / 2) / base;
            if (gain >= MIN_GAIN && gain <= MAX_GAIN) {
                bins[gain - MIN_GAIN]++;
                valid++;
            }
        }
    }
    // 不让少量中间调决定整幅曝光；每个有效像素一票，不偏向高亮区域。
    if (valid * 5 < outside)
        return UNITY;
    int sum = 0;
    for (int i = 0; i <= MAX_GAIN - MIN_GAIN; i++) {
        sum += bins[i];
        if (sum * 2 >= valid)
            return MIN_GAIN + i;
    }
    return UNITY;
}

static int scale_background(int background, int gain)
{
    int value = (background * gain + UNITY / 2) / UNITY;
    return value > 255 * 16 ? 255 * 16 : value;
}

static void vote(votes_t *votes, int delta)
{
    votes->brighter += delta >= LIGHT_DELTA;
    votes->darker += delta <= -LIGHT_DELTA;
}

static comparison_t compare(const roi_detector_t *d, const uint8_t *gray)
{
    int area = (d->right - d->left) * (d->bottom - d->top);
    int total = d->width * d->height;
    int outside = total - area;
    // 框外不足全图 5% 时只在框内投光照票，不用目标本身估计曝光。
    bool use_inside = outside * 20 < total;
    int gain = use_inside ? UNITY : estimate_gain(d, gray, outside);
    int threshold = 14 + (95 - d->config.sensitivity) * 24 / 85;
    votes_t light = {0}, residual = {0};
    int raw = 0, adjusted = 0, clipped_sum = 0;
    for (int y = 0; y < d->height; y++) {
        for (int x = 0; x < d->width; x++) {
            int i = y * d->width + x;
            int delta = gray[i] - (d->background[i] + 8) / 16;
            int diff = gray[i] - (scale_background(d->background[i], gain) + 8) / 16;
            bool inside = in_roi(d, x, y);
            if (inside == use_inside)
                vote(&light, delta);
            if (inside) {
                raw += abs(delta) >= threshold;
                adjusted += abs(diff) >= threshold;
                // 限制单像素贡献，避免高反差的小目标抬高整区亮度均值。
                clipped_sum += delta > 32 ? 32 : delta < -32 ? -32 : delta;
            } else {
                vote(&residual, diff);
            }
        }
    }

    // 框外仍有两成同向残差，单一比例不足以解释光照或参考区被遮挡。
    if (residual.brighter * 5 >= outside || residual.darker * 5 >= outside)
        gain = UNITY;
    int reference = use_inside ? area : outside;
    bool rebuild = false;
    if (gain == UNITY || abs(gain - UNITY) > REBUILD_STEP) {
        // 六成多数允许部分阴影或饱和，同时要求框内限幅均值同向变化至少 10 级。
        rebuild = (light.brighter * 5 >= reference * 3 && clipped_sum >= 10 * area) ||
                  (light.darker * 5 >= reference * 3 && clipped_sum <= -10 * area);
    }
    return (comparison_t){
        .area = area, .changed = gain == UNITY ? raw : adjusted, .gain = gain, .rebuild = rebuild,
    };
}

static void learn(roi_detector_t *d, const uint8_t *gray, int gain, bool replace)
{
    // 先跟随曝光，再缓慢学习，避免把刚露出一小部分的目标一起抹掉。
    for (int i = 0; i < d->width * d->height; i++) {
        int target = gray[i] * 16;
        if (replace) {
            d->background[i] = target;
        } else {
            int base = scale_background(d->background[i], gain);
            d->background[i] = base + (target - base) / 8;
        }
    }
    d->ready = true;
}

roi_result_t roi_update(roi_detector_t *d, const uint8_t *gray, uint64_t now_ms)
{
    const roi_config_t *c = &d->config;
    roi_result_t result = {.state = d->state, .next_ms = c->patrol_ms};
    if (d->state == ROI_CAPTURE)
        return result;
    if (d->state == ROI_COOLDOWN) {
        uint64_t elapsed = now_ms - d->cooldown_start;
        if (elapsed < c->cooldown_ms) {
            result.next_ms = c->cooldown_ms - elapsed;
            return result;
        }
        result.state = d->state = ROI_PATROL;
    }
    if (!d->ready) {
        learn(d, gray, UNITY, true);
        return result;
    }

    comparison_t diff = compare(d, gray);
    result.changed_ratio = (float)diff.changed / diff.area;
    int per_mille = 5 + (95 - c->sensitivity) * 45 / 85;
    if (diff.rebuild || diff.changed * 1000 < diff.area * per_mille) {
        d->hits = 0;
        d->state = ROI_PATROL;
        result.light_change = diff.rebuild || abs(diff.gain - UNITY) > LOG_STEP;
        learn(d, gray, diff.gain, diff.rebuild);
    } else if (++d->hits >= c->confirm_frames) {
        d->state = ROI_CAPTURE;
        result.triggered = true;
    } else {
        d->state = ROI_CONFIRM;
        result.next_ms = c->confirm_ms;
    }
    result.state = d->state;
    return result;
}
