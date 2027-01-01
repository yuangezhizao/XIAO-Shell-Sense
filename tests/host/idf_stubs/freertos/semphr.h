/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once
typedef void *SemaphoreHandle_t;
#define xSemaphoreCreateMutex() ((void *)1)
#define vSemaphoreDelete(lock) ((void)(lock))
#define xSemaphoreTake(lock, wait) ((void)(lock))
#define xSemaphoreGive(lock) ((void)(lock))
