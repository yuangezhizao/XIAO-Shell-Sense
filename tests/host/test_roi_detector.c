/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "roi_detector.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { W = 160, H = 120 };
static uint8_t frame[W * H];
static uint16_t background[W * H];

static roi_config_t default_config(void)
{
    return (roi_config_t){
        .x = 100, .y = 100, .w = 800, .h = 800,
        .sensitivity = 50, .confirm_frames = 2,
        .patrol_ms = 1500, .confirm_ms = 250, .cooldown_ms = 30000,
    };
}

static roi_detector_t start(roi_config_t c)
{
    roi_detector_t d;
    assert(roi_init(&d, W, H, background, &c));
    memset(frame, 80, sizeof frame);
    roi_result_t r = roi_update(&d, frame, 0);
    assert(!r.triggered && r.state == ROI_PATROL && r.next_ms == c.patrol_ms);
    return d;
}

static void patch(int width, int gray)
{
    for (int y = 30; y < 60; y++)
        memset(frame + W * y + 40, gray, width);
}

static void activity(void)
{
    roi_config_t c = default_config();
    assert(c.x == 100 && c.y == 100 && c.w == 800 && c.h == 800);
    assert(c.sensitivity == 50 && c.cooldown_ms == 30000 && c.confirm_frames == 2);
    roi_detector_t d = start(c);
    patch(32, 180);
    roi_result_t r = roi_update(&d, frame, 1500);
    assert(r.state == ROI_CONFIRM && !r.triggered && r.next_ms == 250);
    assert(r.changed_ratio > 0.078f && r.changed_ratio < 0.079f);
    patch(32, 80);
    r = roi_update(&d, frame, 1750);
    assert(r.state == ROI_PATROL && r.next_ms == 1500 && !r.triggered);
    patch(32, 180);
    assert(roi_update(&d, frame, 3250).state == ROI_CONFIRM);
    r = roi_update(&d, frame, 3500);
    assert(r.state == ROI_CAPTURE && r.triggered && r.next_ms == 1500);
    r = roi_update(&d, frame, 45000);
    assert(r.state == ROI_CAPTURE && !r.triggered);
    roi_capture_done(&d, 45000);
    patch(32, 80);
    r = roi_update(&d, frame, 50000);
    assert(r.state == ROI_COOLDOWN && !r.triggered && r.next_ms == 25000);
    r = roi_update(&d, frame, 74999);
    assert(r.state == ROI_COOLDOWN && !r.triggered && r.next_ms == 1);
    patch(32, 180);
    assert(roi_update(&d, frame, 75000).state == ROI_PATROL);
    assert(roi_update(&d, frame, 76500).state == ROI_PATROL);
    patch(32, 80);
    assert(roi_update(&d, frame, 78000).state == ROI_CONFIRM);
    assert(roi_update(&d, frame, 78250).triggered);
    assert(!roi_update(&d, frame, 78500).triggered);
}

static void lights(void)
{
    for (int margin = 0; margin <= 100; margin += 10) {
        roi_config_t c = default_config();
        c.x = c.y = margin;
        c.w = c.h = 1000 - 2 * margin;
        roi_detector_t d = start(c);
        patch(32, 170);
        assert(roi_update(&d, frame, 1500).state == ROI_CONFIRM);
        for (int i = 0; i < 10; i++) {
            memset(frame, i < 5 ? 190 : 45, sizeof frame);
            patch(32, 100);
            assert(roi_update(&d, frame, 1750 + 1500 * i).state == ROI_PATROL);
        }
    }
}

