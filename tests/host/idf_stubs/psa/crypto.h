/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once
#include <stdint.h>
#include <stddef.h>

#define PSA_SUCCESS 0
#define PSA_ALG_SHA_256 1
#define psa_crypto_init() PSA_SUCCESS
int psa_hash_compute(int, const uint8_t *, size_t, uint8_t *, size_t, size_t *);
