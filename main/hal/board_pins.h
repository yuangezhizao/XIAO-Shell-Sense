/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

enum {
    CAM_XCLK = 10, CAM_SIOD = 40, CAM_SIOC = 39,
    CAM_Y9 = 48, CAM_Y8 = 11, CAM_Y7 = 12, CAM_Y6 = 14,
    CAM_Y5 = 16, CAM_Y4 = 18, CAM_Y3 = 17, CAM_Y2 = 15,
    CAM_VSYNC = 38, CAM_HREF = 47, CAM_PCLK = 13,
    CAM_PWDN = -1, CAM_RESET = -1,

    // J3 未切断时板载灯与片选共线，GPIO21 只能由 SD 驱动控制。
    SD_CS = 21, SD_SCK = 7, SD_MISO = 8, SD_MOSI = 9,
    OLED_SDA = 5, OLED_SCL = 6,
    MIC_CLK = 42, MIC_DATA = 41,
    BOOT_KEY = 0
};
