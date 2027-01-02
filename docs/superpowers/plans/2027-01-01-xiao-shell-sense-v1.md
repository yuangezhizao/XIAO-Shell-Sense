# XIAO-Shell-Sense — 壳间视界 V1 固件实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 在独立仓库 `XIAO-Shell-Sense` 中，基于 ESP-IDF v6.1.1 与 `codecraft-ai-hardware` 的 `codecraft_config` 组件，交付纯单板 `XIAO ESP32S3 Sense` 可一键烧录的 V1 固件（ROI 视觉触发拍 JPEG + MJPEG AVI 分片存 SD 卡 + 无卡 PSRAM 降级 + 内置中文 Web 看板 + Home Assistant MQTT 自动发现 + 可选 0.96 寸 SSD1306 OLED + 可选 SenseCraft LLM 每日观察简报），满足 Seeed AI 造物大赛首发参赛要求。

**Architecture:** 严格分层为「纯 C 核心层（`main/core/`，宿主机 `gcc/ctest` 全量单测）」+「ESP-IDF 硬件层（`main/hal/`）」+「网络/Web/MQTT/LLM 层（`main/net/` + `web_ui/`）」+「配置表单层（`components/codecraft_config/` + `app-config.json`）」。先在宿主机跑通纯算法与前端交互，再安装 ESP-IDF v6.1.1 交叉编译输出合并后的 `dist/XIAO-Shell-Sense-factory.bin` 与 `dist/manifest.json` 供真机一键烧录验收。

**Tech Stack:** ESP-IDF v6.1.1、C11、`espressif/esp32-camera`、`espressif/cjson`、`esp-mqtt`、`codecraft_config`（`serial-json-v2`）、FATFS/SDSPI、原生单文件 HTML/JS（gzip 嵌入）、Python 3（打包与本地 Mock 脚本）、GCC/CTest（宿主机单元测试）。

**Spec:** [`docs/superpowers/specs/2027-01-01-xiao-shell-sense-v1-design.md`](../specs/2027-01-01-xiao-shell-sense-v1-design.md)

**状态：** Task 1 已完成，Task 1–4 已完成，Task 4 已在真机点亮，检测改进待真机复测；Task 5 未开始。

---

## 1. Global Constraints

- 分支：`pi/v1-core-firmware`，起点 `dev` `42b5db5`；草稿 PR #1 指向 `yuangezhizao/XIAO-Shell-Sense` 的 `dev` 分支，执行者不自行合并。推送使用作者账号（`gh auth token --user yuangezhizao`），`cursor[bot]` 对本仓没有写权限。
- 提交身份、提交格式与推送方式见根 `AGENTS.md`。
- 关键门禁：**进入开发流程（含手动安装 ESP-IDF 与写代码）**与**开发完成后的 Review** 两个节点均须先征求作者明确同意。各 Task 完成后的小审查已一次性授权，合并前的整体审查仍须单独征求同意。
- 分工（spec Q11）：Task 2、6 由当前会话执行、`reviewer-astra` 审查；Task 3–5 由 `openai-codex/gpt-6.3-astra`（`high`）子代理依次执行、`reviewer-neon` 审查；整体审查由两个审查者各自独立完成。
- 硬件红线：启用板载 SD 卡时，`GPIO21` 严格保留给 SD 卡 CS，禁止任何 LED 代码触碰 `GPIO21`；所有外部密钥与 Wi-Fi 密码禁止硬编码进源码、日志或 `app-config.json` 默认值。
- 额度保护：开发期默认 `enable_sc_llm = 0`，联调 SenseCraft LLM 时仅打本地 Python Mock 服务，不消耗真实 Dev Kit 免费额度。
- 协议合规：引入 `codecraft_config` 时保留上游 Apache-2.0 文件头并在根目录 `NOTICE` 记录归属与改动。

## 2. Review Focus

