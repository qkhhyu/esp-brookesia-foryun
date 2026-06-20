# foryun 1.85 寸 Brookesia 正式应用适配规划

## 文档定位

本文档用于指导 SmartRing-Plus 1.85 寸 ESP32-S3 圆屏板从硬件 bring-up 基线进入正式应用开发。

板级引脚、硬件验证过程和故障排查保留在 [foryun_brookesia_board_bringup.md](./foryun_brookesia_board_bringup.md)。本文只维护应用目标、架构边界、开发阶段、验收标准和待决策项。

## 可靠性声明

本文档按以下三种状态描述事实，开发者不能把规划项当作已验证结果：

- **实物已验证**：本文“当前基线”列出的板级能力，证据在 bring-up 文档和对应基线提交中。
- **代码已核对**：chatbot 已有的模块、配置和构建行为已与当前仓库源码核对，但尚未在本板上运行。
- **待开发/待验证**：P0-P4 的工作项和验收标准，完成前不能对外宣称可用。

当前结论是“硬件基线可靠，应用路线可执行”，不是“chatbot 已经适配完成”。P0 的第一项任务就是建立后者的实物证据。

## 接手环境

- 仓库：`/home/zyu/source/esp-brookesia-foryun`
- ESP-IDF：`/home/zyu/esp/esp-idf`，当前基线使用 IDF 5.5。
- 目标板：`foryun_smartring_plus_1_85`，芯片为 ESP32-S3。
- 串口：当前机器通常为 `/dev/ttyACM0`；每次烧录前仍需用 `ls -l /dev/ttyACM*` 确认。
- 正式应用入口：`examples/agent/chatbot`。
- 硬件回归入口：`examples/service/device`，不得把正式业务继续写进其 bring-up dashboard。

开发者接手时先记录 `git rev-parse --short HEAD`，从该提交创建独立分支。工作区若已有不属于本任务的修改，不得清理或覆盖，应先报告。

## 阶段状态

| 阶段 | 状态 | 当前结论 |
| --- | --- | --- |
| 硬件 bring-up | 已完成 | 板级代码基线为 `f5fc6a6`，详见 bring-up 文档 |
| P0 正式应用基线 | 未开始 | 等待开发者按本文 P0 任务包实施 |
| P1 联网与对话 | 未开始 | 必须在 P0 审核通过后开始 |
| P2 圆屏 UI | 未开始 | 必须先获得 P1 稳定主链路 |
| P3 产品行为 | 未开始 | 产品决策待确认 |
| P4 发布准备 | 未开始 | 是否支持 OTA 待确认 |

## 当前基线

截至 2026-06-20，以下能力已在实物上验证：

- 360x360 ST77916 QSPI 圆屏、背光和 CST816S 触摸。
- LittleFS、SDMMC 1-bit、16MB 外部 Flash 和 8MB PSRAM。
- ES8311 单麦录音和扬声器播放，可在同一 I2S 总线上全双工工作。
- QMI8658A 加速度、陀螺仪和温度轮询采样。
- GPIO1 电池 ADC 读取链路。
- USB Serial/JTAG 编译、烧录和串口监控。

BAT_ADC 精确标定、软件模拟关机、充电状态硬件检测、IMU 中断、LCD TE 和 SD 4-bit 暂缓，不阻塞正式应用开发。

## 产品方向

第一阶段产品形态定为圆屏 AI 语音助手，优先复用 `examples/agent/chatbot`，不从 bring-up dashboard 继续堆业务代码，也不整包迁移外部资料中的小智应用。

首个可用版本需要形成以下闭环：

1. 首次启动可配网，重启后可自动联网。
2. 可通过单麦克风唤醒或开始语音对话。
3. AI 回复可从扬声器播放，并显示对应状态或表情。
4. 圆屏触摸可进入设置页，调节亮度和音量，并查看网络状态；更换网络通过清除配置后重新进入 SoftAP 配网完成。
5. 可查看网络、电池和存储等设备状态。
6. 异常断网、服务失败或资源缺失时，界面有明确状态且设备不会死机。

