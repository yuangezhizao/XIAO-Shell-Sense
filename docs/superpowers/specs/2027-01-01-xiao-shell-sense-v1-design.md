# XIAO-Shell-Sense — 壳间视界 V1 固件设计规格

- **日期**：2027-01-01
- **状态**：作者已确认，实施中
- **分支**：`pi/v1-core-firmware`（起点 `dev` `42b5db5`，草稿 PR [#1](https://github.com/yuangezhizao/XIAO-Shell-Sense/pull/1)，指向 `dev`）
- **范围来源**：Seeed Studio「AI 造物大赛」（CodeCraft Hub，截止 2027-01-25 23:59）参赛项目；面向中华草龟与相手蟹（兼顾通用小宠/微生态缸）的纯单板 `XIAO ESP32S3 Sense` AI 视觉观察哨 V1 首发版
- **参考实现**：
  - [`Seeed-Solution/codecraft-ai-hardware`](https://github.com/Seeed-Solution/codecraft-ai-hardware)：`platforms/esp-idf/components/codecraft_config`（`serial-json-v2` 烧录表单组件，Apache-2.0）、`skills/codecraft-capabilities-llm/`（SenseCraft 云端 LLM 文本接口）
  - 本机参考仓 `/agent/repos/WT9932P4-TINY`（ESP-IDF 摄像头固件规格结构）、`/agent/repos/ESP-Pocket2`（ESP32-S3 ESP-IDF 工程与本地模拟思路）
- **关联计划**：[`../plans/2027-01-01-xiao-shell-sense-v1.md`](../plans/2027-01-01-xiao-shell-sense-v1.md)

---

## 1. 概述与目标

本规格定义 **ShellSense · 壳间视界（龟蟹 AI 观察哨）** 的 V1 首发固件架构与交付边界：基于纯单板 **Seeed Studio XIAO ESP32S3 Sense**，在低发热前提下实现端侧 ROI 视觉变化触发拍照与 MJPEG AVI 短视频分片录制、microSD 卡循环存储（无卡自动降级至 PSRAM 预览）、内置零安装中文 Web 看板、Home Assistant MQTT 自动发现推送、CodeCraft Hub 一键烧录配置表单，以及可选 I2C OLED 状态显示与 SenseCraft 云端每日观察简报。

V1 核心目标（面向 1~2 天快速真机验收并抢占大赛前 20 名，同时兼顾「下载 × 3」积分与小红书传播力）：

1. **纯单板零外设开箱即用**：任何拥有 `XIAO ESP32S3 Sense`（兼容 OV2640 / OV3660 / OV5640 全批次镜头）的用户，在 CodeCraft Hub 网页点一次烧录并填写表单即可运行，无需焊接、无需面包板、无需额外安装上位机软件（Q1、Q6）。
2. **真实活体宠物视觉闭环**：针对中华草龟（晒台晒背/水面露头）与相手蟹（沙石间突然爬动）的生活习性，平时低帧巡检控温防过热，命中 ROI 区域后抓拍高清 JPEG 并录制标准 MJPEG AVI 短视频分片写入 FAT32 microSD 卡（Q2、Q5）。
3. **Home Assistant 无缝联动**：直连局域网 Mosquitto Broker，通过 MQTT Auto-Discovery 自动注册相机、在场传感器、今日计数与远程抓拍按钮，零手写 YAML 即可实现手机带图通知提醒（Q3）。
4. **原生融入 CodeCraft 生态**：复用 `codecraft_config` 组件实现浏览器烧录后免编译写参（Wi-Fi、MQTT、灵敏度、Dev Kit 凭证），并接入可选的 SenseCraft 云端 LLM「每日一句观察简报」（开发期默认关闭且支持本地 Mock，零额度消耗）（Q4、Q7）。
5. **可选调试与状态屏**：开机自动扫描 `D4/D5` I2C 总线上的 0.96 寸 SSD1306 OLED，有屏则显示 IP、连接状态与今日抓拍数，无屏静默跳过零报错（Q6）。

**不在本规格范围（归入 V2 迭代与后续 PR）**：

- `esp-sr` 离线语音唤醒词与 SenseCraft `ASR` 语音饲养日志（V2，Q1）。
- 基于 `sensecraft-ai-training` 的端侧草龟/相手蟹专用图像分类模型二次校验（V2，Q2）。
- 仓库 `.cursor/` Cloud Agent Dockerfile 与 GitHub Actions CI 工作流（后续独立 PR，避免阻塞抢前 20 名进度，Q10）。
- QSPI 屏、SPI IPS 屏、4.2 寸三色墨水屏驱动（与板载 SD 卡 SPI 引脚冲突且抬高复现门槛，§2.2）。

---

## 2. 硬件平台与约束

### 2.1 主控与传感器规格

硬件事实全部取自 Seeed Studio 官方 Wiki（`xiao_esp32s3_getting_started`、`xiao_esp32s3_camera_usage`、`xiao_esp32s3_sense_filesystem`、`xiao_esp32s3_sense_mic`）：

| 项目 | 规格 | 对本设计的约束 |
|---|---|---|
| SoC | ESP32-S3R8（双核 Xtensa LX7 @ 240 MHz） | 无硬件 H.264 编码器，视频分片须封装摄像头输出的硬件 JPEG 为 MJPEG AVI（§3.3） |
| 内存与闪存 | 8 MB Octal PSRAM + 8 MB QIO Flash | `sdkconfig.defaults` 显式配置 8 MB Flash 与 Octal PSRAM；无 SD 卡时用 PSRAM 缓存最近抓拍 |
| 摄像头 | OV2640 / OV3660 / OV5640（定焦，B2B 连接） | 不同批次传感器型号不同，固件须经 `esp_camera` 自动探测并统一适配画幅与方向 |
| 麦克风 | 板载数字 PDM MEMS 麦（16 kHz / 16-bit） | V1 保留引脚定义不启用，留待 V2 接 `esp-sr` 与 SenseCraft ASR |
| 存储 | 板载 microSD 卡槽（FAT32，最大 32 GB） | 须按 FAT32 格式化，启用按剩余空间自动 FIFO 循环覆盖 |
| 无线 | 2.4 GHz Wi-Fi（AP+STA）+ BLE 5.0 | V1 使用 Wi-Fi STA + SoftAP 兜底配网 + mDNS |
| 供电与散热 | Type-C 5 V（Wi-Fi + 拍照均值 ~140 mA，峰值 ~347 mA）；连续开相机无散热片实测可达 63.6 °C | V1 采用 USB 5 V 持续供电；巡检限速 1~2 秒/帧且网页预览 3 分钟空闲自动停流（Q8） |

安装方式：纯单板架在缸边斜上方，用小夹子或胶贴固定，避开玻璃直拍以减少反光，并注意防水防潮；不用面包板。参赛条款没有要求外壳（§4.4）。

### 2.2 引脚分配与冲突边界

插上 Sense 扩展板并启用板载 microSD 卡后，引脚占用严格锁定如下，**禁止在未切割 J3 焊盘前把 `D8~D10` 或 `GPIO21` 复用给其他外设**：

| 子系统 | 占用引脚 | 说明与警告 |
|---|---|---|
| 摄像头 DVP（14 根） | XCLK=`10`, SIOD=`40`, SIOC=`39`, Y9=`48`, Y8=`11`, Y7=`12`, Y6=`14`, Y5=`16`, Y4=`18`, Y3=`17`, Y2=`15`, VSYNC=`38`, HREF=`47`, PCLK=`13`；PWDN/RESET=`-1` | 经 B2B 内部座走线，不占两侧排针 |
| PDM 麦克风（2 根） | CLK=`42`, DATA=`41` | 经 B2B 内部座走线（占背面 D11/D12）；V1 暂不初始化 |
| microSD 卡槽（4 根） | **CS=`GPIO21`**, SCK=`GPIO7`(D8), MISO=`GPIO8`(D9), MOSI=`GPIO9`(D10) | ⚠️ **`GPIO21` 与板载橙色 `USER_LED` 共用**：启用 SD 卡后禁止把 GPIO21 当普通状态灯闪烁，避免破坏 SPI 事务 |
| 可选 I2C OLED（2 根） | **SDA=`GPIO5`(D4)**, **SCL=`GPIO6`(D5)** | 0.96 寸 SSD1306（128×64，地址 `0x3C`），与 SD 卡、摄像头零冲突；开机探测不到则跳过 |
| 板载 `BOOT` 键（1 根） | `GPIO0`（低电平有效） | 启动后复用：短按立即抓拍一张；长按 ≥ 5 秒清除 Wi-Fi 凭据（Q24）并重启进入 SoftAP 配网 |
| 保留自由排针（6 根） | `D0~D3`(GPIO 1~4), `D6/D7`(GPIO 43/44) | V1 悬空保留，可用于后续扩展温湿度/补光灯 |

---

## 3. 系统架构与核心设计

### 3.1 总体数据流与模块分层

为兼顾真机稳定性与无硬件阶段的高效开发验证，固件严格拆分为**纯 C 核心层（`main/core/`，零 ESP-IDF 依赖，可在 Linux 宿主机直接编译运行单元测试）**与**ESP-IDF 硬件/网络适配层（`main/hal/`、`main/net/`）**：

```mermaid
flowchart LR
    subgraph CORE["纯 C 核心层（宿主机可单测）"]
        ROI["roi_detector<br/>ROI 灰度背景差分 + 防抖 + 冷却"]
        AVI["avi_writer<br/>流式 MJPEG AVI 封装器"]
        HAD["ha_discovery<br/>HA MQTT Discovery JSON 生成"]
        BRF["daily_brief<br/>LLM 简报 Prompt 与响应解析"]
    end

    subgraph HAL["ESP-IDF 硬件层"]
        CAM["cam_hal<br/>OV2640/3660/5640 自适应"]
        SD["sd_storage<br/>FAT32 循环存储 / PSRAM 兜底"]
        OLED["oled_hal<br/>I2C0 SSD1306 自动探测"]
    end

    subgraph NET["网络与配置层"]
        CFG["codecraft_config<br/>serial-json-v2 + NVS"]
        WEB["web_server + web_ui<br/>内嵌 gzip 中文单页看板"]
        MQTT["ha_mqtt<br/>直连 Mosquitto 自动发现"]
        LLM["sc_llm_client<br/>SenseCraft LLM（可选）"]
    end

    CAM --> ROI
    ROI -- "触发事件" --> CAM
    CAM -- "JPEG 帧" --> AVI --> SD
    CAM -- "最新抓拍 JPEG" --> SD
    ROI -- "状态与计数" --> HAD --> MQTT
    SD --> WEB
    CFG --> WEB
    CFG --> MQTT
    CFG --> LLM
    BRF --> LLM --> MQTT
    ROI --> OLED
```

### 3.2 视觉巡检与 ROI 变化检测状态机（`roi_detector`）

针对龟缸/蟹缸的水面反光、室内开灯突变与发热问题，采用**两级画质 + 冷却状态机**：

```mermaid
stateDiagram-v2
    [*] --> Patrol: 开机初始化完成
    Patrol: 巡检态（1~2 s/帧，VGA JPEG 缩小为 80x60 灰度）
    Confirm: 防抖确认态（约 0.25 s/帧，连续 N 帧 ROI 变化超阈值）
    Capture: 抓拍与录分片态（高清 JPEG + MJPEG AVI 分片）
    Cooldown: 冷却态（等待 cooldown_s 秒，防刷屏控温）

    Patrol --> Confirm: ROI 变化面积达标且非全局光照突变
    Confirm --> Patrol: 变化消失（误触回退）
    Confirm --> Capture: 连续命中达标（默认 2 帧）
    Capture --> Cooldown: JPEG 存盘 + AVI 封尾 + MQTT 推送完成
    Cooldown --> Patrol: 冷却计时结束
```

- **巡检画面**：把 VGA JPEG 按 1/8 缩放解码为 80x60，每个像素是 8×8 块的平均值，可以压低传感器噪声。1/4 缩放在真机上要约 205 ms；模拟器中 1/8 为 37 ms、1/4 为 182 ms，换用源码版解码器只快约 15%。抓拍后立即切回 VGA，让曝光在冷却期内稳定。
- **ROI 兴趣区**：归一化坐标 `(x, y, w, h)`（范围 `0..1000` 千分比，默认中心区域 `100,100,800,800`），用户可在内置 Web 看板实时画面上直接鼠标/触屏拖拽框选，保存至 NVS。
- **光照变化处理**（Q27）：
  - 只用检测框外的画面估计整体变亮或变暗的比例，按比例调整背景后再比较；背景不被当前帧直接覆盖，还没达到触发面积的目标不会被学进去。
  - 比例变化较大（约 19% 以上）且框内外同时大面积同向变化时，按开关灯处理，重建背景。
  - 框外不足全图 5%、有效像素太少，或比例解释不了框外的变化时，不做补偿，按原始差值判断。检测框占满画面时就属于这种情况，所以四周应留边。
- **快速确认**：巡检中首次命中后，立即把取帧间隔从 1~2 秒缩短到约 250 ms 完成确认，变化消失或进入抓拍后恢复（Q16）。
- **冷却后重建基准**：冷却从抓拍与录像完成时开始计时，时长取 `cooldown_s`；结束后以当时的画面作为新的背景基准，宠物趴着不动不会反复触发，到来、离开或明显移动各触发一次（Q15）。
- **灵敏度映射**：用户参数 `detect_sensitivity`（`10..95`，默认 `50`）线性映射为单像素亮度差阈值（38→14 灰度级）与触发面积占比阈值（ROI 的 5.0%→0.5%，默认 50 约为 2.8%），端点是未经实缸标定的初始值，避免暴露晦涩的底层参数。调参时从默认值开始，先把检测框缩小到活动区，再慢慢调高；模拟画面中，灵敏度 60 以上遇到强波纹、90 以上遇到强噪声会误触发。
- **昏暗环境**：默认灵敏度要求亮度差 26 级。夜间实拍中浅色缸底约 52、龟约 28，只差 24，容易漏拍。优先给缸补光，或把灵敏度调到 70–80（Q28）。
- **Web 实时预览互斥与自动停流**：预览时暂停巡检；同一时间只允许一个观看者，单次最长 3 分钟，到时自动停止并恢复巡检，网页提示点击继续，防止忘记关闭导致一直不检测和发热。

### 3.3 存储与 MJPEG AVI 视频分片（`avi_writer` + `sd_storage`）

- **标准 MJPEG AVI 封装**：`avi_writer` 采用标准 RIFF `AVI ` + `hdrl`/`avih`/`strl`/`strh`/`strf`（`MJPG` FourCC）+ `movi`（逐帧写 `00dc` JPEG 数据块，偶字节对齐）+ `idx1` 索引表；录制结束时 `fseek` 回填帧数与文件长度。
  - **画质与帧率**：静态抓拍采用 `XGA (1024×768)` JPEG（质量 `12`）；视频分片采用 `VGA (640×480)` @ `5~8 fps`、默认时长 `clip_duration_s = 10` 秒（单段约 1~2 MB，兼容全部主流播放器直接播放）。
- **目录结构与防写满**：
  - SD 卡按 `/sdcard/XIAO-Shell-Sense/YYYYMMDD/HHMMSS_snap.jpg` 与 `HHMMSS_clip.avi` 归档；还没有校准时间时，写到 `boot_<启动次数>/<开机秒数，10 位>_snap.jpg`；同一秒内重名时在时间后加 `_001`–`_999`，不覆盖已有文件。
  - 先写临时文件（归档目录下的 `XIAO-Shell-Sense_snap.part`、`XIAO-Shell-Sense_clip.part`），完成后再改名，掉电或写满时不会留下看似正常的坏文件；下次启动时清理。
  - 每次写入前检查剩余容量：低于 **100 MB 与总空间 10% 中的较小值**时按时间升序自动删除最早的抓拍文件（未校时的 `boot_*` 目录排在最前），只删 `/sdcard/XIAO-Shell-Sense/` 中符合本固件命名格式的文件，保障 7×24 长期无人值守运行。正在下载或只读的文件跳过；单次最多尝试 256 个、删除 64 个，没处理完的下次接着清理。
- **无 SD 卡优雅降级**：开机挂载 SD 卡失败时，不进入死循环，自动切换为 **PSRAM 环形内存相册**（保留最近 8 张静态 JPEG，暂不录 AVI 分片），Web 看板与 Home Assistant 抓拍通知照常工作，确保未插卡用户在 CodeCraft Hub 一键烧录后也能立刻体验完整界面。

### 3.4 Home Assistant MQTT 自动发现（`ha_discovery` + `ha_mqtt`）

直连用户局域网 Mosquitto，节点 ID 取 `XIAO-Shell-Sense_<MAC后6位>`，根主题 `XIAO-Shell-Sense/<node_id>/...`，利用 Home Assistant 标准 MQTT Discovery（前缀 `homeassistant/`）自动注册以下实体，零手写 HA 配置：

| 实体类型 | 发现主题后缀 | 作用与行为 |
|---|---|---|
| `camera` | `camera/<id>/snapshot/config` | 展示最新抓拍的草龟/相手蟹现场 JPEG（主题 `.../snapshot/image`，raw JPEG payload） |
| `binary_sensor` | `binary_sensor/<id>/presence/config` | `ON` = 刚检测到目标活动/录制中，`OFF` = 冷却后恢复；可直接作为 HA 自动化触发条件推送手机带图通知 |
| `sensor` | `sensor/<id>/today_count/config` | 今日累计抓拍次数，含自动与手动（跨零点重置，Q25） |
| `sensor` | `sensor/<id>/storage/config` | 存储状态（SD 卡剩余 GB，或正在使用内存） |
| `sensor` | `sensor/<id>/daily_brief/config` | 最新一条 AI 观察简报文本（触发 SenseCraft LLM 时更新，否则为 `未启用`） |
| `button` | `button/<id>/capture/config` | 在 HA App 中一键远程触发板子立即抓拍一张 |
| `button` | `button/<id>/brief/config` | 在 HA App 中一键手动触发生成今日观察简报（控制额度消耗） |

- 配置 `availability_topic`：设备连上后发布 `online`，并在连接时把 `offline` 作为遗嘱消息（LWT，Last Will and Testament）预先交给 Mosquitto。设备断电或掉线时来不及自己通知，由 Mosquitto 代为发布，HA 随之显示设备离线。
  - 服务器超过心跳间隔的 1.5 倍收不到消息才判定断开。`esp-mqtt` 默认间隔 120 秒，最长约 3 分钟才显示离线；本项目设为 30 秒，约 45 秒。
  - 主动断开时服务器会丢弃遗嘱，所以断开前由设备自己发布 `offline`。
- **控制写入 Home Assistant 数据库的次数**：recorder 只在状态或属性变化时新增记录，所以变化频繁的值要先处理再发布（Q4）：
  - 所有状态只在值变化时发布，不用 `force_update`，也不附带每次都变的属性。
  - 存储状态写成保留一位小数的 GB（如 `SD 12.4 GB`）或 `内存`，最多每 10 分钟发布一次；SD 与内存之间切换时立即发布。
  - 每次活动只产生在场状态的两次变化与今日次数的一次变化；简报每天最多一次。
- 当 `mqtt_uri` 为空时，完全跳过 MQTT 客户端启动，设备退化为纯局域网 Web 模式，不产生任何重连日志噪音。

### 3.5 CodeCraft Hub 烧录表单与可选 SenseCraft LLM（`codecraft_config` + `sc_llm_client`）

- **引入方式与协议合规**：直接复制 `Seeed-Solution/codecraft-ai-hardware` 的 `platforms/esp-idf/components/codecraft_config/` 到本仓 `components/codecraft_config/`，保留原 Apache-2.0 文件头，并在本仓根目录新增 `NOTICE` 文件注明上游归属与改动。唯一改动是让 `CMakeLists.txt` 支持用 `CODECRAFT_CONFIG_TARGET_FILE` 指定 `target.json` 路径（Q9、Q13）。
- **`app-config.json` 表单字段**（遵循 `esp-application-configuration.md` 契约，不把任何真实密码/密钥写入默认值）：

| Key | 显示名称 | 类型 | 必填 | 默认值 / 约束 |
|---|---|---|---|---|
| `wifi_ssid` | Wi-Fi 名称 | string | 否 | max 32 bytes；留空则仅开 SoftAP |
| `wifi_password` | Wi-Fi 密码 | string (secret) | 否 | max 63 bytes |
| `mqtt_uri` | Home Assistant MQTT 地址 | string | 否 | 默认 `""`，如 `mqtt://192.168.1.10:1883` |
| `mqtt_user` | MQTT 用户名 | string | 否 | max 64 bytes |
| `mqtt_password` | MQTT 密码 | string (secret) | 否 | max 64 bytes |
| `device_name` | 设备名称 | string | 否 | 默认 `"ShellSense"`，max 32 bytes |
| `detect_sensitivity` | 检测灵敏度 | integer | 否 | 默认 `50`，范围 `10..95` |
| `clip_duration_s` | 视频分片时长（秒） | integer | 否 | 默认 `10`，范围 `5..30` |
| `cooldown_s` | 触发冷却时间（秒） | integer | 否 | 默认 `30`，范围 `5..600` |
| `timezone` | 时区 | string | 否 | 默认 `CST-8`（北京时间），POSIX 格式；影响文件日期、今日次数清零与 20:00 简报 |
| `ov5640_low_heat` | OV5640 镜头降温（0关/1开） | integer | 否 | 默认 `1`，范围 `0..1`，只对 OV5640 生效（Q17） |
| `enable_sc_llm` | 启用 SenseCraft AI 每日简报（0关/1开） | integer | 否 | 默认 `0`，范围 `0..1` |
| `api_origin` / `device_eui` / `device_key` / `org_id` | SenseCraft 官方 Dev Kit 注入键 | string（`device_key` secret） | 否 | 供 CodeCraft Hub 烧录时自动注入，不提示用户手填 |

- **应用 ID** 为 `yuangezhizao.XIAO-Shell-Sense`。表单参数按它存放在 NVS 中，发布后改名会让用户重新填写。
- **表单与 Kconfig 的分工**（Q19）：

```mermaid
flowchart LR
    K["Kconfig<br/>idf.py menuconfig"] -- "编译进固件" --> F["固件"]
    A["app-config.json<br/>表单字段与默认值"] -- "编译进固件" --> F
    F -- "烧录" --> D["设备"]
    H["CodeCraft Hub 表单<br/>用户填写"] -- "USB 串口写入" --> N["设备 NVS"]
    N -- "启动时读取" --> D
```

- **SenseCraft LLM 额度保护设计**：
  - 仅在 `enable_sc_llm == 1` 且收到**显式触发**（Web 按钮、HA 按钮或每日 20:00 定时最多 1 次）时才发起 `POST /deviceapi/ai-services/v1/chat/completions`（`Authorization: Device <Base64(EUI:DeviceKey)>`，不传 `model` 字段，`max_tokens = 120`）。
  - 每次简报仅发送当日结构化统计（设备名、今日抓拍次数、首次/末次活跃时间、总录制时长），单次约 120 input + 80 output token；每天最多 1 次，完美落在每设备每月 ~31 次免费额度内。
  - **开发测试零消耗**：在宿主机单测和局域网联调阶段，将 `api_origin` 指向本机轻量 Python Mock 服务（或保持 `enable_sc_llm = 0`），仅在最终真机验收与录屏演示时执行 1~2 次真实调用。
- **诚实界定 AI 环节**：README 与参赛文档明确说明——V1 端侧采用轻量化 ROI 视觉前景变化检测（保证零训练跨物种通用），云端采用 SenseCraft LLM 生成宠物生态观察简报；端侧专用深度视觉分类模型与离线语音唤醒为 V2 路线，绝不把纯运动检测夸大为深度学习模型。

### 3.6 内置中文 Web 看板与可选 I2C OLED（`web_ui/` + `oled_hal`）

- **Web 看板（`web_ui/index.html`）**：
  - 单文件 HTML/CSS/JS（零外部 CDN 依赖，局域网离线秒开），构建时经 `gzip` 压缩以 `EMBED_FILES` 嵌入固件（gzip 是二进制，不能用会在末尾补 `\0` 的 `EMBED_TXTFILES`）；同时支持在开发机浏览器直接打开并切换到内置 Mock 模式预览全部 UI 交互（对齐你 `ESP-Pocket2` 免烧录看 UI 的习惯）。
  - 页面功能：实时画面与手动抓拍/录制按钮、Canvas 拖拽框选 ROI 与灵敏度调节、按日期浏览抓拍照片与 AVI 分片一键下载、Home Assistant 状态与一键生成 AI 观察简报、SoftAP 配网设置页。
- **可选 0.96 寸 SSD1306 OLED（`oled_hal`）**：
  - 开机仅扫描 `I2C0`（SDA=`D4`/GPIO5，SCL=`D5`/GPIO6）地址 `0x3C`；若 ACK 成功则初始化 128×64 显存，不用 LVGL，仅用轻量 8×8 ASCII 字体分页/四行展示：
    1. 第 1 行：`ShellSense` + 状态（`SCAN` 巡检 / `REC` / `COOL` / `AP` / `ERR`，最多 5 个字符，保证与标题之间有空格）
    2. 第 2 行：IP 地址（如 `192.168.1.42`）或 AP 名
    3. 第 3 行：`MQTT:OK` / `OFF` + `SD:12.4G` / `RAM`
    4. 第 4 行：`TODAY: 12`（今日抓拍数）+ 最近触发时间

---

## 4. 工程目录、构建与分区规划

### 4.1 目录结构

```text
XIAO-Shell-Sense/
├── CMakeLists.txt                  # ESP-IDF v6.1.1 顶层工程
├── partitions.csv                  # 8 MB Flash 分区表（factory 3 MB）
├── sdkconfig.defaults              # esp32s3 / 8MB Flash / Octal PSRAM / USB Serial JTAG
├── AGENTS.md                       # 开发约定与常用命令
├── app-config.json                 # CodeCraft Hub 烧录参数声明
├── target.json                     # codecraft_config 的串口方式与烧录波特率
├── NOTICE                          # Apache-2.0 上游归属（codecraft_config 等）
├── LICENSE                         # Apache-2.0（已有）
├── README.md                       # 中文为主的开源说明、接线与复现文档（注明社区参赛作品）
├── components/
│   └── codecraft_config/           # 源自 Seeed-Solution/codecraft-ai-hardware（Apache-2.0）
├── main/
│   ├── CMakeLists.txt
│   ├── Kconfig.projbuild           # 开发者参数，idf.py menuconfig 中的「XIAO-Shell-Sense」
│   ├── idf_component.yml           # espressif/esp32-camera、espressif/cjson、espressif/mqtt 等
│   ├── main.c                      # app_main 编排与 FreeRTOS 任务启动
│   ├── core/                       # 纯 C 核心算法与协议（零 ESP-IDF 依赖，可宿主机单测）
│   │   ├── roi_detector.c/.h
│   │   ├── avi_writer.c/.h
│   │   ├── ha_discovery.c/.h
│   │   ├── storage_policy.c/.h     # 归档路径、清理顺序与路径校验
│   │   ├── status_text.c/.h        # OLED 四行文本
│   │   └── daily_brief.c/.h
│   ├── hal/                        # 硬件适配层
│   │   ├── cam_hal.c/.h
│   │   ├── sd_storage.c/.h
│   │   └── oled_hal.c/.h
│   └── net/                        # 网络与服务层
│       ├── wifi_mgr.c/.h
│       ├── web_server.c/.h
│       ├── ha_mqtt.c/.h
│       └── sc_llm_client.c/.h
├── web_ui/
│   └── index.html                  # 单页中文前端源码（支持本地浏览器 Mock 预览）
├── tests/
│   └── host/                       # 宿主机 gcc/ctest 单元测试（覆盖 main/core/ 全部模块）
├── scripts/
│   ├── build_web_ui.py             # 压缩 web_ui/index.html → 生成嵌入头文件/gz
│   └── package_factory_bin.py      # 调用 esptool merge_bin 输出 dist/XIAO-Shell-Sense-factory.bin + manifest.json
└── docs/superpowers/
    ├── specs/2027-01-01-xiao-shell-sense-v1-design.md
    └── plans/2027-01-01-xiao-shell-sense-v1.md
```

### 4.2 Flash 分区表（8 MB Flash）

| Name | Type | SubType | Offset | Size | 用途 |
|---|---|---|---|---|---|
| `nvs` | data | nvs | `0x9000` | `24K` | Wi-Fi、`codecraft_config` 参数、ROI 坐标、射频校准数据 |
| `phy_init` | data | phy | `0xf000` | `4K` | 预留 PHY 初始化数据区，当前配置未启用（初始化数据编译在固件内） |
| `factory` | app | factory | `0x10000` | `3M` | V1 主固件（预留充足余量给 V2 `esp-sr` / 端侧模型） |
| `storage` | data | spiffs | `0x310000` | `512K` | 预留本地轻量配置/日志区 |

### 4.3 合并工厂固件产出（适配 CodeCraft Hub 一键烧录）

- 使用 `esptool --chip esp32s3 merge_bin` 将 `bootloader.bin`（`0x0`）、`partition-table.bin`（`0x8000`）与 `XIAO-Shell-Sense.bin`（`0x10000`）合并为单一 `dist/XIAO-Shell-Sense-factory.bin`（烧录地址 `0x0`），并同步生成匹配 `app-config.json` 与 `serial-json-v2` 协议的 `dist/manifest.json`。
- `sensecraft_capabilities: ["LLM"]` 不写进 `app-config.json`：上游 `esp-application-configuration.md` 规定它只属于 Hub 的 `flash-firmware` 配置，声明了四个官方键时由 `sensecraft-cli firmware import-release` 添加。上游 manifest 由 `codecraft firmware merge` 生成（含 `app_config_sha256` 等字段），自行生成的 manifest 能否被 Hub 接受，须在打包任务开始前查证。

### 4.4 参赛交付物

依据 [AI 造物大赛条款](https://sensecraft.seeed.cc/wiki/zh/codecraft-hub/docs/ai-creation-contest-terms)（2026-12-24 修订）：

- 必须先注册 CodeCraft Hub 账号并填写报名表，只发布作品不算有效参赛。
- 作品材料：项目介绍、硬件清单、实机演示视频、接线与部署指南、公开源代码、开源许可证、个人原创贡献说明。
- 投稿截止为北京时间 2027-01-25 23:59，之后不能新增或修改影响评审的核心功能，所以要参评的功能必须在此之前发布。
- 传播达人奖（可选）：小红书笔记带 `#maker` 与 `#seeed AI造物大赛`，附 Hub 项目链接，并在截止前登记。

---

## 5. 验证与验收标准

| 编号 | 层次 | 验证内容与通过标准 |
|---|---|---|
| **V1** | 宿主机单元测试 | `tests/host/` 覆盖 `roi_detector`（正常触发/防抖/全局开灯抑制/冷却）、`avi_writer`（RIFF/MOVI/IDX1 结构合法性，可用 `ffprobe` 解析校验）、`ha_discovery`（JSON 字段合法）、`daily_brief`（Prompt 构造与非流式 JSON 响应解析）；全部用例通过且 0 警告 |
| **V2** | Web UI 离线预览 | 在本机浏览器打开 `web_ui/index.html`（Mock 模式），ROI 拖拽、相册预览、参数保存、AI 简报按钮交互正常 |
| **V3** | ESP-IDF v6.1.1 编译与打包 | `idf.py build` 0 错误通过；`idf.py size` 确认 `factory` 占用 < 2.5 MB；产出 `dist/XIAO-Shell-Sense-factory.bin` 与 `dist/manifest.json` 且格式通过校验 |
| **V4** | 真机基础点亮与相机兼容 | 烧录 `factory.bin` 到 `XIAO ESP32S3 Sense`，串口日志确认自动识别相机型号、8 MB Octal PSRAM 生效、FAT32 microSD 挂载成功（拔卡时平滑降级到 PSRAM 不崩溃） |
| **V5** | 烧录表单与配网 | 通过 CodeCraft Hub 预览页或串口 `serial-json-v2` 写入 Wi-Fi 与 Mosquitto 参数，重启后自动连网并可经 `shellsense.local` 或 IP 打开 Web 看板；未填 Wi-Fi 时自动拉起 SoftAP |
| **V6** | 视觉触发与 AVI 分片实测 | 在龟缸/蟹缸实机对准晒台/活动区框选 ROI，宠物进入 ROI 后自动保存高清 JPEG + 10 秒 `.avi` 分片，在电脑/手机可正常播放，连续运行 ≥ 30 分钟无过热重启或内存泄漏 |
| **V7** | Home Assistant 联动实测 | Mosquitto 收到 Discovery 配置，HA 自动出现 7 个实体；宠物触发抓拍后 HA 相机刷新现场图、手机收到带图推送通知；HA 远程抓拍按钮可用 |
| **V8** | 可选 OLED 与 SenseCraft LLM | 接 0.96 寸 SSD1306 到 `D4/D5` 正常显示 4 行状态，拔屏重启无报错；开启 `enable_sc_llm=1` 后手动触发 1 次生成中文观察简报并推送至 HA |

### 5.1 在没有真机时验证

| 层次 | 做法 | 能发现什么 |
|---|---|---|
| 宿主机单测 | `tests/host/`，同一批用例编译成普通版与内存检查版（ASan/UBSan） | 算法错误；越界、释放后使用、泄漏、整数溢出等 |
| 整机模拟 | 乐鑫 [esp-emulator](https://github.com/espressif/esp-emulator) 直接运行合并后的固件 | 启动、外设驱动、存卡、降级、串口写参 |
| 界面 | 网页在浏览器中用 Mock 模式打开；OLED 由 esp-emulator 截图 | 布局与交互 |

- esp-emulator `v1.7.0` 支持 ESP32-S3 的 DVP 摄像头、SPI SD 卡、I2C、Octal PSRAM 与 Wi-Fi；ESP-IDF 自带的 QEMU 不支持 S3 的 I2C、通用 SPI 与 Wi-Fi。
- 模拟器只有 OV2640 与 OV5647 传感器，不能验证 OV3660、OV5640 与降温设置；画质、温度、功耗与耗时以真机为准。
- 用法见 plan 附录 A.1。

---

## 6. 风险与应对

| 风险 | 影响 | 应对策略 |
|---|---|---|
| `ESP-IDF v6.1.1` 下某个三方组件出现编译或运行时兼容问题 | 拖慢 V1 交付节奏 | 最小 `esp32-camera + mqtt + cjson + codecraft_config` 冒烟编译已在 `v6.1.1` 通过；后续若仍遇阻，先汇报作者，再在 6.x 内逐个小版本回退（Q12） |
| 缸壁玻璃反光或室内开关灯导致误抓拍 | SD 卡充斥无效照片、HA 推送骚扰 | 推荐俯拍/斜上方无玻璃遮挡机位；算法层内置 ROI 外全局亮度突变抑制 + 连续帧防抖 + 冷却期 |
| 连续拍照引起板卡发热（Wiki 实测无散热片 63.6 °C） | Wi-Fi 掉线或相机采帧异常 | 巡检降频至 1~2 秒/帧；Web 实时流闲置 3 分钟自动停流；建议粘贴随板附带散热片 |
| `GPIO21` 与板载橙色 LED 共用 SD 卡 CS | 误操作 LED 会导致 SD 卡读写失败 | 在代码与头文件中将 GPIO21 严格划归 SD 卡 CS，禁止任何 LED 闪烁逻辑触碰 GPIO21 |
| 复用 `codecraft_config` 时 `target.json` 路径耦合 | 原组件默认向上查 `../../target.json` | 用 `CODECRAFT_CONFIG_TARGET_FILE` 指向本仓根目录的 `target.json`（Q13），不引入整套 `codecraft-ai-hardware` 目录结构 |

---

## 7. 设计决策 QA

**Q1. V1 为何聚焦视觉抓拍 + 视频分片 + HA + 烧录表单，把离线语音唤醒（`esp-sr`）和 SenseCraft ASR 推迟到 V2？**

结论：V1 优先保障 1~2 天内完成真机验收并上架抢占大赛前 20 名（当前去重仅 17 人，公开空位仅剩 3 个）；`esp-sr` 音频模型裁剪、PDM 增益调参及语音交互测试耗时占比大，留到 V2 迭代更新更稳妥（§1）。未采纳「V1 一次性做完全部音视频 AI 功能」，因其延期风险会直接错失前 20 名窗口。

**Q2. V1 视觉触发为何选「本地 ROI 区域背景差分」而非一上来训练端侧草龟分类模型？**

结论：V1 采用本地 ROI 灰度背景差分 + 面积/持续帧防抖 + 光照突变抑制，V2 再叠加端侧分类模型做二次校验（§3.2）。理由：① 零模型训练成本，一套固件同时覆盖中华草龟、相手蟹以及社区其他用户的猫/仓鼠/鱼缸，显著提升「下载 × 3」转化率；② 宿主机即可编写单测并拿实拍样图快速调参。代价：复杂动态背景（如强水流波纹）需靠用户框选干燥晒台/食盆 ROI 或调低灵敏度规避。

**Q3. 为何选 `ESP-IDF v6.1.1` 而非 `v5.5.7`？**

结论：选用 ESP-IDF 6.x 当前最新稳定版 **`v6.1.1`**（2026-11-16 发布）（§4）。理由：`codecraft-ai-hardware` 的 `codecraft_config` 依赖 IDF 6 拆分后的 `esp_stdio` 与 `espressif/cjson`，选 `v6.1.1` 可直接复用无需回改依赖；同时已查证 `espressif/esp32-camera` 已合并 IDF 6.1 适配提交（`23d1da7`）。代价：上游板卡工程写明的版本是 `v6.0.2`，`v6.1.1` 的兼容性须自行验证；遇阻时的回退顺序见 Q12。

**Q4. 为何采用 Home Assistant MQTT Auto-Discovery 而非仅做 Webhook？**

结论：直连作者家中已部署的 Mosquitto Broker，走标准 MQTT Auto-Discovery 自动注册 7 个实体（§3.4）。理由：用户在 HA 侧零手写 YAML 即可直接获得实时最新抓拍图、在场状态、历史计数与远程按钮，且天然支持 HA 手机 App 带图推送；未配置 `mqtt_uri` 时自动静默关闭，不影响无 HA 用户的纯单机 Web 体验。7 个实体的种类与名称由作者确认；作者启用了 recorder，剩余空间这类频繁变化的值降低精度并限制发布频率（§3.4）。

**Q5. 视频分片为何选 MJPEG AVI 而非 MP4 / H.264？**

结论：封装标准 MJPEG AVI（`.avi`）分片写入 SD 卡（§3.3）。理由：ESP32-S3 无硬件 H.264 编码器，软编帧率极低且耗尽算力；摄像头本身输出硬件压缩 JPEG，直接按 RIFF/AVI 协议流式封装几乎零 CPU 占用、跨端播放器原生支持。乐鑫的摄像头录像例程 [`video_recorder`](https://github.com/espressif/esp-iot-solution/tree/master/examples/camera/video_recorder) 同样录成 AVI；[`esp_h264`](https://github.com/espressif/esp-h264-component/blob/master/esp_h264/README.md) 在 S3 上软件编码 320×240 的官方实测约 11 fps。MP4 的文件头大小随数据变化，不如 AVI 适合边录边写。代价：相同画质下文件体积大于 H.264，通过 `VGA @ 5~8 fps`、默认 10 秒分片与自动 FIFO 循环覆盖控制空间占用。

**Q6. 为何坚持「纯单板可用 + 0.96 寸 SSD1306 I2C OLED 自动探测」，放弃 SPI 彩屏 / 墨水屏与 LVGL？**

结论：保留板载 SD 卡（SPI2），仅将 `D4/D5`（I2C0）留给可选 0.96 寸 SSD1306 OLED 并用极简驱动自动探测（§2.2、§3.6）。理由：① Sense 卡槽已占用 `D8/D9/D10` 硬件 SPI 且带阻容上拉，强接 SPI 屏或 4.2 寸墨水屏会导致引脚枯竭与总线冲突，且大幅提高他人复现门槛、拉低「下载 × 3」；② 0.96 寸 SSD1306 仅需 4 根线，方便开发调试看 IP 与计数，无屏时静默跳过，且无需引入 LVGL 增大固件体积与复杂度。

**Q7. SenseCraft 云端 AI 服务为何仅在 V1 接入纯文本 `LLM` 每日简报，且默认关闭？**

结论：经核查 `codecraft-capabilities-llm` 接口规范，SenseCraft 云端 LLM 目前**仅支持纯文本**，不支持直接传图做多模态视觉识别（§3.5）。因此视觉检测在板端完成，云端仅以可选开关接入 `LLM` 生成每日宠物观察简报（1 次/日刚好匹配每月 ~31 次免费额度），开发期默认关闭并支持本地 Mock，避免提前耗尽演示额度。

**Q8. 为何采用 USB 5 V 持续供电而非锂电池为主？**

结论：V1 定位为缸边 USB 5 V 持续供电（§2.1）。理由：XIAO ESP32S3 Sense 在电池供电的 Wi-Fi + 拍照工况下平均约 155 mA（Seeed Wiki），800 mAh 锂电池按标称容量计算约 5 小时，实际续航未测量；室内龟缸/蟹缸旁拉 Type-C 供电最稳定，且可通过低频巡检与自动停流将板温控制在安全范围。

**Q9. 仓库命名、开源许可证与上游归属如何确定？**

结论：经 `gpt-6.3-astra` 与 `claude-opus-5.6`（均 `high` 思考等级）独立评议后确定——仓库名 **`XIAO-Shell-Sense`**、应用名 **`ShellSense · 壳间视界——龟蟹 AI 观察哨`**、许可证 **`Apache License 2.0`**、Git 哈希 **`SHA-1`**（与作者其余 11 个仓库一致）。理由：与 `ESP-IDF`、`esp32-camera`、`codecraft_config` 三大核心上游同协议，且带明示专利授权；链接进固件的 `cJSON` 是 MIT 许可，发布时须附上它的版权与许可声明；复用 `codecraft_config` 时同步维护根目录 `NOTICE` 并注明上游归属与改动，README 明确标注「社区参赛作品，非 Seeed 官方项目」。

**Q10. 为何暂不在 V1 之前先补 `.cursor/Dockerfile` 和 GitHub Actions CI？**

结论：先在当前环境手动安装 ESP-IDF v6.1.1 完成 V1 开发、宿主机单测与真机验收，抢下大赛前 20 名后再以独立 PR 补充 Cloud Agent 环境与 GitHub CI。未采纳「先做基建 PR 再写代码」，因为基建调试周期较长，会挤占宝贵的参赛抢位时间。

**Q11. 由谁写代码、由谁审查？**

结论：当前会话负责调度、环境与打包（Task 2、Task 6），`openai-codex/gpt-6.3-astra`（`high`）子代理依次实现 Task 3–5，不并行写代码。每个 Task 完成后换一个模型审查：Astra 写的由 `reviewer-neon` 审，当前会话写的由 `reviewer-astra` 审；这类审查作者已一次性授权。合并前的整体审查由 `reviewer-neon` 与 `reviewer-astra` 各自独立完成，开始前仍须征得作者同意。未采纳由 Opus 参与审查（作者决定）。代价：整体审查时 Astra 会审到自己写的代码，这部分主要依靠 Neon 的独立结论。审查通过后，修复并入对应的功能提交。

**Q12. ESP-IDF v6.1.1 遇到阻塞时回退到哪个版本？**

结论：只在 6.x 内逐个小版本回退，直到可用：`v6.1.1 → v6.1 → v6.0.3 → v6.0.2 → v6.0.1 → v6.0`，每次切换前先告知作者（§6）。未采纳直接退到 `v5.5.7`，因为 `codecraft_config` 依赖 IDF 6 拆分出的 `esp_stdio`，留在 6.x 不需要回改依赖。

**Q13. `codecraft_config` 在上两级目录找 `target.json`，本仓怎么接入？**

结论：在组件的 `CMakeLists.txt` 中增加可选变量 `CODECRAFT_CONFIG_TARGET_FILE`，由顶层 `CMakeLists.txt` 指向本仓根目录的 `target.json`；未设置时行为与上游相同（§3.5）。理由：改动只有几行构建脚本，串口收发仍用上游代码。原样复制已实测编译失败（上两级在仓库外）。未采纳 `CODECRAFT_CONFIG_SHARED_CONSOLE`：那种模式下组件不读串口，须自己写读取任务，出错时 Hub 表单的参数就写不进设备。代价：同步上游时须保留这处改动。

**Q14. ESP-IDF 工程要不要放进子目录？**

结论：放在仓库根目录（§4.1）。放到两级子目录（如 `firmware/XIAO-Shell-Sense/`）可以不改 `codecraft_config`，但本仓只有一个固件，克隆后就不能直接 `idf.py build`，CI、打包脚本与 README 也都要带路径。以后同一仓库需要放多个固件时再移动。

**Q15. 宠物趴着不动时要不要反复抓拍？冷却时间设多少？**

结论：不反复抓拍。冷却结束后以当时的画面作为新基准，到来、离开或明显移动时才触发（§3.2）。冷却时间用已有的 `cooldown_s` 配置，默认 30 秒、范围 5~600 秒，建议龟缸 60 秒、蟹缸 30 秒。未采纳「只要还在区域内就每次冷却后都拍」，因为草龟长时间晒背会刷屏并占满 SD 卡。代价：离开时也会抓拍一次，画面里可能已经没有宠物。

**Q16. 草龟和相手蟹要用不同的检测配置吗？怎么减少螃蟹漏拍？**

结论：两者用同一套逻辑。V1 只判断画面变化，不识别物种；每块板子可以单独设置 ROI、灵敏度与冷却时间来适应不同的缸（§3.2）。首次命中后以约 250 ms 的间隔快速确认，减少螃蟹跑出画面造成的漏拍。代价：在两次巡检之间就跑完的动作仍会漏拍；识别物种留到 V2。

**Q17. OV5640 发热怎么处理？**

结论：采用 Seeed Wiki 的 OV5640 降温设置（寄存器 `0x302C` 的 bit[7:6] 置 0，降低 IO 驱动能力），做成配置项 `ov5640_low_heat`，默认开启，只在探测到 OV5640 时写入（§3.5）。Wiki 称连续推流时镜头芯片可从 70 °C 以上降到约 54 °C。代价：极端情况下可能增加噪点，画质由真机验收确认，不满意时关闭配置项即可，不需要改代码。

- **原理**：该寄存器控制传感器数据与时钟引脚的输出驱动能力，默认 4 倍，改为 1 倍后引脚翻转时的电流变小，发热随之减少。驱动弱则信号边沿变慢，抗干扰能力下降，所以可能出现噪点。
- **只能缓解**：Wiki 说明发热的主因是传感器内部稳压器的压降，软件消除不了。
- **适用型号**：只用于 OV5640。OV2640 没有这个寄存器；OV3660 的驱动中有同名寄存器，但 Wiki 没有对它的建议与测试，所以不写。

**Q18. SD 卡挂载失败或运行中出错时怎么处理？**

结论：改用 PSRAM 相册继续工作，直到下次重启再尝试挂载；任何情况下都不自动格式化用户的卡（§3.3）。未采纳自动格式化，因为卡上可能有用户的其他文件；未采纳运行中反复重挂载，因为 V1 优先保证不崩溃。代价：插回卡后须重启才恢复存卡。

**Q19. 配置放在 `app-config.json` 还是 Kconfig？**

结论：用户要改的放 `app-config.json`，开发者调试用的放 `main/Kconfig.projbuild`，同一项只放一处（§3.5）。

- `app-config.json`：烧录后写入 NVS，不用重新编译，每台设备可以不同；如 Wi-Fi、MQTT、灵敏度、冷却时间。
- Kconfig：编译时确定，用 `idf.py menuconfig` 修改；如巡检与确认间隔、确认帧数、JPEG 质量、录像帧率、清理阈值。
- 密码与密钥不能放 Kconfig，否则会编进公开的固件。引脚由板子决定，留在 `main/hal/board_pins.h`。

**Q20. 名称怎么统一？**

结论：技术标识一律用仓库名 `XIAO-Shell-Sense`，包括工程名、固件文件名、日志标签、应用 ID、SD 卡目录、MQTT 节点与主题。`ShellSense · 壳间视界` 只作为给人看的作品名（Q9），用于 README、参赛页面、默认设备名、OLED 标题、配网热点与网页地址。

- 配网热点为 `ShellSense-XXXX`（`XXXX` 取自 MAC），共 15 个字符，OLED 一行放得下；网页地址为 `shellsense.local`，主机名不区分大小写。两者要由人查看和输入，所以用较短的作品名。
- 没有全部用仓库名：它有 16 个字符，会占满 OLED 第一行，显示不了状态。没有全部用作品名：作者其他 ESP-IDF 仓库的工程名都与仓库名相同。
- 配置宏的前缀是 `CONFIG_XIAO_SHELL_SENSE_`，宏名不能含连字符。
- NVS 命名空间用 `shell_storage`：[NVS 文档](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/storage/nvs_flash.html)规定最长 15 个字符，仓库名有 16 个。
  - **格式**：只要求是 ASCII，大小写都可以并且区分大小写，官方没有命名规范。
  - **常见写法**是全小写，用下划线或连字符分隔：ESP-IDF 的 `dhcp_state`、`nimble_bond`、`storage`，RainMaker 的 `rmaker_group`，Matter 的 `chip-config`，ESPHome 的 `esphome`。
  - **没有选 `SHELL_STORAGE`**：C 语言中全大写通常是宏名，而存储名是宏的值，如 `#define RMAKER_GROUP_NVS_NAMESPACE "rmaker_group"`；代码中同样用宏 `STORAGE_NVS_NAMESPACE` 定义。

**Q21. 用什么做模拟运行与测试框架？**

结论：本 PR 在本机用 esp-emulator 验证，不入库；测试框架与 CI 放到后续 PR（§5.1、§8）。

- 整机模拟选 esp-emulator，不选 QEMU 与 Wokwi：QEMU 不支持 S3 的 I2C、通用 SPI 与 Wi-Fi，Wokwi 的硬件列表中没有摄像头。
- 宿主机单测目前用标准库 `assert` 加 CTest，一处失败后同一程序后面的检查不再运行。后续改用 Unity：ESP-IDF 自带，适合纯 C，失败时会打印期望值与实际值。没有选 Catch2，因为它要用 C++ 写用例。
- 整机测试后续用乐鑫的 `pytest-embedded`，它有 esp-emulator 插件（`pytest-embedded-espemu`），同一套用例也能连真机运行。

**Q22. 文件头、注释语言与第三方归属怎么处理？**

结论：自己写的 `.c`、`.h` 用乐鑫的块注释文件头，写版权人与许可证两行，空一行再写代码；注释用中文。空行没有硬性规定，用来分开许可声明与代码，ESP-IDF 源码约三分之二也是这样。上游 `codecraft_config` 的注释保持原样，归属写在 `NOTICE`。

- 文件头用 SPDX 格式，机器可以识别（[乐鑫规范](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/contribute/copyright-guide.html)）。作者与时间由 git 记录，不写进文件。构建与配置文件不写文件头。
- 版权行写成 `SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>`，这是 [REUSE 规范 3.3](https://reuse.software/spec-3.3/)「Format of Copyright Notices」一节推荐的格式：
  - **顺序**：规范建议依次写年份、姓名、联系方式，其中只有姓名必填。
  - **不加 `©`**：规范允许在年份前加，但标签本身已表示版权；ESP-IDF 源码也几乎都不加。
  - **保留邮箱**：不是必填，但规范建议写联系方式，个人作者也常写；该邮箱已在本仓首个提交中公开，没有增加泄露。
  - 没有选「姓名 © 年份」与「年份 © 姓名」：`©` 只能紧跟在标签之后，这两种不符合规范的顺序。
- 不翻译上游注释：能一眼看出不是自己写的代码，同步上游时也不会冲突。
- `NOTICE` 必须保留：上游带有 `NOTICE`，Apache-2.0 第 4(d) 条要求分发时带上相关归属声明。

**Q23. 网页与配网热点要不要密码？**

结论：局域网网页不设密码，在 README 写明同一网络中的人都能看到画面；配网热点设固定密码 `shellsense` 并写进 README。理由：配网时会提交家里的 Wi-Fi 密码，开放热点会让它以明文在空中传输。代价：固定密码是公开的，只能防止旁人直接监听，不能阻止知道密码的人连上热点。网页的写操作要求带自定义请求头，防止用户浏览其他网页时被借用来修改设置。

**Q24. 网页和烧录表单都能改设置时，以哪个为准？**

结论：谁后改听谁的。

- `codecraft_config` 只提供读取接口，所以网页的改动存在本项目自己的 NVS 中，并同时记下当时的表单值；表单值与记录不同，说明表单后来又改过，以表单为准。
- 重新提交相同的表单内容不算修改，因为组件对相同的值不产生新版本。
- 长按 `BOOT` 清除 Wi-Fi 时，用同样的办法忽略表单中现有的 Wi-Fi，否则重启后又会读回来。

**Q25. 手动抓拍算不算「今日抓拍次数」？**

结论：算。生成简报时把自动与手动的次数分开告诉模型（如「抓拍 12 次，其中手动 2 次」），避免把按按钮当成宠物活动；手动抓拍也不触发「检测到活动」。次数存入 NVS，重启不清零，跨零点清零。

**Q26. Wi-Fi 断开后怎么办？**

结论：一直自动重连，连续 1 分钟连不上就同时打开配网热点，连上后自动关闭；断网期间照常抓拍存卡。时长放在 Kconfig，编译后即宏 `CONFIG_XIAO_SHELL_SENSE_AP_FALLBACK_S`，默认 60。代价：路由器重启时热点会短暂打开。

**Q27. 怎么减少光线变化造成的误触发？**

结论：只用检测框外的画面估计整体明暗比例并补偿，证据不足时退回原始差值判断（§3.2）。

- **依据**：12 万组合成画面中，没有目标却触发的比例由 6.6% 降到 1.9%，正确拍到目标的比例由 71.2% 升到 77.5%；光线不变时两者相同。实拍背景叠加整体明暗变化时，误触发由 42%–49% 降到 0。
- **代价**：低反差目标恰好遇上光线变化时，少数情况不如原算法。身体挡光这类只盖住局部的阴影仍会触发，实拍片段中新旧算法次数相同。
- 没有用框内画面推断整体明暗：大龟占满检测框时会被当成整体变暗而漏拍。
- 没有要求「任何情况都不比原算法差」：画面过曝时，有没有目标得到的图可能完全相同，无法区分。

**Q28. 夜间画面偏暗怎么办？**

结论：V1 在 README 写明要补光，或把灵敏度调到 70–80；自动适应昏暗画面留到以后。

- **原因**：环境光不足，不是本项目改了参数。曝光相关设置全部是 `esp32-camera` 的默认值：自动曝光与自动增益已开启，增益上限为 8 倍（OV2640 最高支持 128 倍），没有开启夜间降帧延长曝光。
- **效果**：把实拍的龟放进实拍静止背景中移动，龟占画面 9% 时，灵敏度 50、70、80 分别拍到 40%、61%、84%；亮度提高一倍时，灵敏度 50 可拍到 77%。
- 没有现在就让门槛随亮度降低：拍到的比例升到 74%，但实拍静止片段的误触发由 18 次增加到 24 次，还要继续调。
- 提高增益上限或开启夜间降帧可能改善亮度，代价是噪点、拖影或帧率下降，须在真机上对比后再决定。

---

## 8. 后续路线（V2 与生态完善）

1. **V2 语音与端侧 AI 升级**：接入板载 PDM 麦克风（`GPIO41/42`）+ `esp-sr` 离线唤醒词 + SenseCraft `ASR` 语音饲养日志（记录喂食/换水同步至 HA）；利用 `sensecraft-ai-training` 采集实拍龟蟹数据集训练端侧分类模型，叠加在 ROI 检测之后作为二次过滤。
2. **测试与模拟**：宿主机单测迁移到 Unity；用 `pytest-embedded` 与 esp-emulator 做整机测试并接入 CI（Q21）。
3. **工程基建补齐**：补充 `.cursor/Dockerfile`、`environment.json`、GitHub Actions 自动编译与 `factory.bin` Release 打包流程，以及文档标题检查脚本。
4. **跨板扩展（可选）**：利用 Home Assistant 数据，让手头的 4.2 寸三色墨水屏（参考 `jcalendar`）或另一块 XIAO 展示“草龟月度晒背打卡日历”。