static void uneven_lights(void)
{
    const int sensitivities[] = {30, 50, 70, 95};
    enum { SHADE, GRADIENT, BOTH_SHADED, DEEP_SHADE, FULL_FRAME };
    for (size_t i = 0; i < sizeof sensitivities / sizeof sensitivities[0]; i++) {
        for (int scene = SHADE; scene <= FULL_FRAME; scene++) {
            roi_config_t c = default_config();
            c.sensitivity = sensitivities[i];
            if (scene == FULL_FRAME) {
                c.x = c.y = 0;
                c.w = c.h = 1000;
            }
            for (int sign = -1; sign <= 1; sign += 2) {
                roi_detector_t d = start(c);
                for (int y = 0; y < H; y++) {
                    for (int x = 0; x < W; x++) {
                        bool inside = x >= 16 && x < 144 && y >= 12 && y < 108;
                        int delta = 50;
                        if (scene == GRADIENT)
                            delta = 55 - 40 * x / (W - 1);
                        else if (scene == FULL_FRAME)
                            delta = x < 104 ? 50 : 10;
                        else if (inside)
                            delta = x < (scene == DEEP_SHADE ? 67 : 99) ? 50 : 10;
                        else if (scene >= BOTH_SHADED && y % 10 < 3)
                            delta = 0;
                        frame[y * W + x] = 80 + sign * delta;
                    }
                }
                for (int n = 1; n <= 6; n++) {
                    roi_result_t r = roi_update(&d, frame, n * 1500);
                    assert(r.state == ROI_PATROL && !r.triggered);
                    if (n > 1)
                        assert(r.changed_ratio == 0);
                }
            }
        }
    }
}

static void simultaneous_motion(void)
{
    for (int bands = 1; bands <= 3; bands++) {
        roi_detector_t d = start(default_config());
        // 过路人占参考区约 28%、56%、78%，与缸中高反差小目标同向变亮。
        memset(frame, 200, 12 * W);
        if (bands >= 2)
            memset(frame + (H - 12) * W, 200, 12 * W);
        if (bands == 3)
            for (int y = 12; y < 108; y++)
                memset(frame + y * W, 200, 16);
        patch(32, 240);
        assert(roi_update(&d, frame, 1500).state == ROI_CONFIRM);
        assert(roi_update(&d, frame, 1750).triggered);
    }
}

static void drift_and_noise(void)
{
    roi_config_t c = default_config();
    c.sensitivity = 95;
    roi_detector_t d = start(c);
    for (int n = 0; n < 120; n++) {
        for (int y = 12; y < 108; y++)
            for (int x = 16; x < 144; x++)
                frame[y * W + x] = 80 + n + (x + n) % 5 - 2;
        assert(roi_update(&d, frame, 1500 * (n + 1)).state == ROI_PATROL);
    }
    memset(frame, 10, W * 10);
    assert(roi_update(&d, frame, 181500).state == ROI_PATROL);
}

static void small_targets(void)
{
    // 默认框 128×96，369 和 123 像素分别约占 3% 和 1%。
    const struct { int sensitivity, pixels; } cases[] = {{50, 369}, {90, 123}};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        roi_config_t c = default_config();
        c.sensitivity = cases[i].sensitivity;
        roi_detector_t d = start(c);
        for (int j = 0; j < cases[i].pixels; j++)
            frame[W * (30 + j / 19) + 40 + j % 19] = 160;
        assert(roi_update(&d, frame, 1500).state == ROI_CONFIRM);
        assert(roi_update(&d, frame, 1750).triggered);
    }
}

static void threshold_endpoints(void)
{
    const struct { int sensitivity, delta, pixels; } cases[] = {
        {10, 38, 615}, {95, 14, 62}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        roi_config_t c = default_config();
        c.sensitivity = cases[i].sensitivity;
        c.confirm_frames = 1;
        for (int mode = 0; mode < 3; mode++) {
            roi_detector_t d = start(c);
            int count = cases[i].pixels - (mode == 1);
            for (int j = 0; j < count; j++)
                frame[W * (30 + j / 25) + 40 + j % 25] = 80 + cases[i].delta - (mode == 2);
            assert(roi_update(&d, frame, 1500).triggered == (mode == 0));
        }
    }
}

static void ripples(void)
{
    roi_detector_t d = start(default_config());
    uint32_t seed = 42;
    for (int n = 1; n <= 240; n++) {
        for (int i = 0; i < W * H; i++) {
            seed = seed * 1664525u + 1013904223u;
            frame[i] = 80 + (int)(seed % 17) - 8;
        }
        for (int j = 0; j < 1229; j++)
            frame[W * (12 + j / 128) + 16 + j % 128] += n % 2 ? 18 : -18;
        roi_result_t r = roi_update(&d, frame, n * 1500);
        assert(r.state == ROI_PATROL && !r.triggered);
    }
}