- **引脚与硬件安全**：`cam_hal`、`sd_storage`、`oled_hal` 引脚是否 100% 与 spec §2.2 一致；无 SD 卡、无 OLED、无 Wi-Fi、无 MQTT 四种缺失环境下是否全部优雅降级不崩溃。
- **内存与散热**：相机帧缓冲是否放在 Octal PSRAM 且每次 `esp_camera_fb_get()` 均有配对 `esp_camera_fb_return()` 无泄漏；巡检限速、Web 预览 3 分钟空闲自动停流、触发冷却期是否全部生效。
- **AVI 与存储健壮性**：`avi_writer` 输出文件能否被 `ffprobe` 无报错解析且正常播放；SD 卡空间低于阈值时 FIFO 循环覆盖是否可靠；文件写入异常时不损坏索引。
- **CodeCraft Hub 兼容性**：`app-config.json`、`manifest.json`、`dist/XIAO-Shell-Sense-factory.bin`（`0x0` 合并镜像）是否符合 `serial-json-v2` 契约且不泄露密钥；`enable_sc_llm = 0` 时零外部请求。

## 3. 提交拆分

一个功能一个提交，含它的测试；审查中的修复并入对应提交，spec 与 plan 放最后。已入库：工程骨架与烧录表单、ROI 检测、AVI、Home Assistant 实体、每日简报、摄像头、SD 卡存储、OLED、开机自检、开发约定。Task 5、6 继续按功能拆分。

## 4. Tasks

### Task 1：确认 Spec / Plan 并推送草稿 PR

- [x] 作者审阅本 plan 与对应 spec，确认无未决问题。
- [x] 将本地 `dev` 分支推送至 `origin/dev`（若远端尚未建 `dev`，按作者意愿设为默认分支），提交 spec 与 plan 至 `pi/v1-core-firmware` 并推送创建草稿 PR。

### Task 2：ESP-IDF v6.1.1 与工程骨架（已完成）

ESP-IDF 装在 `~/esp/esp-idf`（使用前 `. ~/esp/esp-idf/export.sh`）。落地文件：`CMakeLists.txt`、`target.json`、`partitions.csv`、`sdkconfig.defaults`、`app-config.json`、`NOTICE`、`components/codecraft_config/`、`main/`；接入方式见 spec Q13，证据见 §5。

`reviewer-astra` 审查：代码无问题，3 个 Important 均为 spec 事实错误（峰值电流、`phy_init` 用途、cJSON 许可），已修正。

### Task 3：纯 C 核心层与宿主机单元测试（已完成）

落地文件：`main/core/{roi_detector,avi_writer,ha_discovery,daily_brief}.c/.h`、`tests/host/`（`cmake -S tests/host -B build-host -G Ninja`，加 `-DSANITIZE=ON` 启用 ASan/UBSan）。`reviewer-neon` 两轮审查后无未决问题。

### Task 4：硬件适配层（已完成并在真机点亮）

落地文件：`main/hal/{cam_hal,sd_storage,oled_hal}.c/.h`、`main/hal/board_pins.h`、`main/core/{storage_policy,status_text,jpeg_frame}.c/.h`、`tests/host/test_sd_storage.c` 与 `tests/host/idf_stubs/`。`main/main.c` 是点亮自检用的临时编排，由 Task 5 重写。`reviewer-neon` 两轮审查后无 Critical / Important。

- [x] 作者真机点亮，结果见 §5（烧录与看日志见附录 A.2）：相机型号、PSRAM、SD 挂载、XGA 抓拍、5 秒 AVI、拔卡后重启降级到 PSRAM。

- [x] 改进光照判据、抓拍后切回 VGA、巡检图改为 80x60 并扣除分析耗时（spec §3.2、Q27）；`reviewer-neon` 三轮审查后无未决问题。
- [ ] 作者用新固件复测：触发后离开并静止 3 分钟以上；画面静止时开关灯；记录解码耗时与确认间隔。

### Task 5：实现网络服务、内置中文 Web 看板与联动（`main/net/` + `web_ui/`）

