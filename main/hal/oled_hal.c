/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "oled_hal.h"
#include "board_pins.h"
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <string.h>

enum { ADDRESS = 0x3c, TIMEOUT_MS = 60 };
static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t screen;
static SemaphoreHandle_t lock;
static uint8_t frame[1 + 128 * 8] = {0x40};

// 自绘 8×8 字格，逐行保存中间的 5×7 笔画，留出字间空白。
static const uint8_t glyphs[95][7] = {
    // 空格至 /
    {0}, {4,4,4,4,4,0,4}, {10,10,10}, {10,10,31,10,31,10,10},
    {4,15,20,14,5,30,4}, {17,21,2,4,8,21,17}, {12,18,20,8,21,18,13}, {4,4,8},
    {2,4,8,8,8,4,2}, {8,4,2,2,2,4,8}, {0,4,21,14,21,4}, {0,4,4,31,4,4},
    {0,0,0,0,0,4,8}, {0,0,0,31}, {0,0,0,0,0,6,6}, {1,2,2,4,8,8,16},
    // 0 至 ?
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30},
    {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30}, {6,8,16,30,17,17,14}, {31,1,2,4,4,8,8},
    {14,17,17,14,17,17,14}, {14,17,17,15,1,2,12}, {0,6,6,0,6,6}, {0,6,6,0,6,4,8},
    {1,2,4,8,4,2,1}, {0,0,31,0,31}, {16,8,4,2,4,8,16}, {14,17,1,2,4,0,4},
    // @ 至 O
    {14,17,23,21,23,16,15}, {4,10,17,17,31,17,17}, {30,17,17,30,17,17,30}, {15,16,16,16,16,16,15},
    {28,18,17,17,17,18,28}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16}, {14,17,16,23,17,17,15},
    {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14}, {7,2,2,2,2,18,12}, {17,18,20,24,20,18,17},
    {16,16,16,16,16,16,31}, {17,27,21,21,17,17,17}, {17,25,25,21,19,19,17}, {14,17,17,17,17,17,14},
    // P 至 _
    {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17}, {15,16,16,14,1,1,30},
    {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14}, {17,17,17,17,10,10,4}, {17,17,17,21,21,27,17},
    {17,17,10,4,10,17,17}, {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31}, {14,8,8,8,8,8,14},
    {16,8,8,4,2,2,1}, {14,2,2,2,2,2,14}, {4,10,17}, {0,0,0,0,0,0,31},
    // 反引号至 o
    {8,4,2}, {0,0,14,1,15,17,15}, {16,16,30,17,17,17,30}, {0,0,15,16,16,16,15},
    {1,1,15,17,17,17,15}, {0,0,14,17,31,16,14}, {3,4,14,4,4,4,4}, {0,0,15,17,15,1,14},
    {16,16,30,17,17,17,17}, {4,0,12,4,4,4,14}, {2,0,6,2,2,18,12}, {16,16,18,20,24,20,18},
    {12,4,4,4,4,4,14}, {0,0,26,21,21,21,21}, {0,0,30,17,17,17,17}, {0,0,14,17,17,17,14},
    // p 至 ~
    {0,0,30,17,30,16,16}, {0,0,15,17,15,1,1}, {0,0,22,25,16,16,16}, {0,0,15,16,14,1,30},
    {0,8,30,8,8,9,6}, {0,0,17,17,17,17,15}, {0,0,17,17,10,10,4}, {0,0,17,17,21,21,10},
    {0,0,17,10,4,10,17}, {0,0,17,17,15,1,14}, {0,0,31,2,4,8,31}, {2,4,4,8,4,4,2},
    {4,4,4,4,4,4,4}, {8,4,4,2,4,4,8}, {0,0,8,21,2},
};

static void disconnect(void)
{
    if (screen)
        i2c_master_bus_rm_device(screen);
    if (bus)
        i2c_del_master_bus(bus);
    screen = NULL;
    bus = NULL;
}

esp_err_t oled_hal_init(void)
{
    if (lock)
        return ESP_ERR_INVALID_STATE;
    i2c_master_bus_config_t cfg = {
        .i2c_port = I2C_NUM_0, .sda_io_num = OLED_SDA, .scl_io_num = OLED_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    esp_err_t err = i2c_new_master_bus(&cfg, &bus);
    if (err != ESP_OK)
        return err;
    err = i2c_master_probe(bus, ADDRESS, TIMEOUT_MS);
    if (err != ESP_OK)
        goto fail;
    const i2c_device_config_t dev = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = ADDRESS, .scl_speed_hz = 400000
    };
    err = i2c_master_bus_add_device(bus, &dev, &screen);
    if (err != ESP_OK)
        goto fail;
    // 水平寻址覆盖整屏，每次写满 1024 字节后列、页指针自动回到原点。
    const uint8_t setup[] = {
        0, 0xae, 0xa8, 63, 0xda, 0x12, 0x8d, 0x14, 0xa1, 0xc8, 0xa4, 0xa6,
        0x20, 0, 0x21, 0, 127, 0x22, 0, 7
    };
    const uint8_t on[] = {0, 0xaf};
    err = i2c_master_transmit(screen, setup, sizeof setup, TIMEOUT_MS);
    if (err == ESP_OK)
        err = i2c_master_transmit(screen, frame, sizeof frame, TIMEOUT_MS);
    if (err == ESP_OK)
        err = i2c_master_transmit(screen, on, sizeof on, TIMEOUT_MS);
    if (err != ESP_OK)
        goto fail;
    lock = xSemaphoreCreateMutex();
    if (lock)
        return ESP_OK;
    err = ESP_ERR_NO_MEM;
fail:
    disconnect();
    return err;
}

esp_err_t oled_hal_show(const status_values_t *values)
{
    if (!values)
        return ESP_ERR_INVALID_ARG;
    if (!lock)
        return ESP_ERR_NOT_FOUND;
    if (xSemaphoreTake(lock, 0) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    esp_err_t err = ESP_ERR_NOT_FOUND;
    if (screen) {
        status_lines_t lines;
        status_text(&lines, values);
        memset(frame + 1, 0, sizeof frame - 1);
        for (unsigned row = 0; row < 4; ++row) {
            for (unsigned col = 0; lines.row[row][col]; ++col) {
                const uint8_t *glyph = glyphs[lines.row[row][col] - ' '];
                uint8_t *cell = frame + 1 + row * 256 + col * 8;
                for (int y = 0; y < 7; ++y)
                    for (int x = 0; x < 5; ++x)
                        if (glyph[y] & (16 >> x))
                            cell[x + 1] |= 1 << y;
            }
        }
        err = i2c_master_transmit(screen, frame, sizeof frame, TIMEOUT_MS);
        if (err != ESP_OK)
            disconnect();
    }
    xSemaphoreGive(lock);
    return err;
}