static void sensitivity(void)
{
    for (int mode = 0; mode < 2; mode++) {
        bool hit = false;
        for (int s = 10; s <= 95; s++) {
            roi_config_t c = default_config();
            c.sensitivity = s;
            c.confirm_frames = 1;
            roi_detector_t d = start(c);
            patch(mode ? 8 : 60, mode ? 190 : 104);
            bool now = roi_update(&d, frame, 1500).triggered;
            assert(!hit || now);
            assert(s != 10 || !now);
            hit = now;
        }
        assert(hit);
    }
}

static void configuration(void)
{
    roi_config_t c = default_config();
    roi_detector_t d = start(c);
    assert(!roi_init(&d, 321, 240, background, &c));
    assert(!roi_init(&d, 0, H, background, &c));
    assert(!roi_init(&d, W, H, NULL, &c));
    roi_config_t invalid[] = {c, c, c, c, c, c, c};
    invalid[0].x = -1;
    invalid[1].y = -1;
    invalid[2].w = 0;
    invalid[3].h = 0;
    invalid[4].confirm_ms = 0;
    invalid[5].patrol_ms = 0;
    invalid[6].cooldown_ms = 0;
    for (unsigned i = 0; i < sizeof invalid / sizeof invalid[0]; i++)
        assert(!roi_configure(&d, &invalid[i]));
    c.x = 201;
    assert(!roi_configure(&d, &c));
    c.x = 100;
    c.y = 201;
    assert(!roi_configure(&d, &c));
    c.y = 100;
    c.sensitivity = 9;
    assert(!roi_configure(&d, &c));
    c.sensitivity = 96;
    assert(!roi_configure(&d, &c));
    c.sensitivity = 50;
    c.confirm_frames = 0;
    assert(!roi_configure(&d, &c));
    patch(32, 180);
    assert(roi_update(&d, frame, 1500).state == ROI_CONFIRM);
    c.confirm_frames = 12;
    c.x = 250;
    c.w = 500;
    assert(roi_configure(&d, &c));
    assert(roi_update(&d, frame, 1750).state == ROI_PATROL);
    assert(roi_update(&d, frame, 3250).state == ROI_PATROL);
    patch(32, 145);
    for (int i = 0; i < 11; i++)
        assert(roi_update(&d, frame, 4750 + i * 250).state == ROI_CONFIRM);
    roi_reset_background(&d);
    assert(roi_update(&d, frame, 8000).state == ROI_PATROL);
    patch(32, 180);
    for (int i = 0; i < 12; i++)
        assert(roi_update(&d, frame, 9500 + i * 250).triggered == (i == 11));
}

static void scaled_targets(int scale)
{
    // 先在 VGA 默认框内画近似正方形，避免只取样到边界对齐的整块像素。
    static uint8_t vga[640 * 480];
    const int side[] = {44, 63, 77, 89};
    int w = 640 / scale, h = 480 / scale;
    for (int pct = 1; pct <= 4; pct++) {
        memset(vga, 80, sizeof vga);
        int pixels = (512 * 384 * pct + 50) / 100;
        for (int j = 0; j < pixels; j++)
            vga[(191 + j / side[pct - 1]) * 640 + 273 + j % side[pct - 1]] = 160;
        uint8_t reduced[W * H];
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int sum = 0;
                for (int dy = 0; dy < scale; dy++)
                    for (int dx = 0; dx < scale; dx++)
                        sum += vga[(y * scale + dy) * 640 + x * scale + dx];
                reduced[y * w + x] = (sum + scale * scale / 2) / (scale * scale);
            }
        }
        int first = 0;
        for (int s = 10; s <= 95; s++) {
            roi_config_t c = default_config();
            c.sensitivity = s;
            roi_detector_t d;
            assert(roi_init(&d, w, h, background, &c));
            memset(frame, 80, w * h);
            roi_update(&d, frame, 0);
            bool hit = roi_update(&d, reduced, 1500).state == ROI_CONFIRM;
            assert(roi_update(&d, reduced, 1750).triggered == hit);
            assert(!first || hit);
            if (!first && hit)
                first = s;
        }
        printf("%dx%d，%d%% 最低触发灵敏度 %d\n", w, h, pct, first);
        const int expected[][4] = {{82, 65, 46, 26}, {82, 65, 43, 29}};
        assert(first == expected[scale == 8][pct - 1]);
        assert(pct < 3 || first <= 50);
    }
}

