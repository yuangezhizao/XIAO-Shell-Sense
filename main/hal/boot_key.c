/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "boot_key.h"
#include "board_pins.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static void (*pressed)(boot_action_t action);

static void sample(void *arg)
{
    boot_policy_t policy = {0};
    TickType_t interval = pdMS_TO_TICKS(10);
    for (;;) {
        boot_action_t action = boot_sample(&policy, esp_timer_get_time() / 1000,
                                           gpio_get_level(BOOT_KEY) == 0);
        if (action != BOOT_NONE)
            pressed(action);
        vTaskDelay(interval ? interval : 1);
    }
}

esp_err_t boot_key_start(void (*on_press)(boot_action_t))
{
    if (!on_press)
        return ESP_ERR_INVALID_ARG;
    gpio_config_t input = {
        .pin_bit_mask = 1ULL << BOOT_KEY, .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE, .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&input);
    if (err != ESP_OK)
        return err;
    pressed = on_press;
    return xTaskCreate(sample, "boot_key", 6144, NULL, 4, NULL) == pdPASS ?
           ESP_OK : ESP_ERR_NO_MEM;
}