- [ ] 开机后等约 5 秒再建立背景，避开曝光与白平衡调整。
- [x] 设置、Wi-Fi、时间与 BOOT 键：`main/net/{settings,wifi_mgr,time_sync}`、`main/hal/boot_key`、`main/core/{settings,wifi,boot}_policy`；在 esp-emulator 中验证了联网、错误密码、找不到热点、切换网络、长按清除。
- [ ] `daily_brief` 的统计增加手动次数（spec Q25）；今日统计存 NVS。
- [ ] 编写单文件中文前端 `web_ui/index.html`（含实时取景、Canvas ROI 拖拽框选、相册与 AVI 下载、参数配置、AI 简报按钮、PC 浏览器离线 Mock 预览模式），编写 `scripts/build_web_ui.py` 生成 gzip 嵌入资源。
- [ ] 实现 `web_server.c/.h`：HTTP API（`/api/status`、`/api/roi`、`/api/capture`、`/api/files`、`/api/file?path=...`、`/api/brief`、`/stream` 含 3 分钟闲置自动停流）。
- [ ] 实现 `ha_mqtt.c/.h`：基于 `esp-mqtt` 连接 Mosquitto、发布 Discovery 与 LWT、按 spec §3.4 限制状态发布频率、事件触发推送 JPEG 与在场状态、订阅远程抓拍与简报按钮。
- [ ] 实现 `sc_llm_client.c/.h`：按需调用 SenseCraft LLM（默认关闭，配合本地 Python Mock 服务验证鉴权头、超时与错误处理，零消耗真实额度）。
- [ ] 在本机演示界面给作者看：网页用浏览器 Mock 模式，OLED 用 esp-emulator 截图。
- [ ] 在 `main/main.c` 组装全部模块与 FreeRTOS 任务并完成 `idf.py build` 与 `idf.py size` 检查。

### Task 6：工厂固件打包、本地真机验收与文档完善

- [ ] 查证 Hub 对 `manifest.json` 的要求（自行生成还是必须用 `codecraft firmware merge` / `sensecraft-cli firmware import-release`，见 spec §4.3）。
- [ ] 编写 `scripts/package_factory_bin.py`，调用 `esptool merge_bin` 输出 `dist/XIAO-Shell-Sense-factory.bin`（`0x0`）与配套 `dist/manifest.json`。
- [ ] 核对链接进固件的第三方依赖许可，在 `NOTICE` 补充所需声明（至少包含 cJSON 的 MIT 声明）。
- [ ] 编写面向参赛审核与社区复现的 `README.md`（注明社区参赛作品、硬件清单、0.96 寸 OLED 可选接线表、CodeCraft Hub 一键烧录步骤、HA 自动化推送示例 YAML、补光与夜间灵敏度建议（spec Q28）、检测框四周留边、诚实界定 V1/V2 AI 范围与原创贡献）。
- [ ] 交付 `factory.bin` 与 `manifest.json` 给作者在本地真机（中华草龟 & 相手蟹环境）完成 V4–V8 端到端实测，根据串口日志与实拍效果迭代调优 ROI 阈值与帧率；作者提供实拍样图时，由具备看图能力的模型协助评估画质与阈值，不占 SenseCraft 额度。
- [ ] 准备参赛材料（spec §4.4）：报名表、实机演示视频、硬件清单、接线与部署指南、原创贡献说明，并为参赛版本打 tag 与 Release。

### Task 7：合并前精简、Review 与提交整理

- [ ] 将验证证据记入本 plan §5，按根 `AGENTS.md` 精简已完成 Task 正文为落地指针。
- [ ] 征得作者同意后执行开发完成审查，修复确认的问题。
- [ ] 更新 PR 正文并改为 Ready。

## 5. 验证证据

- **Task 2 兼容性冒烟（2027-01-01，`/tmp` 临时工程，不是本仓工程）**：ESP-IDF `v6.1.1` + `esp32-camera 2.2.0` + `mqtt 1.2.0` + `cjson 1.7.19~2` + 未改动的 `codecraft_config`（上游 `024c21b`），`app_main` 实际调用各组件接口，`idf.py build` 退出码 0，固件 `0x57190` 字节。5 条 CMake 警告均来自 ESP-IDF 的 `esp_wifi` / `wpa_supplicant`。未在真机运行。
- **Task 2 本仓编译（2027-01-01）**：清空 `build/` 与 `sdkconfig` 后 `idf.py build` 退出码 0，无编译警告；固件 `0x36bc0` 字节，`factory` 分区剩余 93%；生成的分区表与 spec §4.2 一致。未在真机运行。
- **Task 3（2027-01-01）**：宿主机单测普通与 ASan/UBSan 构建各 6/6 通过，样本 AVI 经 `ffprobe`/`ffmpeg` 完整解码无错误；固件编译通过。默认灵敏度在 ±8 噪声叠加 10% 区域 ±18 波纹的 240 帧中无误触发；灵敏度 60 以上在该合成场景会误触发，待真机调参。
- **Task 4（2027-01-01）**：宿主机单测普通与 ASan/UBSan 构建各 23/23 通过（含 14 项存储用例）；`idf.py build` 无编译警告，固件 `0x6e1c0` 字节，`factory` 分区剩余 86%。未在真机运行。
- **整机模拟（2027-01-02，esp-emulator `v1.7.0`，OV2640 + 128 MB FAT32 卡 + SSD1306）**：不是真机结果。
  - 正常流程：识别摄像头、挂载 SD、XGA 抓拍、5 秒 40 帧 AVI、`PATROL → CONFIRM → CAPTURE → COOL → PATROL` 全部走通；AVI 与 JPEG 完整解码无错误，预先放在卡里的用户文件保持不变。
  - 没有 SD、OLED 与摄像头：不崩溃，改用 PSRAM，参数服务可用。
  - 运行中弹出 SD 卡：下一次抓拍报错后继续运行。
  - 串口 `config.set` / `config.get`：保存成功，读取时只返回密码是否已设置，越界值被拒绝。