static void gain_frame(int w, int h, int percent)
{
    // 暗背景与高光混合，亮区先越过目标阈值，也会先饱和。
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int base = 22 + x * 20 / w;
            if (x >= w / 4 && x < w / 2)
                base = 90 + 155 * y / h;
            int value = base * percent / 100;
            frame[y * w + x] = value > 255 ? 255 : value;
        }
    }
}

static void gains(int w, int h)
{
    const int sensitivities[] = {30, 50, 70, 95};
    for (int s = 0; s < 4; s++) {
        roi_config_t c = default_config();
        c.sensitivity = sensitivities[s];
        for (int percent = 50; percent <= 200; percent += 5) {
            for (int steps = 1; steps <= 8; steps *= 2) {
                roi_detector_t d;
                assert(roi_init(&d, w, h, background, &c));
                for (int n = 0; n <= steps + 6; n++) {
                    int gain = n < steps ? 100 + (percent - 100) * n / steps : percent;
                    gain_frame(w, h, gain);
                    roi_result_t r = roi_update(&d, frame, n * 1500);
                    if (r.state != ROI_PATROL || r.triggered)
                        fprintf(stderr, "%dx%d，灵敏度 %d，增益 %d%%，%d 步，第 %d 帧，变化 %.2f%%\n",
                                w, h, c.sensitivity, percent, steps, n, r.changed_ratio * 100);
                    assert(r.state == ROI_PATROL && !r.triggered);
                }
            }
        }
    }
}

static void clipped_highlights(int w, int h)
{
    // 只有反光区越过阈值，暗部和饱和区都不能估计曝光，按原始差值触发。
    roi_config_t c = default_config();
    c.sensitivity = 95;
    for (int reverse = 0; reverse < 2; reverse++) {
        roi_detector_t d;
        assert(roi_init(&d, w, h, background, &c));
        for (int n = 0; n < 4; n++) {
            bool bright = (n == 0) == reverse;
            for (int i = 0; i < w * h; i++)
                frame[i] = i % w < w / 4 ? (bright ? 255 : 150) : (bright ? 6 : 3) + (i + n) % 3;
            roi_result_t r = roi_update(&d, frame, n * 1500);
            assert(!r.light_change && r.triggered == (n == 2));
            if (n == 1)
                assert(r.state == ROI_CONFIRM && r.changed_ratio == 0.1875f);
        }
    }
}

static void saturated_roi(int w, int h)
{
    // 框外仅亮带两端有中间调，面积不足以证明整体变化。
    const int percent[] = {100, 148, 197, 197};
    roi_config_t c = default_config();
    roi_detector_t d;
    assert(roi_init(&d, w, h, background, &c));
    for (int n = 0; n < 4; n++) {
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int base = x > w / 4 && x < w / 2 ? 120 + y * 60 / h : 8;
                int value = base * percent[n] / 100;
                frame[y * w + x] = value > 255 ? 255 : value;
            }
        }
        roi_result_t r = roi_update(&d, frame, n * 1500);
        assert(!r.light_change && r.triggered == (n == 2));
        if (n == 1)
            assert(r.state == ROI_CONFIRM && r.changed_ratio == (float)(w / 4 - 1) / (d.right - d.left));
    }
}

