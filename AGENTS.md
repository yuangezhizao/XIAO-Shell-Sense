# AGENTS

## 交互约定

- 始终使用中文，包括思考过程与回复（代码、路径、命令除外）。
- 进入开发、合并前的整体审查先征得作者同意。需求没有写清又影响使用方式、数据格式或文件结构时，用 `grilling` 技能提问，每个问题附推荐与理由；能自己查到的事实不问。
- 涉及外部工具或通行做法时，先查官方文档与最佳实践。
- 对齐的结论当轮写进 spec：做法进正文，结论与理由进 QA；实测结果进 plan 的验证证据。答疑时查到的、以后用得上的资料同样记录，并在回复中写明记到了哪里。

## 优先级

- 作者在对话中的当次指令优先于本文件，本文件优先于技能中的流程要求。superpowers 等技能的流程只作可选参考，不必为它停下或补做步骤；spec 与 plan 仍保留，代码入库后精简 plan，只留未入库的部分与以后用得上的做法。
- 因本文件或技能而停下、请求确认或偏离任务时，说明是哪个文件的哪一句。

## 项目

- Seeed Studio XIAO ESP32S3 Sense 的固件：对着龟缸、蟹缸检测画面变化，抓拍并录像，联动 Home Assistant。作品名 `ShellSense · 壳间视界`，用于 README、设备名、屏幕、配网热点与网页地址；技术标识一律用仓库名 `XIAO-Shell-Sense`（spec Q20）。
- 分层：`main/core/` 是纯 C，不得包含 ESP-IDF 或 FreeRTOS 头文件，能在电脑上测试；`main/hal/` 是硬件；`main/net/` 是网络。
- **GPIO21 只能作 SD 卡片选**，它与板载橙色 LED 共用，不得写任何 LED 代码。引脚只在 `main/hal/board_pins.h` 定义。
- **不得格式化用户的 SD 卡**，也不得删除本固件命名格式以外的文件。
- 配置：用户要改的放 `app-config.json`，开发者参数放 `main/Kconfig.projbuild`，同一项只放一处；密码与密钥不进源码、Kconfig、日志与表单默认值（spec Q19）。
- 开发时不调用真实的 SenseCraft AI 服务，额度留给验收与演示。

## 构建与测试

- ESP-IDF v6.1.1 在 `~/esp/esp-idf`：`. ~/esp/esp-idf/export.sh && idf.py build`，改开发者参数用 `idf.py menuconfig`。目标芯片由 `sdkconfig.defaults` 固定，不用 `set-target`；`sdkconfig` 不入库，改了默认值不生效时删掉它再构建。
- 宿主机单测，两种构建都要通过：

```bash
cmake -S tests/host -B build-host -G Ninja && cmake --build build-host && ctest --test-dir build-host --output-on-failure
cmake -S tests/host -B build-sanitize -G Ninja -DSANITIZE=ON && cmake --build build-sanitize && ctest --test-dir build-sanitize --output-on-failure
```

- 改了 `main/hal/` 或 `main/main.c` 时，再用 esp-emulator 运行合并后的固件（plan 附录 A.1）。模拟器不能代替真机，没有在真机上运行过的要写明。
- 改 `tests/` 时，故意改坏被测代码，确认测试会失败。

## 代码约定

- 自己写的 `.c`、`.h` 以下面的文件头开始，空一行再写代码；构建与配置文件不写：

```c
/*
 * SPDX-FileCopyrightText: 2027 yuangezhizao <root@yuangezhizao.cn>
 *
 * SPDX-License-Identifier: Apache-2.0
 */
```

- 注释用中文，只写代码看不出来的原因。
- `components/codecraft_config/` 来自上游，注释与代码保持原样；必须改动时在改动处标明，并更新 `NOTICE`。

## 提交约定

- 标题按 [cz-conventional-emoji](https://github.com/gaoac/cz-conventional-emoji/blob/v1.1.8/engine.js#L21) 的格式 `<type>(<scope>): <emoji> <描述>`，scope 必填，描述用一句中文动宾短语。
- 一个提交只做一件事，功能的测试放进该功能的提交。审查发现的问题与后续修正并入对应的功能提交，不留修复记录。
- 正文用「- 」要点写 diff 看不出的内容：原因、取舍、副作用；文末写 `Refs: docs/superpowers/specs/<文件>.md §X`。
- spec 与 plan 合为一个提交，放在 PR 的最后。
- 整理提交时保留 author time。PR 由作者合并。

## Cursor Cloud specific instructions

- 提交身份为 `Cursor Agent <cursoragent@cursor.com>`，带 SSH 签名，不带 `Co-authored-by`。提交与 rebase 前加 `env -u GIT_AUTHOR_NAME -u GIT_AUTHOR_EMAIL -u GIT_COMMITTER_NAME -u GIT_COMMITTER_EMAIL`。
- `cursor[bot]` 对本仓没有写权限，推送使用作者账号：`gh auth token --user yuangezhizao`；没有登录时请作者 `gh auth login`。
- `~/.gitconfig` 的 `insteadOf` 带有会过期的令牌：运行 `idf.py`、`cmake` 或克隆公开仓库前 `export GIT_CONFIG_GLOBAL=/dev/null`，提交时不能带这个变量，否则丢失身份与签名。输出 `git remote -v` 与推送报错前先打码。