默认先接入 XiaoZhi Agent。Coze 和 OpenAI 保留框架能力，不进入首个版本的必测范围。

## 架构原则

### 板级层

`hal/brookesia_hal_boards/boards/foryun/foryun_smartring_plus_1_85/` 只保存稳定的硬件描述和通用设备能力，不放产品页面、交互流程或 Agent 业务逻辑。

### 服务层

优先复用 Brookesia 已有的 Device、Audio、WiFi、NVS、SNTP 和 Expression 服务。应用通过 service/helper 访问硬件，不直接复制 bring-up 阶段的底层 I2C、I2S 或 LCD 测试代码。

QMI8658A 当前没有对应的正式 Brookesia IMU 接口。首个版本不依赖 IMU；需要抬腕亮屏、姿态或手势功能时，再封装独立 board helper 或 service。

### 应用层

以 `examples/agent/chatbot` 为起点，先增加 foryun 板型配置并跑通原生功能。板型差异通过配置或小型适配模块解决，避免在通用 Agent、服务组件中加入仅适用于本板的条件分支。

bring-up dashboard 保留为硬件回归工具，不作为正式 UI 演进基础。

### UI 层

正式界面使用 LVGL 和现有 Emote/设置页结构。360x360 资源已经被 chatbot 构建系统支持，但所有页面仍需按圆形可视区重新检查：

- 主要文字、按钮和状态不得贴近四角不可视区域。
- 高频操作放在屏幕中央或圆周内侧。
- 滑动返回和设置入口需要兼容 CST816S 的实际坐标方向。
- 动画期间不能阻塞音频、网络或触摸任务。

## 开发阶段

### P0：建立正式应用工程基线

目标：让 `examples/agent/chatbot` 在 foryun 板型上完成编译、烧录和稳定启动。

工作项：

- 新增 chatbot 的 `sdkconfig.ci.board.foryun_smartring_plus_1_85`，内容至少包含 `CONFIG_IDF_TARGET="esp32s3"`，用于本地一致性和 CI 的板型发现。
- 复用 16MB 分区表和 360x360 表情资源，核对 app、model、anim_icon、LittleFS 分区容量。
- 生成 board-manager 配置并确认 Display、Touch、Storage、Audio 和 Battery 接口均被应用识别。
- 保持 `examples/service/device` 的 bring-up dashboard 独立，不复制其自绘 UI、QMI8658 轮询或底层音频测试代码到 chatbot。
- 适配本板 LEDC 背光：启动时设置一个非零默认/已保存亮度；本板没有独立 `gpio_backlight_control`，不能只调用 `SetDisplayBacklightOnOff(true)`。
- 核对 LVGL RGB565 颜色、360x360 刷新和 CST816S 坐标方向，不能只凭初始化日志判定显示通过。
- 记录构建、烧录命令和启动日志基线。

验收标准：

- 完整构建和烧录成功，无分区溢出。
- 屏幕可见且颜色正确，触摸方向正确；音频、LittleFS、SD 和 Battery 初始化结果有日志证据。
- 连续运行 30 分钟无崩溃或看门狗复位；提交启动后、10 分钟和30 分钟三次内存快照，不能出现持续单向下降且无法回收。

### P1：联网与 XiaoZhi 对话闭环

目标：完成设备从配网到一次完整语音问答的主链路。

工作项：

- 验证 SoftAP 首次配网、NVS 保存、重启自动重连和清除网络配置。
- 配置并启动 XiaoZhi Agent，验证设备激活流程。
- 调通 ES8311 单麦输入与 AFE/VAD/唤醒词参数。
- 验证录音上传、服务端回复、音频解码播放和打断流程。
- 明确无网络、鉴权失败、服务超时和重连时的状态机行为。

验收标准：