static void partial_shadow_target(int w, int h)
{
    // 强光突变时小目标与局部阴影不可区分，开关灯判据优先。
    roi_config_t c = default_config();
    roi_detector_t d;
    assert(roi_init(&d, w, h, background, &c));
    memset(frame, 90, w * h);
    roi_update(&d, frame, 0);
    memset(frame, 160, w * h);
    for (int y = d.top; y < d.bottom; y++)
        memset(frame + y * w + d.left, 105, w / 20);
    roi_result_t r = roi_update(&d, frame, 1500);
    assert(r.state == ROI_PATROL && r.light_change && r.changed_ratio == 0.0625f);
    r = roi_update(&d, frame, 3000);
    assert(r.state == ROI_PATROL && !r.light_change && r.changed_ratio == 0);
}

static void draw_reference(const roi_detector_t *d, int bands, int sign, int offset)
{
    for (int y = 0; y < d->height; y++) {
        for (int x = 0; x < d->width; x++) {
            bool blocked = y < d->top || (bands >= 2 && y >= d->bottom) || (bands == 3 && x < d->left);
            frame[y * d->width + x] = 100 + sign * (blocked ? 50 : offset);
        }
    }
}

static void blocked_reference(int w, int h)
{
    for (int bands = 1; bands <= 3; bands++) {
        for (int sign = -1; sign <= 1; sign += 2) {
            roi_config_t c = default_config();
            roi_detector_t d;
            assert(roi_init(&d, w, h, background, &c));
            memset(frame, 100, w * h);
            roi_update(&d, frame, 0);
            draw_reference(&d, bands, sign, 0);
            roi_result_t r = roi_update(&d, frame, 1500);
            assert(r.state == ROI_PATROL && r.changed_ratio == 0);
            for (int y = d.top; y < d.bottom; y++)
                memset(frame + y * w + d.left, 100 + sign * 80, (d.right - d.left) / 2);
            r = roi_update(&d, frame, 3000);
            // 只有三条带时，框外同向变化超过六成，半框目标也足以越过均值门槛。
            assert(r.changed_ratio == 0.5f && r.light_change == (bands == 3));
            assert(r.state == (bands == 3 ? ROI_PATROL : ROI_CONFIRM));
            assert(roi_update(&d, frame, 3000 + r.next_ms).triggered == (bands != 3));

            // 人影、整体曝光改变和小目标也可能在同一次巡检中出现。
            assert(roi_init(&d, w, h, background, &c));
            memset(frame, 100, w * h);
            roi_update(&d, frame, 0);
            draw_reference(&d, bands, sign, 20);
            for (int y = d.top; y < d.bottom; y++)
                memset(frame + y * w + d.left, 100 + sign * 80, (d.right - d.left) / 32);
            r = roi_update(&d, frame, 1500);
            assert(r.state == ROI_PATROL && r.light_change && r.changed_ratio == 0.03125f);
            r = roi_update(&d, frame, 3000);
            assert(r.state == ROI_PATROL && !r.light_change && r.changed_ratio == 0);
        }
    }
}

static void gain_with_motion(int w, int h)
{
    const int sizes[] = {3, 30, 45, 60};
    // 同向目标易随开关灯一起学入，反向目标能抵消整框的亮度跳变。
    // 后两列是四种受测面积中最小能触发的百分比，0 表示均不触发。
    const struct { int gain, dark, bright; } cases[] = {
        {50, 0, 45}, {80, 0, 30}, {90, 3, 3}, {100, 3, 3},
        {110, 3, 3}, {120, 30, 0}, {150, 45, 0}, {200, 45, 0},
    };
    roi_config_t c = default_config();
    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        for (size_t g = 0; g < sizeof cases / sizeof cases[0]; g++) {
            for (int sign = -1; sign <= 1; sign += 2) {
                roi_detector_t d;
                assert(roi_init(&d, w, h, background, &c));
                memset(frame, 100, w * h);
                roi_update(&d, frame, 0);
                memset(frame, cases[g].gain, w * h);
                int width = d.right - d.left;
                int area = width * (d.bottom - d.top);
                int pixels = (area * sizes[i] + 50) / 100;
                int target = cases[g].gain == 100 ? (sign > 0 ? 180 : 50) : (sign > 0 ? 245 : 5);
                for (int j = 0; j < pixels; j++)
                    frame[(d.top + j / width) * w + d.left + j % width] = target;
                roi_result_t r = roi_update(&d, frame, 1500);
                int first = sign > 0 ? cases[g].bright : cases[g].dark;
                bool rebuild = !first || sizes[i] < first;
                assert(r.state == (rebuild ? ROI_PATROL : ROI_CONFIRM));
                assert(r.light_change == rebuild && r.changed_ratio == (float)pixels / area);
                r = roi_update(&d, frame, 1500 + r.next_ms);
                assert(r.triggered == !rebuild);
                if (rebuild)
                    assert(r.state == ROI_PATROL && r.changed_ratio == 0);
            }
        }
    }
}