- **真机点亮（2027-01-02，固件 `620c012`，作者的板子：ESP32-S3 v0.2、OV2640、8 MB PSRAM）**：V4 的基础项通过。
  - 插 SD 卡、不接 OLED：挂载 30 GB 卡；XGA 抓拍成功；5 秒录像 40 帧、4987 ms。作者确认照片方向与清晰度正常，AVI 能播放。
  - 不插 SD 卡、接 OLED：识别 SSD1306，改用 PSRAM 相册，抓拍与巡检照常，没有重启。
  - 任务栈最小余量约 9.6 KB；运行几分钟后作者反馈不算特别烫，没有测量温度。
  - 灰度解码 204–206 ms；首次命中到确认 460 ms。
  - 冷却结束到再次命中 4 次都是 3420 ms：作者确认当时在镜头前活动，间隔一致是因为约每 1.71 秒检查一次，恰好都在第二次命中。
  - 静止画面对照（傍晚未开灯，灰度均值 52，不在龟缸上）：连续约 145 秒没有触发，第 152 秒触发一次，原因待作者看照片确认。日志在随后的冷却期内结束，所以没有检验抓拍后曝光变化是否会误触发。
  - OLED 四行文字完整、方向正确。
  - 切换分辨率后的 `NO-SOI`、`NO-EOI` 是切换时的残帧，已被丢弃；未插卡时的 `conflict found for GPIO[21]` 来自 ESP-IDF 释放片选脚，都不影响运行。
  - 没有验证：OV3660、OV5640 与降温设置（板子是 OV2640），运行中拔卡，长时间运行。
- **检测改进（2027-01-03，模拟器）**：灰度解码约 38 ms，比较约 2 ms，首次命中到确认 250 ms；整体变亮、变暗 20% 与冷却后静止都没有触发。未在真机复测。
- **实拍素材（2027-01-03，作者夜间手持拍摄，10 段 453 张）**：龟缸 5 段可见龟共 189 张，没有明确活动；没有拍到相手蟹；`run_002` 机位静止且没有动物。结论见 spec Q27、Q28。
  - 每段开头约 3–4 秒画面先亮后暗，符合曝光与白平衡调整。
  - 素材不含实拍的开关灯与动物活动；整体明暗变化与龟的移动是用实拍画面合成的。

（V1–V8 实测输出与真机验收记录待实施后填入）

## 6. 后续事项（V2 与工程基建）

- [ ] V2：接入板载 PDM 麦克风（`GPIO41/42`）+ `esp-sr` 离线唤醒词 + SenseCraft `ASR` 语音饲养日志。
- [ ] V2：基于 `sensecraft-ai-training` 采集草龟/相手蟹实拍数据集，训练并叠加端侧图像分类模型二次过滤。
- [ ] 检测优化：补拍固定机位的开关灯与动物活动素材；评估昏暗画面自动降低门槛、提高增益上限与夜间降帧（spec Q28）。
- [ ] 测试 PR（可与功能并行）：宿主机单测迁移到 Unity；用 `pytest-embedded-espemu` 把附录 A.1 的场景写成自动测试（spec Q21）。
- [ ] 基建 PR：补充 `.cursor/Dockerfile`、`environment.json`、GitHub Actions 自动构建与 Release 打包 workflow、文档标题检查脚本。