- 新设备可以仅通过手机完成配网。
- 冷启动联网后可以连续完成至少 20 轮语音对话。
- 播放、录音切换无持续啸叫、卡死或音频设备占用冲突。
- 断网后能提示并自动恢复，不需要重新烧录或清除全部 NVS。

### P2：圆屏 UI 产品化

目标：把示例界面整理为适合 360x360 圆屏日常使用的正式交互。

首版页面：

- 待机/表情页：显示空闲、聆听、思考、说话、离线和错误状态。
- 设置页：WiFi、亮度、音量、设备信息和恢复出厂设置。
- 设备状态：电池电压/估算电量、网络状态和存储状态。
- 配网/激活提示页：只显示完成当前步骤所需的信息。

验收标准：

- 所有文字和控件位于圆形安全区，无裁切或重叠。
- 触摸、滑动、亮度和音量控制在连续操作下响应稳定。
- Agent 状态变化与 UI 一致，不出现长时间停留在错误状态。
- 页面切换和表情动画期间语音链路不中断。

### P3：设备能力与产品行为

目标：补齐设备作为独立产品所需的控制和状态管理。

工作项：

- 通过 Device service 暴露亮度、音量、电池和存储信息。
- 增加低电提示策略；在 BAT_ADC 完成标定前，不依据当前百分比执行自动关机。
- 将 GPIO47 软件关机封装为受保护操作，需要明确确认或长按手势，避免误触。
- 定义息屏、唤醒、网络重连和空闲超时策略。
- 评估 XiaoZhi MCP 工具是否开放设备信息、亮度、音量和关机能力；关机工具默认不开放。

验收标准：

- 设置可持久化，异常重启后状态合理恢复。
- 低电和关机流程不会造成文件系统正在写入时直接掉电。
- Agent 调用设备工具时有参数范围检查和失败反馈。

### P4：稳定性与发布准备

目标：形成可重复构建、可回归和可交付的固件。

工作项：

- 进行联网、显示动画、录放音和电池采样并行压力测试。
- 记录内部 RAM、PSRAM、任务栈、CPU 占用和温升。
- 验证断网重连、服务器异常、SD 拔插、资源缺失和反复断电恢复。
- 固定默认配置、分区表、资源版本和烧录步骤。
- 建立最小冒烟测试清单和版本发布记录。
- 产品发布前关闭 `CONFIG_ESP_TLS_INSECURE` 和跳过证书校验的示例配置，确认服务端证书验证策略。
- 确认仓库、固件日志和构建产物中没有 WiFi 密码、API Key、私钥或量产设备凭证。

验收标准：

- 连续运行 24 小时无崩溃和不可恢复的功能失效。
- 多轮对话后内存占用保持稳定。
- 整片擦除后的首次启动，以及不擦 NVS 的串口升级两种路径均可正常启动。当前分区表只有 factory app，不包含 OTA 分区；若决定支持 OTA，必须先单独评审并重做分区容量规划。

## 待确认产品决策

以下决策不阻塞 P0，可以在对应阶段开始前确认：

- P1 前：XiaoZhi 服务端、设备激活和账号归属，以及量产设备的凭证下发方式。
- P1 前：默认唤醒词、是否保留触摸开始对话，以及单麦环境下的打断策略。
- P2 前：产品名称、视觉风格、默认表情和中文提示文案。
- P3 前：自动息屏时间、低电策略、是否向 Agent 开放设备控制工具。
- P4 前：是否需要 OTA、日志导出、恢复模式和量产测试入口。

在这些项目确定前采用 chatbot 示例默认行为，适配代码中不提前写死产品策略。

## 已知技术风险

