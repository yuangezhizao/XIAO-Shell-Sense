/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once
typedef int nvs_handle_t;
#define nvs_open(name, mode, out) (*(out) = 1, ESP_OK)
#define nvs_get_u32(handle, key, out) ESP_ERR_NVS_NOT_FOUND
#define nvs_set_u32(handle, key, value) ((void)(value), ESP_OK)
#define nvs_commit(handle) ESP_OK
#define nvs_close(handle) ((void)(handle))
