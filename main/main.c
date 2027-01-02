/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "net/settings.h"
#include "net/time_sync.h"
#include "net/wifi_mgr.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "hal/boot_key.h"
#include "hal/cam_hal.h"
#include "hal/oled_hal.h"
#include "hal/sd_storage.h"
#include "roi_detector.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "sdkconfig.h"
#include <inttypes.h>

enum { TEST_SECONDS = 5, CLIP_FPS = CONFIG_XIAO_SHELL_SENSE_CLIP_FPS };

static const char *TAG = "XIAO-Shell-Sense";
static uint32_t photos;
static bool display;
static QueueHandle_t captures;

static void boot_pressed(boot_action_t action)
{
    if (action == BOOT_SHORT) {
        if (!captures || xQueueSend(captures, &action, 0) != pdPASS)
            ESP_LOGW(TAG, "抓拍队列不可用或已满");
        return;
    }
    esp_err_t err = settings_clear_wifi();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "清除 Wi-Fi 失败，不重启：%s", esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "BOOT 已清除 Wi-Fi，即将重启，按键栈最小余量 %u 字节",
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
    esp_restart();
}

static void settings_changed(uint32_t changes)
{
    app_settings_t settings;
    settings_read(&settings);
    if ((changes & SETTINGS_TIME) && time_sync_set_zone(settings.timezone) != ESP_OK)
        ESP_LOGW(TAG, "更新时区失败");
    if ((changes & SETTINGS_WIFI) &&
        wifi_mgr_configure(settings.wifi_ssid, settings.wifi_password) != ESP_OK)
        ESP_LOGW(TAG, "更新 Wi-Fi 失败");
}

static void memory_status(void)
{
    ESP_LOGI(TAG, "内部 RAM 剩余 %u 字节，最低 %u 字节",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
}

static void network_changed(const wifi_mgr_status_t *status)
{
    if (time_sync_network(status->online) != ESP_OK)
        ESP_LOGW(TAG, "更新校时服务失败");
    memory_status();
}

static void show(const char *state)
{
    if (!display)
        return;
    sd_storage_status_t storage = {0};
    sd_storage_status(&storage);
    wifi_mgr_status_t network;
    wifi_mgr_status(&network);
    status_values_t values = {
        .state = state, .address = network.online ? network.ip :
                                   network.ap ? network.ap_ssid : "OFFLINE", .today = photos,
        .sd = storage.sd, .free_bytes = storage.free_bytes,
    };
    esp_err_t err = oled_hal_show(&values);
    if (err != ESP_OK) {
        display = false;
        ESP_LOGW(TAG, "停止刷新 OLED：%s", esp_err_to_name(err));
    }
}

static esp_err_t save(const uint8_t *jpeg, size_t length, void *context)
{
    struct tm local;
    return sd_storage_snapshot(jpeg, length, time_sync_local(&local), context);
}

static void snapshot(void)
{
    char relative[STORAGE_PATH_SIZE];
    esp_err_t err = cam_hal_frame(CAM_XGA, save, relative);
    if (err == ESP_OK) {
        ++photos;
        ESP_LOGI(TAG, "XGA 抓拍成功：%s", *relative ? relative : "PSRAM");
    } else {
        ESP_LOGE(TAG, "XGA 取帧或归档失败：%s", esp_err_to_name(err));
    }
}

static esp_err_t append(const uint8_t *jpeg, size_t length, void *context)
{
    int64_t *start = context;
    if (!*start)
        *start = esp_timer_get_time();
    return sd_storage_clip_append(jpeg, length);
}

static void record(void)
{
    struct tm local;
    esp_err_t err = sd_storage_clip_begin(time_sync_local(&local));
    if (err == ESP_ERR_NOT_SUPPORTED) {
        ESP_LOGI(TAG, "PSRAM 模式，跳过 AVI 自检");
        return;
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "创建 AVI 失败：%s", esp_err_to_name(err));
        return;
    }
    show("REC");
    int64_t start = 0;
    unsigned frames = 0;
    ESP_LOGI(TAG, "开始 VGA 录像自检：%d 秒，目标 %d 帧/秒", TEST_SECONDS, CLIP_FPS);
    do {
        err = cam_hal_frame(CAM_VGA, append, &start);
        if (err != ESP_OK) {
            esp_err_t aborted = sd_storage_clip_abort();
            ESP_LOGE(TAG, "录像第 %u 帧失败：%s，放弃分片：%s", frames + 1,
                     esp_err_to_name(err), esp_err_to_name(aborted));
            return;
        }
        // 以第一帧到达为起点，分辨率切换和开文件的时间不计入 AVI。
        ++frames;
        int64_t remaining = start + frames * (1000000 / CLIP_FPS) - esp_timer_get_time();
        if (remaining > 0)
            vTaskDelay(pdMS_TO_TICKS(remaining / 1000));
    } while (frames < TEST_SECONDS * CLIP_FPS && esp_timer_get_time() - start < TEST_SECONDS * 1000000);

    char relative[STORAGE_PATH_SIZE];
    uint32_t ms = (esp_timer_get_time() - start) / 1000;
    err = sd_storage_clip_finish(ms, relative);
    if (err == ESP_OK)
        ESP_LOGI(TAG, "VGA 录像成功：%u 帧，%" PRIu32 " ms，%s", frames, ms, relative);
    else
        ESP_LOGE(TAG, "AVI 封尾或归档失败：%s", esp_err_to_name(err));
}

