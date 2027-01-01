/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once
typedef void *TaskHandle_t;
extern TaskHandle_t fake_task;
#define xTaskGetCurrentTaskHandle() fake_task
#define vTaskDelay(ticks) ((void)(ticks))