static void slow_entry(int bright, int dark, bool target)
{
    // 每次只多露出 1/64 框，需保留前几帧的差异才能超过默认面积阈值。
    roi_config_t c = default_config();
    roi_detector_t d;
    assert(roi_init(&d, 80, 60, background, &c));
    for (int n = 0; n < 10; n++) {
        int gain = n == 0 ? 100 : n % 2 ? bright : dark;
        for (int i = 0; i < 80 * 60; i++) {
            int x = i % 80, y = i / 80;
            bool covered = target && x >= 8 && x < 8 + n && y >= 6 && y < 54;
            int base = covered ? 40 : 80 + i * 7 % 21;
            frame[i] = (base * gain + 50) / 100;
        }
        roi_result_t r = roi_update(&d, frame, n * 1500);
        if (!target || n < 2)
            assert(r.state == ROI_PATROL && !r.triggered);
        if (r.triggered)
            return;
    }
    assert(!target);
}

static void missing_reference(bool full)
{
    roi_config_t c = default_config();
    if (full) {
        c.x = c.y = 0;
        c.w = c.h = 1000;
    }
    roi_detector_t d;
    assert(roi_init(&d, 80, 60, background, &c));
    for (int n = 0; n < 3; n++) {
        for (int y = 0; y < 60; y++) {
            for (int x = 0; x < 80; x++) {
                bool inside = x >= d.left && x < d.right && y >= d.top && y < d.bottom;
                bool platform = x < (full ? 43 : 44);
                frame[y * 80 + x] = !inside ? 12 : platform ? (n ? 68 : 110) : 35;
            }
        }
        assert(roi_update(&d, frame, n * 1500).triggered == (n == 2));
    }
}

static void mixed_light(bool gamma)
{
    // 顶灯给两块都加 45；gamma=0.6 的两组灰度预先取整，避免测试依赖数学库。
    const int levels[][2][2] = {{{160, 30}, {205, 75}}, {{180, 35}, {207, 77}}};
    roi_config_t c = default_config();
    roi_detector_t d;
    assert(roi_init(&d, 80, 60, background, &c));
    for (int n = 0; n < 5; n++) {
        for (int i = 0; i < 80 * 60; i++)
            frame[i] = levels[gamma][n != 0][i % 80 >= 36];
        roi_result_t r = roi_update(&d, frame, n * 1500);
        assert(r.state == ROI_PATROL && !r.triggered);
    }
}

static void reference_area(void)
{
    // 左侧分别留 2.5% 和 5% 作参考。参考区和框内 20 列同向变亮 50 级，
    // 前者应只数这 20 列，后者有足够证据补偿，数的是剩下的列。
    for (int margin = 2; margin <= 4; margin += 2) {
        roi_config_t c = default_config();
        c.x = margin * 1000 / 80;
        c.w = 1000 - c.x;
        c.y = 0;
        c.h = 1000;
        roi_detector_t d;
        assert(roi_init(&d, 80, 60, background, &c));
        memset(frame, 100, 80 * 60);
        roi_update(&d, frame, 0);
        for (int y = 0; y < 60; y++)
            memset(frame + y * 80, 150, margin + 20);
        roi_result_t r = roi_update(&d, frame, 1500);
        assert(r.state == ROI_CONFIRM && r.changed_ratio == (margin == 2 ? 20.0f / 78 : 56.0f / 76));
        assert(roi_update(&d, frame, 1750).triggered);
    }
}