static void wait_for_frame(roi_detector_t *detector, TickType_t start, uint32_t interval_ms)
{
    TickType_t ticks = pdMS_TO_TICKS(interval_ms);
    TickType_t elapsed = xTaskGetTickCount() - start;
    // 已超时也要让空闲任务有机会喂看门狗。
    TickType_t wait = ticks > elapsed ? ticks - elapsed : 1;
    boot_action_t action;
    if (!captures) {
        vTaskDelay(wait);
    } else if (xQueueReceive(captures, &action, wait) == pdPASS) {
        ESP_LOGI(TAG, "BOOT 短按抓拍");
        snapshot();
        roi_reset_background(detector);
        show(detector->state == ROI_COOLDOWN ? "COOL" : "SCAN");
    }
}

static void patrol(const app_settings_t *settings)
{
    uint8_t *gray = heap_caps_malloc(CAM_GRAY_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint16_t *background = heap_caps_malloc(CAM_GRAY_SIZE * sizeof *background,
                                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    roi_config_t config = {
        .x = settings->roi.x, .y = settings->roi.y, .w = settings->roi.w, .h = settings->roi.h,
        .sensitivity = settings->detect_sensitivity,
        .confirm_frames = CONFIG_XIAO_SHELL_SENSE_CONFIRM_FRAMES,
        .patrol_ms = CONFIG_XIAO_SHELL_SENSE_PATROL_MS,
        .confirm_ms = CONFIG_XIAO_SHELL_SENSE_CONFIRM_MS,
        .cooldown_ms = settings->cooldown_s * 1000,
    };
    roi_detector_t detector;
    if (!gray || !roi_init(&detector, CAM_GRAY_W, CAM_GRAY_H, background, &config)) {
        heap_caps_free(gray);
        heap_caps_free(background);
        ESP_LOGE(TAG, "巡检缓冲或参数初始化失败");
        show("ERR");
        return;
    }
    const char *states[] = {"PATROL", "CONFIRM", "CAPTURE", "COOL"};
    roi_state_t previous = ROI_PATROL;
    bool failed = false, first = true, light = false;
    show("SCAN");
    for (;;) {
        uint32_t decode_us;
        TickType_t start = xTaskGetTickCount();
        esp_err_t err = cam_hal_gray(gray, &decode_us);
        if (err != ESP_OK) {
            if (!failed)
                ESP_LOGE(TAG, "巡检取帧或解码失败：%s", esp_err_to_name(err));
            failed = true;
            wait_for_frame(&detector, start, config.patrol_ms);
            continue;
        }
        if (failed) {
            ESP_LOGI(TAG, "巡检取帧与解码恢复");
            failed = false;
        }
        if (first) {
            uint32_t sum = 0;
            for (size_t i = 0; i < CAM_GRAY_SIZE; ++i)
                sum += gray[i];
            ESP_LOGI(TAG, "灰度自检成功：%dx%d，%" PRIu32 " us，均值 %" PRIu32,
                     CAM_GRAY_W, CAM_GRAY_H, decode_us, sum / CAM_GRAY_SIZE);
            ESP_LOGI(TAG, "巡检 PATROL，间隔 %" PRIu32 " ms，任务栈最小余量 %u 字节",
                     config.patrol_ms, (unsigned)uxTaskGetStackHighWaterMark(NULL));
            memory_status();
            first = false;
        }
        int64_t compare_start = esp_timer_get_time();
        roi_result_t result = roi_update(&detector, gray, compare_start / 1000);
        if (result.light_change && !light)
            ESP_LOGI(TAG, "巡检判为光照变化，已更新背景");
        light = result.light_change;
        if (result.state != previous) {
            if (result.state == ROI_CONFIRM || result.triggered)
                ESP_LOGI(TAG, "巡检 %s -> %s，变化面积 %.2f%%，比较 %" PRId64 " us",
                         states[previous], states[result.state], result.changed_ratio * 100,
                         esp_timer_get_time() - compare_start);
            else
                ESP_LOGI(TAG, "巡检 %s -> %s", states[previous], states[result.state]);
            if (result.state == ROI_PATROL)
                show("SCAN");
            previous = result.state;
        }
        if (result.triggered) {
            snapshot();
            roi_capture_done(&detector, esp_timer_get_time() / 1000);
            previous = ROI_COOLDOWN;
            ESP_LOGI(TAG, "巡检 CAPTURE -> COOL，冷却 %" PRIu32 " ms", config.cooldown_ms);
            show("COOL");
            result.next_ms = config.cooldown_ms;
        }
        // 冷却从抓拍结束起算，短按唤醒后由检测器算剩余时间。
        if (previous == ROI_COOLDOWN)
            start = xTaskGetTickCount();
        wait_for_frame(&detector, start, result.next_ms);
    }
}

static void verify(void *arg)
{
    esp_err_t err = settings_init(settings_changed);
    if (err != ESP_OK)
        ESP_LOGE(TAG, "参数初始化或清理过期覆盖失败：%s", esp_err_to_name(err));
    else
        ESP_LOGI(TAG, "参数服务已启动");

    app_settings_t settings;
    settings_read(&settings);
    err = esp_netif_init();
    if (err == ESP_OK)
        err = esp_event_loop_create_default();
    if (err == ESP_OK) {
        if (time_sync_init(settings.timezone, NULL) != ESP_OK)
            ESP_LOGW(TAG, "校时初始化失败，使用开机时间归档");
        err = wifi_mgr_init(settings.wifi_ssid, settings.wifi_password, network_changed);
    }
    if (err != ESP_OK)
        ESP_LOGW(TAG, "网络启动失败：%s", esp_err_to_name(err));

    captures = xQueueCreate(4, sizeof(boot_action_t));
    if (!captures)
        ESP_LOGW(TAG, "抓拍队列初始化失败，保留长按清除 Wi-Fi");
    err = boot_key_start(boot_pressed);
    if (err != ESP_OK)
        ESP_LOGW(TAG, "BOOT 键启动失败：%s", esp_err_to_name(err));

    err = oled_hal_init();
    display = err == ESP_OK;
    if (display || err == ESP_ERR_NOT_FOUND)
        ESP_LOGI(TAG, "OLED：%s", display ? "SSD1306 0x3C" : "未检测到，跳过");
    else
        ESP_LOGW(TAG, "OLED 初始化失败：%s", esp_err_to_name(err));

    err = sd_storage_init();
    if (err != ESP_OK)
        ESP_LOGW(TAG, "存储初始化异常：%s", esp_err_to_name(err));
    sd_storage_status_t storage;
    if (sd_storage_status(&storage) == ESP_OK)
        ESP_LOGI(TAG, "存储 %s，总计 %" PRIu64 " KiB，剩余 %" PRIu64 " KiB",
                 storage.sd ? "SD" : "PSRAM", storage.total_bytes / 1024, storage.free_bytes / 1024);
    else
        ESP_LOGE(TAG, "相册不可用");

    err = cam_hal_init(settings.ov5640_low_heat != 0);
    ESP_LOGI(TAG, "相机 %s：%s，PSRAM %u KiB，剩余 %u KiB",
             cam_hal_model(), esp_err_to_name(err), (unsigned)(esp_psram_get_size() / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
    if (err == ESP_OK) {
        snapshot();
        record();
        patrol(&settings);
    } else {
        ESP_LOGE(TAG, "相机初始化失败，跳过影像自检与巡检，保留参数服务");
        show("ERR");
    }
    vTaskDelete(NULL);
}

void app_main(void)
{
    // 默认主任务仅 3584 字节，配置解析、FatFs、解码和日志使用独立任务栈。
    if (xTaskCreate(verify, "verify", 12288, NULL, 4, NULL) != pdPASS)
        ESP_LOGE(TAG, "无法启动点亮任务");
}