- chatbot 会重新生成 managed components；需要确认本板 ST77916、CST816S 和 LittleFS 依赖不会在刷新后丢失。
- 本板 LEDC backlight HAL 初始亮度为 0，且没有独立背光开关 GPIO；chatbot 当前延时调用 `SetDisplayBacklightOnOff(true)` 会返回不支持，P0 必须改为能力感知的非零亮度初始化，否则可能黑屏。
- ES8311 单麦已经完成原始 PCM 采集，但 AFE、唤醒词模型和 Agent 编码链路仍需单独验证声道布局与增益。
- UI、表情资源、语音模型和 LittleFS 共用 16MB Flash，增加资源前必须持续检查分区余量。
- 360x360 是 chatbot 已支持的资源分辨率，但圆形屏幕的四角不可见，示例设置页不能直接视为产品 UI 已适配。
- WiFi、动画、音频和 SD 并发会同时消耗内部 RAM、PSRAM 和总线时间，应从 P1 起持续记录内存水位，而不是等到发布阶段再处理。
- 当前 XiaoZhi 工具注册逻辑在发现 Battery 接口后也会注册“充电使能”工具，但本板只有电压 ADC，没有充电控制能力；P3 需按真实 capability 过滤，不能向用户承诺可控制充电。
- `sdkconfig.defaults` 当前启用了不安全 TLS 和跳过服务端证书校验，仅适合示例联调，不满足产品发布要求。

## P0 开发任务包

### 修改边界

P0 允许修改：

- `examples/agent/chatbot/sdkconfig.ci.board.foryun_smartring_plus_1_85`
- `examples/agent/chatbot` 内与本板构建直接相关的 CMake、sdkconfig defaults 和分区配置；每项变化都要附容量或配置依据
- `examples/agent/chatbot/main/` 中确有必要的能力判断和板型兼容逻辑
- 与本次适配直接相关的测试和文档

P0 原则上不修改 `agent/`、`service/`、通用 HAL interface 或其他开发板配置。若确认问题属于通用组件，先提交复现证据和最小方案，由审核者确认后再扩大范围。修改 foryun board YAML 也必须说明为什么现有 device 基线通过、chatbot 却需要板级变化。

以下生成物不得提交：`build*`、`sdkconfig`、`dependencies.lock`、`managed_components`、`board_manager.defaults` 和 `components/gen_bmgr_codes`。任何真实凭证、WiFi 密码、API Key 和私钥都不得提交。

### 首次构建

```bash
cd /home/zyu/source/esp-brookesia-foryun/examples/agent/chatbot
source /home/zyu/esp/esp-idf/export.sh
idf.py gen-bmgr-config -b foryun_smartring_plus_1_85
idf.py -B ../../5.5/build_esp32s3_foryun_chatbot reconfigure build
```

`gen-bmgr-config` 应识别 9 个 peripherals / 6 个 devices，并生成 ESP32-S3 board defaults。若项目曾生成过其他板型配置，先删除当前项目中的 `components/gen_bmgr_codes` 和 `sdkconfig` 后重新生成；不要删除仓库中受版本控制的源文件。

构建完成后必须记录：固件大小、最小 app 分区剩余空间、warning 列表，以及 model、anim_icon、littlefs_data 是否进入 flash 参数。不能用“命令返回 0”代替这些检查。

本地构建通过后，从仓库根目录执行一次与 CI 相同的板型发现流程：

```bash
python .gitlab/tools/build_apps.py examples/agent/chatbot -t esp32s3 \
  --config "sdkconfig.ci.board.foryun_smartring_plus_1_85=foryun_smartring_plus_1_85"
```

该命令需要当前 IDF Python 环境已安装 `idf_build_apps`。若环境缺包，应记录环境问题并经确认后安装，不能跳过命令却报告 CI 已通过。

### 烧录与监控

```bash
idf.py -B ../../5.5/build_esp32s3_foryun_chatbot -p /dev/ttyACM0 flash
idf.py -B ../../5.5/build_esp32s3_foryun_chatbot -p /dev/ttyACM0 monitor
```

monitor 用 `Ctrl+]` 正常退出并释放串口。设备可能在 hard reset 后短暂掉电或串口消失，此时手动重新上电并再次确认设备节点，不要先判断为代码崩溃。