static void gain_boundary(void)
{
    // 背景为 128，变化 24 和 26 级恰好分别对应 12/64 和 13/64。
    for (int sign = -1; sign <= 1; sign += 2) {
        for (int step = 24; step <= 26; step += 2) {
            roi_config_t c = default_config();
            roi_detector_t d;
            assert(roi_init(&d, 80, 60, background, &c));
            memset(frame, 128, 80 * 60);
            roi_update(&d, frame, 0);
            memset(frame, 128 + sign * step, 80 * 60);
            for (int y = 6; y < 54; y++)
                memset(frame + y * 80 + 8, 128 + sign * 80, 2);
            roi_result_t r = roi_update(&d, frame, 1500);
            assert(r.changed_ratio == 0.03125f && r.light_change == (step == 26));
            assert(r.state == (step == 24 ? ROI_CONFIRM : ROI_PATROL));
            assert(roi_update(&d, frame, 1500 + r.next_ms).triggered == (step == 24));
        }
    }
}

// 背景必须随比例一起调整；只靠 1/8 平滑时，连续小幅变化会累积成一次「开关灯」。
static void background_follows_gain(void)
{
    roi_config_t c = default_config();
    roi_detector_t d;
    assert(roi_init(&d, 80, 60, background, &c));
    memset(frame, 100, 80 * 60);
    roi_update(&d, frame, 0);
    memset(frame, 115, 80 * 60);
    assert(roi_update(&d, frame, 1500).light_change);
    assert(!roi_update(&d, frame, 3000).light_change);

    const int steps[][3] = {{114, 130, 190}, {88, 77, 27}};
    for (int i = 0; i < 2; i++) {
        assert(roi_init(&d, 80, 60, background, &c));
        memset(frame, 100, 80 * 60);
        roi_update(&d, frame, 0);
        memset(frame, steps[i][0], 80 * 60);
        assert(roi_update(&d, frame, 1500).state == ROI_PATROL);
        memset(frame, steps[i][1], 80 * 60);
        for (int y = 6; y < 54; y++)
            memset(frame + y * 80 + 30, steps[i][2], 4);
        assert(roi_update(&d, frame, 3000).state == ROI_CONFIRM);
        assert(roi_update(&d, frame, 3250).triggered);
    }
}

// 背景为 128，亮度变化 8 和 10 级对应 4/64 和 5/64，只有后者提示曝光调整。
static void light_notice_boundary(void)
{
    for (int step = 8; step <= 10; step += 2) {
        roi_config_t c = default_config();
        roi_detector_t d;
        assert(roi_init(&d, 80, 60, background, &c));
        memset(frame, 128, 80 * 60);
        roi_update(&d, frame, 0);
        memset(frame, 128 + step, 80 * 60);
        roi_result_t r = roi_update(&d, frame, 1500);
        assert(r.state == ROI_PATROL && r.light_change == (step == 10));
    }
}

int main(void)
{
    background_follows_gain();
    light_notice_boundary();
    gain_boundary();
    reference_area();
    slow_entry(108, 96, true);
    slow_entry(110, 90, false);
    slow_entry(110, 90, true);
    missing_reference(true);
    missing_reference(false);
    mixed_light(false);
    mixed_light(true);
    activity();
    lights();
    uneven_lights();
    simultaneous_motion();
    drift_and_noise();
    threshold_endpoints();
    small_targets();
    ripples();
    sensitivity();
    configuration();
    scaled_targets(4);
    scaled_targets(8);
    for (int scale = 4; scale <= 8; scale *= 2) {
        gains(640 / scale, 480 / scale);
        gain_with_motion(640 / scale, 480 / scale);
        blocked_reference(640 / scale, 480 / scale);
        clipped_highlights(640 / scale, 480 / scale);
        partial_shadow_target(640 / scale, 480 / scale);
        saturated_roi(640 / scale, 480 / scale);
    }
}