## 附录 A

只记以后还会用到、容易踩坑、不容易自己写出的部分；都在本仓根目录运行。

### A.1 用 esp-emulator 运行固件

- 从 [releases](https://github.com/espressif/esp-emulator/releases) 下载 `x86_64-unknown-linux-gnu` 与 `examples` 两个包，`ov2640.wasm`、`ssd1306.wasm` 在后者中。
- 合并固件：`(cd build && python -m esptool --chip esp32s3 merge-bin -o /tmp/fw.bin @flash_args)`。
- SD 卡镜像：`truncate -s 128M card.img && mkfs.vfat -F 32 card.img`，运行前后用 `mcopy -i card.img` 放入、取出文件。
- `board.json` 的引脚（`D0`–`D7` 对应 spec §2.2 的 `Y2`–`Y9`）：

```json
{ "parts": {
  "camera": { "module": "ov2640.wasm", "pins": {"D0":15,"D1":17,"D2":18,"D3":16,"D4":14,"D5":12,"D6":11,"D7":48,"PCLK":13,"VSYNC":38,"HREF":47,"XCLK":10,"SIOC":39,"SIOD":40} },
  "oled": { "module": "ssd1306.wasm", "pins": {"SCL":6,"SDA":5} } } }
```

- 运行：`esp-emu --chip esp32s3 --firmware fw.bin --cosim-board board.json --sd card.img,cs=21 --control-tcp 127.0.0.1:5556 --timeout 60s`。
- 摄像头在 JPEG 模式下只发送给它的图片，不会缩放。固件会在 VGA 与 XGA 之间切换，所以要经控制端口轮询 `part camera video-format`，按返回的尺寸用 `part camera video <绝对路径>` 换成同尺寸的图，否则固件会因尺寸不符丢弃全部帧。
- `part oled screenshot <绝对路径>` 截取屏幕，`sd eject` 模拟拔卡；写入表单参数用 `--inject-on` 与 `--inject`。

### A.2 在作者电脑上烧录与看日志

- 固件在远程机器上编译，把合并后的 `.bin`（附录 A.1 的合并命令）下载到本地再烧录；会覆盖板上原有的程序与设置，不影响 SD 卡。
- 命令（macOS）：

```sh
pip3 install esptool esp-idf-monitor
ls /dev/cu.usbmodem*
python3 -m esptool --chip esp32s3 -p /dev/cu.usbmodemXXXX write-flash 0x0 <固件>.bin
python3 -m esp_idf_monitor -p /dev/cu.usbmodemXXXX
```

- 也可以用 Chrome 或 Edge 打开 [ESP Launchpad](https://espressif.github.io/esp-launchpad/) 的 DIY 页在线烧录：**地址必须改成 `0x0`**，页面默认的 `0x1000` 是老款 ESP32 的启动地址，S3 填它无法启动；日志在 Console 页查看。
- 找不到端口时按住 `BOOT` 再插线；烧完按一下 `RESET`；退出日志按 `Ctrl+]`。
- 点亮时要看的：在镜头前挥手是否出现 `PATROL -> CONFIRM -> CAPTURE`；照片方向与清晰度；AVI 能否播放；拔卡重启后是否显示「存储 PSRAM」；运行几分钟后的板温。

### A.3 采集固件：连续保存实拍画面

用板子自己的摄像头在固定机位每 0.5 秒存一张 VGA JPEG，供离线比较检测算法。手机照片不能代替，因为检测比较的是同一机位的连续画面。

- 用下面的内容替换 `main/main.c` 后编译，不提交；接口以 `cam_hal.h`、`sd_storage.h`、`oled_hal.h` 为准。
- 照片存到 `/sdcard/XIAO-Shell-Sense-capture/run_NNN/`，文件名为 `序号_开机毫秒.jpg`；每次通电新建一段，不删除卡上的文件，剩余不足 500 MB 时停止。
- 离线比较时，按 8×8 平均缩小为 80x60，每 3 帧送入一次 `roi_update`。

```c
/* 采集专用，不入库：固定机位连续保存 VGA JPEG，用来离线检验检测算法。 */
#include "hal/cam_hal.h"
#include "hal/oled_hal.h"
#include "hal/sd_storage.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <sys/stat.h>

#define CAPTURE_ROOT "/sdcard/XIAO-Shell-Sense-capture"
enum { INTERVAL_MS = 500, PER_DIR = 500, MAX_FRAMES = 14400, MIN_FREE_MB = 500 };
static const char *TAG = "capture";
static char run[64];
static bool oled;

static void show(const char *state, const char *line, uint32_t n)
{
    status_values_t v = {.state = state, .address = line, .today = n, .sd = true};
    uint64_t total;
    esp_vfs_fat_info("/sdcard", &total, &v.free_bytes);
    if (oled && oled_hal_show(&v) != ESP_OK)
        oled = false;
}

static esp_err_t write_jpeg(const uint8_t *jpeg, size_t size, void *path)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return ESP_FAIL;
    bool ok = fwrite(jpeg, 1, size, f) == size;
    return fclose(f) == 0 && ok ? ESP_OK : ESP_FAIL;
}

static void task(void *arg)
{
    oled = oled_hal_init() == ESP_OK;
    sd_storage_status_t st = {0};
    if (sd_storage_init() != ESP_OK || sd_storage_status(&st) != ESP_OK || !st.sd) {
        ESP_LOGE(TAG, "没有可用的 SD 卡，无法采集");
        show("ERR", "NO SD CARD", 0);
        vTaskDelete(NULL);
    }
    if (cam_hal_init(true) != ESP_OK) {
        ESP_LOGE(TAG, "摄像头初始化失败");
        show("ERR", "NO CAMERA", 0);
        vTaskDelete(NULL);
    }
    mkdir(CAPTURE_ROOT, 0755);
    unsigned id = 1;
    for (; id < 1000; ++id) {
        snprintf(run, sizeof run, CAPTURE_ROOT "/run_%03u", id);
        if (!mkdir(run, 0755))
            break;
        if (errno != EEXIST) {
            ESP_LOGE(TAG, "无法创建目录 %s", run);
            show("ERR", "MKDIR FAILED", 0);
            vTaskDelete(NULL);
        }
    }
    char label[20];
    snprintf(label, sizeof label, "RUN %03u", id);
    ESP_LOGI(TAG, "开始采集 %s，%s，每 %d 毫秒一张，断电或按 RESET 结束", run, cam_hal_model(), INTERVAL_MS);
    show("REC", label, 0);
    TickType_t next = xTaskGetTickCount();
    uint32_t n = 0, failed = 0;
    while (n < MAX_FRAMES && failed < 10) {
        char path[128];
        if (n % PER_DIR == 0) {
            snprintf(path, sizeof path, "%s/%02" PRIu32, run, n / PER_DIR);
            mkdir(path, 0755);
            uint64_t total, avail;
            if (esp_vfs_fat_info("/sdcard", &total, &avail) != ESP_OK || avail < MIN_FREE_MB * 1000000ULL) {
                ESP_LOGW(TAG, "SD 卡剩余空间不足 %d MB，停止", MIN_FREE_MB);
                break;
            }
        }
        snprintf(path, sizeof path, "%s/%02" PRIu32 "/%05" PRIu32 "_%08" PRIu32 ".jpg", run, n / PER_DIR, n,
                 (uint32_t)(esp_timer_get_time() / 1000));
        esp_err_t err = cam_hal_frame(CAM_VGA, write_jpeg, path);
        if (err == ESP_OK) {
            ++n;
            failed = 0;
            if (n % 20 == 0) {
                show("REC", label, n);
                ESP_LOGI(TAG, "已保存 %" PRIu32 " 张", n);
            }
        } else {
            ++failed;
            ESP_LOGW(TAG, "保存失败：%s", esp_err_to_name(err));
        }
        if (xTaskDelayUntil(&next, pdMS_TO_TICKS(INTERVAL_MS)) == pdFALSE)
            vTaskDelay(1);
    }
    ESP_LOGI(TAG, "采集结束，共 %" PRIu32 " 张", n);
    show("DONE", label, n);
    vTaskDelete(NULL);
}

void app_main(void)
{
    xTaskCreate(task, "capture", 12288, NULL, 4, NULL);
}
```
