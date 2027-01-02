/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "cam_hal.h"
#include "board_pins.h"
#include "jpeg_frame.h"
#include "esp_camera.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "jpeg_decoder.h"
#include "sdkconfig.h"

#if !CONFIG_SCCB_HARDWARE_I2C_PORT1
#error "相机 SCCB 必须使用 I2C1，I2C0 留给 OLED"
#endif

typedef struct {
    uint32_t work[1024];
    uint8_t rgb[CAM_GRAY_SIZE * 3];
} decoder_t;

enum { FRAME_BUFFERS = 2 };

static decoder_t *decoder;
static sensor_t *sensor;
static SemaphoreHandle_t lock;
static framesize_t current;
static int discard;
static const char *model = "未知";

const char *cam_hal_model(void)
{
    return model;
}

esp_err_t cam_hal_init(bool ov5640_low_heat)
{
    if (lock)
        return ESP_ERR_INVALID_STATE;
    const camera_config_t cfg = {
        .pin_pwdn = CAM_PWDN, .pin_reset = CAM_RESET, .pin_xclk = CAM_XCLK,
        .pin_sccb_sda = CAM_SIOD, .pin_sccb_scl = CAM_SIOC,
        .pin_d7 = CAM_Y9, .pin_d6 = CAM_Y8, .pin_d5 = CAM_Y7, .pin_d4 = CAM_Y6,
        .pin_d3 = CAM_Y5, .pin_d2 = CAM_Y4, .pin_d1 = CAM_Y3, .pin_d0 = CAM_Y2,
        .pin_vsync = CAM_VSYNC, .pin_href = CAM_HREF, .pin_pclk = CAM_PCLK,
        .xclk_freq_hz = 20000000, .pixel_format = PIXFORMAT_JPEG,
        .frame_size = FRAMESIZE_XGA, .jpeg_quality = CONFIG_XIAO_SHELL_SENSE_JPEG_QUALITY,
        .fb_count = FRAME_BUFFERS, .fb_location = CAMERA_FB_IN_PSRAM, .grab_mode = CAMERA_GRAB_LATEST,
    };
    lock = xSemaphoreCreateMutex();
    if (!lock)
        return ESP_ERR_NO_MEM;
    esp_err_t err = ESP_ERR_NO_MEM;
    decoder = heap_caps_malloc(sizeof *decoder, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!decoder)
        goto fail;
    err = esp_camera_init(&cfg);
    if (err != ESP_OK)
        goto fail;
    sensor = esp_camera_sensor_get();
    if (sensor) {
        current = sensor->status.framesize;
        switch (sensor->id.PID) {
        case OV2640_PID:
            model = "OV2640";
            break;
        case OV3660_PID:
            model = "OV3660";
            // Seeed 推流示例：这批镜头默认上下颠倒。
            if (sensor->set_vflip(sensor, 1))
                err = ESP_FAIL;
            break;
        case OV5640_PID:
            model = "OV5640";
            if (ov5640_low_heat && sensor->set_reg(sensor, 0x302c, 0xc0, 0))
                err = ESP_FAIL;
            break;
        }
    } else {
        err = ESP_FAIL;
    }
    if (err == ESP_OK)
        return ESP_OK;
    esp_camera_deinit();
    sensor = NULL;
fail:
    heap_caps_free(decoder);
    decoder = NULL;
    vSemaphoreDelete(lock);
    lock = NULL;
    return err;
}

static esp_err_t switch_size(framesize_t target)
{
    if (current == target)
        return ESP_OK;
    // 写寄存器失败时传感器可能已部分切换，下一次不能复用旧状态。
    current = FRAMESIZE_INVALID;
    if (sensor->set_framesize(sensor, target))
        return ESP_FAIL;
    current = target;
    discard = FRAME_BUFFERS;
    return ESP_OK;
}

static esp_err_t capture(framesize_t target, cam_consumer_t consume, void *context)
{
    if (switch_size(target) != ESP_OK)
        return ESP_FAIL;
    unsigned width = resolution[target].width, height = resolution[target].height;
    for (int attempt = 0; attempt < 6; ++attempt) {
        camera_fb_t *fb = esp_camera_fb_get();
        if (!fb)
            return ESP_ERR_TIMEOUT;
        // esp_camera_fb_get 用当前配置回填宽高，不能据此辨别切换前已入队的帧。
        bool match = !discard && fb->format == PIXFORMAT_JPEG &&
                     jpeg_frame_matches(fb->buf, fb->len, width, height);
        if (discard)
            --discard;
        esp_err_t result = match ? consume(fb->buf, fb->len, context) : ESP_FAIL;
        esp_camera_fb_return(fb);
        if (match)
            return result;
    }
    return ESP_ERR_INVALID_RESPONSE;
}

esp_err_t cam_hal_frame(cam_size_t size, cam_consumer_t consume, void *context)
{
    if (!lock)
        return ESP_ERR_INVALID_STATE;
    if (!consume || (size != CAM_VGA && size != CAM_XGA))
        return ESP_ERR_INVALID_ARG;
    if (xSemaphoreTake(lock, pdMS_TO_TICKS(1000)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    esp_err_t err = capture(size == CAM_XGA ? FRAMESIZE_XGA : FRAMESIZE_VGA, consume, context);
    // 冷却期内就让 VGA 曝光收敛；切回失败不改变本次归档结果。
    if (size == CAM_XGA && switch_size(FRAMESIZE_VGA) != ESP_OK)
        ESP_LOGW("cam_hal", "抓拍后切回 VGA 失败，下次取帧重试");
    xSemaphoreGive(lock);
    return err;
}

typedef struct {
    uint8_t *out;
    uint32_t *elapsed;
} gray_request_t;

static esp_err_t decode(const uint8_t *jpeg, size_t length, void *context)
{
    gray_request_t *request = context;
    esp_jpeg_image_cfg_t cfg = {
        .indata = (uint8_t *)jpeg, .indata_size = length,
        .outbuf = decoder->rgb, .outbuf_size = sizeof decoder->rgb,
        .out_format = JPEG_IMAGE_FORMAT_RGB888, .out_scale = JPEG_IMAGE_SCALE_1_8,
        .advanced.working_buffer = decoder->work,
        .advanced.working_buffer_size = sizeof decoder->work,
    };
    esp_jpeg_image_output_t image;
    int64_t start = esp_timer_get_time();
    esp_err_t err = esp_jpeg_decode(&cfg, &image);
    if (err != ESP_OK)
        return err;
    if (image.width != CAM_GRAY_W || image.height != CAM_GRAY_H)
        return ESP_ERR_INVALID_SIZE;
    for (size_t i = 0; i < CAM_GRAY_SIZE; ++i) {
        const uint8_t *rgb = decoder->rgb + i * 3;
        request->out[i] = (77 * rgb[0] + 150 * rgb[1] + 29 * rgb[2] + 128) >> 8;
    }
    if (request->elapsed)
        *request->elapsed = esp_timer_get_time() - start;
    return ESP_OK;
}

esp_err_t cam_hal_gray(uint8_t gray[CAM_GRAY_SIZE], uint32_t *decode_us)
{
    if (!gray)
        return ESP_ERR_INVALID_ARG;
    gray_request_t request = { gray, decode_us };
    return cam_hal_frame(CAM_VGA, decode, &request);
}