P0 日志判定边界：

- `Power:Battery` 注册成功且能读取电压即满足本阶段要求；`charge_state: Unknown`、找不到 `adc_battery_charge` 或提示 charge ADC 不可用是当前硬件设计的预期结果。
- 未配网时进入 SoftAP、XiaoZhi 尚未激活或因无网络未开始对话，不阻塞 P0；这些属于 P1。
- SD 验收时必须插卡。未插卡导致 SD 初始化失败只能记为“未测”，不能据此修改板级引脚。
- Display/Touch/Audio 初始化失败、anim_icon/model/LittleFS 资源缺失、持续黑屏、触摸方向错误、崩溃或看门狗复位均为 P0 阻塞问题。

### P0 必交证据

- 完整提交哈希和 `git status --short`。
- 实际执行的生成、构建和烧录命令。
- 构建尺寸摘要及全部新增 warning。
- 从复位开始到 UI 启动完成的串口日志。
- 屏幕照片或现场确认：亮屏、颜色、方向、四角裁切情况。
- 触摸确认：左到右 X 增大、上到下 Y 增大，滑动可进入和退出设置页。
- 音频、LittleFS、SD、Battery 的初始化结果。
- 0、10、30 分钟的内存/线程 profiler 摘要。
- 未完成项和可复现步骤，不得用“偶现”“应该没问题”代替。

## 协作与审核流程

每个阶段使用独立分支和独立提交序列，不把 P0-P4 混在同一个大提交中。

角色分工：

- **开发者**：按任务边界实现、自检并提交完整证据，不自行扩大阶段范围。
- **方案与审核者（Codex）**：维护本文方案，审核代码和文档，独立复验构建，并给出是否进入下一阶段的结论。
- **产品/实物确认者（用户）**：确认产品决策，完成无法从日志判断的屏幕、触摸、声音和整机行为观察。

1. **任务确认**：开发者开工前复述本阶段目标、预计修改文件和不做事项；审核者确认边界。
2. **实现自检**：开发者完成代码、构建和必要的实物验证，按“必交证据”整理结果。
3. **代码审核**：审核者先看风险和回归，再看实现风格；重点检查错误处理、线程/对象生命周期、能力判断、资源占用和秘密信息。
4. **独立复验**：审核者在干净生成配置下重新构建。涉及硬件行为时，以串口日志加实物观察为准，至少复验本阶段主链路和上一阶段冒烟项。
5. **结论处理**：严重问题修复后重新审核；非阻塞问题必须进入文档待办并标注负责人/阶段，不能只留在聊天记录里。
6. **基线提交**：审核通过后更新本文“阶段状态”，形成可独立回退的提交，再进入下一阶段。

开发者每次送审使用以下格式：

```text
阶段：P0/P1/P2/P3/P4
目标：
提交：
修改文件：
构建命令与结果：
实物验证：
日志/截图证据：
已知问题：
未覆盖测试：
```

审核结论只能是“通过”“修改后复审”或“阻塞”。只有代码、构建和阶段要求的实物证据同时满足时才能判定通过。

## 后续功能池

以下功能不进入首个 AI 助手版本，待主链路稳定后按产品优先级选择：

- IMU 抬腕亮屏、翻腕操作和运动事件。
- 本地音乐播放器、录音和 SD 资源管理。
- 相册和短视频播放。
- 闹钟、计时器、天气和日程卡片。
- 小游戏。
- Coze/OpenAI Agent 切换。
- OTA、量产测试和设备诊断。

## 近期执行顺序

下一次代码开发从 P0 开始：

1. 为 chatbot 增加 foryun 板型配置。
2. 在不修改通用业务逻辑的前提下完成首次编译。
3. 解决编译、分区和资源适配问题后烧录。
4. 先验证原生 UI/触摸/音频初始化，再进入配网和 XiaoZhi 联调。

每完成一个阶段，都应更新本文档的实际结果，并提交一个可独立回退的基线提交。
