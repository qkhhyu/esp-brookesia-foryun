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
| P0 正式应用基线 | 已完成 | 基线提交 `2b17084`，见本文“P0 最终审核结论” |
| P1 联网与对话 | 进行中 | 文本和语音回复已闭环；内存、回声和打断仍待验证 |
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
- 核对本板 LEDC 背光链路:本板没有独立 `gpio_backlight_control`,Device service 在 `SetDisplayBacklightOnOff(true)` 命中"无独立背光 GPIO"分支时会回退到 LedcBacklight 实现并设非零亮度。P0 实测该路径正常工作(见 "P0 执行结果"),chatbot 业务代码不需要为本板额外加亮度初始化。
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
- 本板 LEDC backlight HAL 初始亮度为 0,且没有独立背光开关 GPIO。2026-06-20 P0 实测:chatbot 延时调用 `SetDisplayBacklightOnOff(true)` 后,Device service 命中"无独立背光 GPIO"回退分支,落到 LedcBacklight 实现并写入非零亮度(本次运行状态映射结果为 68),**未发生黑屏**。这不是 HAL 把命令固定翻译为某数值,chatbot 业务代码也无需为本板额外修改。原"必须改为能力感知初始化"的预期风险不成立。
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

- 送审工作分支、当前 HEAD 和 `git status --short`；审核通过后的基线提交哈希由审核者回填。
- 实际执行的生成、构建和烧录命令。
- 构建尺寸摘要及全部新增 warning。
- 从复位开始到 UI 启动完成的串口日志。
- 屏幕照片或现场确认：亮屏、颜色、方向、四角裁切情况。
- 触摸确认：左到右 X 增大、上到下 Y 增大，滑动可进入和退出设置页。
- 音频、LittleFS、SD、Battery 的初始化结果。
- 0、10、30 分钟的内存/线程 profiler 摘要。
- 未完成项和可复现步骤，不得用“偶现”“应该没问题”代替。

## P0 执行结果

按本文 P0 任务包实施,2026-06-20 完成。送审格式遵循"协作与审核流程"末尾模板。

- 阶段:P0
- 目标:让 `examples/agent/chatbot` 在 foryun 板型上完成编译、烧录和稳定启动。
- 工作分支:`feat/foryun-chatbot-p0`,基于 `b619ca0`。
- 提交:实现阶段未提交;审核通过后由方案与审核者（Codex）创建基线提交 `2b17084`。

### 修改文件

```
新增 examples/agent/chatbot/sdkconfig.ci.board.foryun_smartring_plus_1_85
    内容仅 CONFIG_IDF_TARGET="esp32s3",用于本地一致性和 CI 板型发现。
改  hal/brookesia_hal_boards/boards/foryun/foryun_smartring_plus_1_85/sdkconfig.defaults.board
    补 CONFIG_AUDIO_SIMPLE_PLAYER_RESAMPLE_DEST_RATE=16000
    补 CONFIG_ESP_AUDIO_SIMPLE_PLAYER_CH_CVT_EN=y
    原因:service_audio.cpp:60 无条件引用 CONFIG_AUDIO_SIMPLE_PLAYER_CH_CVT_DEST,
         该符号仅在 ESP_AUDIO_SIMPLE_PLAYER_CH_CVT_EN=y 时由 Kconfig 定义。
         所有其它走 chatbot 的板子均在各自 sdkconfig.defaults.board 里开此选项,
         service/device 不需要是因为它不引入 brookesia_service_audio。
```

main.cpp 未修改。首轮送审一度把 `start_thread_profiler` / `start_memory_profiler` 的 `enable_auto_logging` 改为 `true` 以便产出 0/10/30 分钟快照,首轮审核结论第 1 项指出不能为此影响所有 chatbot 板型的默认日志量,已还原为 `false`。30 分钟稳定性证据保留在 `/tmp/foryun_chatbot_30min.log`,后续如需复测可临时改回 `true` 或通过默认关闭的调试开关启用。

按 P0 修改边界,以下生成物未纳入提交:`build_esp32s3_foryun_chatbot/`、`sdkconfig`、`dependencies.lock`、`managed_components/`、`components/gen_bmgr_codes/`、`board_manager.defaults`。

### 构建命令与结果

```bash
cd examples/agent/chatbot
source /home/zyu/esp/esp-idf/export.sh
idf.py gen-bmgr-config -b foryun_smartring_plus_1_85
idf.py -B ../../5.5/build_esp32s3_foryun_chatbot reconfigure build
```

- gen-bmgr-config:识别 9 peripherals / 6 devices,符合预期。
- 构建成功,exit 0。
- `example_agent_chatbot.bin` **5,939,728 字节(0x5aa210,约 5.7MB)**,最小 app 分区(factory,7MB)剩余 **1,403,504 字节(0x155df0,19% 空闲)**。
- Warning:本轮修改未引入新 warning。预先存在的 warning 有两类(与本板适配无关,源自 chatbot 示例自身和 managed component):
  - Kconfig:`unknown kconfig symbol 'EXAMPLE_EXPRESSIONS_ENABLE_EMOTE'`。本地构建记录两个 `sdkconfig.defaults*` 来源;CI 构建还记录 `sdkconfig.ci.board.foryun_smartring_plus_1_85` 来源。属于同一既有配置问题,不把出现行数固定写成 2。
  - 编译:`managed_components/espressif__gmf_video/src/esp_gmf_video_overlay.c:197: 'overlay_dst_cache_pixel_bytes' defined but not used [-Wunused-function]`。
- 进入 flash 参数的资源:`srmodels.bin` @0x10000、`example_agent_chatbot.bin` @0xb0000、`littlefs_data.bin` @0x82d000、`anim_icon.bin` @0x8aa000。

### 烧录与启动日志

```bash
idf.py -B ../../5.5/build_esp32s3_foryun_chatbot -p /dev/ttyACM0 flash
```

烧录成功,板子 hard reset 后启动稳定。启动关键事件(IDF timestamp,ms):

- 2221: `adc_battery_charge not found`(预期,本板无充电状态硬件)。
- 2224: `Battery charge ADC is not available, charge state will be unknown`(预期)。
- 2225: `[Power] Registered interface 'Power:Battery'`。
- 2243: `LittleFS partition size: total: 512000, used: 118784`。
- 2299: `DEV_FS_FAT: Filesystem mounted, base path: /sdcard`(SD 卡已插)。
- 2301: `[Storage] Registered interface 'Storage:GenralFS'`。
- 2362: `[Audio]` 服务起来;随后 I2S STD TX 16kHz/STEREO/16-bit 与 RX 16kHz/MONO/16-bit 都 `Open codec device OK`,codec 播放音量设为 **71**。
- 2570: 设备能力识别完整:`{ AudioCodecPlayer, AudioCodecRecorder, BoardInfo, DisplayBacklight:LedcBacklight, DisplayPanel:LcdPanel, DisplayTouch:LcdTouch, Power:Battery, StorageFs:GenralFS }`。
- 2595: `LVGL adapter initialized successfully`。
- 2617: emote 资源从 `anim_icon` 分区加载(20 emoji / 8 icon / 10 layout)。
- 3128: 进入 `Emote` 状态。
- 3204: SoftAP 配网启动,热点 `ESP-AP-1225`,HTTP server port 80,DNS port 53,屏幕显示配网二维码。
- 4133: `ledc_backlight_impl set_brightness: 68`——chatbot 延时调用的 `SetDisplayBacklightOnOff(true)` 在 Device service 里走"无独立背光 GPIO 回退"路径,落到 LedcBacklight 实现并把亮度设到 68(本次运行状态映射结果),**未黑屏**。这不是 HAL 层把命令固定翻译为某个数值。

### 实物验证

- 屏幕:背光亮,SoftAP 配网页可见(二维码 + 顶部滚动提示文字)。颜色无错乱,圆屏四角无明显裁切。
- 触摸:从 emote 页向上/下/左/右四个方向滑动均可进入设置页;从设置页**从屏幕边缘**向内滑动可切回 emote 页。X 向右增、Y 向下增,方向无镜像。
- 音频:I2S playback 与 capture 均初始化成功(volume=71)。P0 不做声学指标测试。
- 存储:LittleFS 与 SD 卡(`/sdcard`)均挂载成功。
- Battery:`Power:Battery` 接口注册成功,`charge_state` 为 Unknown(符合规划 P0 判定边界)。

### 日志/截图证据

- 完整 boot + 30 分钟稳定性捕获:`/tmp/foryun_chatbot_30min.log`(2.58MB,34656 行,2026-06-20 21:16:41 → 21:47:31,实际 30 分 50 秒)。
- 0/10/30 分钟内存快照(内部 SRAM / 外部 PSRAM free):

| 时间 | 内部 free | 外部 free | 历史最小内部 | 历史最小外部 | 样本数 |
| --- | --- | --- | --- | --- | --- |
| 0 min  | 88 KB | 869 KB | 88.8 KB | 869.4 KB | 1   |
| 10 min | 88 KB | 866 KB | 88.7 KB | 846.6 KB | 119 |
| 30 min | 88 KB | 866 KB | 88.7 KB | 846.6 KB | 358 |

外部最低 846.6KB 出现在用户滑动 UI 期间,之后回升,无单向下降趋势。所有样本未触发 `mem_internal_free_percent_threshold=10` 或 `mem_external_free_percent_threshold=20` 告警。

- 0/10/30 分钟线程快照:23 个任务恒定,IDLE0 稳定在 38-40%、IDLE1 在 26-27%(两核都有充足空闲),gfx_render 17-19%(LVGL 渲染),wifi 0%(SoftAP 待机无连接)。所有任务 HWM > 1100 字节,无栈溢出风险。
- 屏幕照片:本轮未拍摄;以用户现场确认代替。

### 已知问题

1. **MCP `Service.Device.SetPowerBatteryChargingEnabled` 工具被注册**(MCP slot 14)。本板只有电压 ADC,没有充电控制硬件,此工具调用会失败。属于本文"已知技术风险"中预测的问题,P3 必须按真实 capability 过滤。
2. **`Dummy draw not enabled` 非致命 race**(30 分钟捕获中出现 1 次)。用户在 t≈3:55 从 emote 切到 settings 时,emote 仍尝试调用 `esp_lv_adapter_dummy_draw_blit`,但此时 dummy draw 已被 settings 接管。`display_manager_dummy_draw_blit` 返回 `ESP_ERR_INVALID_STATE`,`display.cpp:307` 打印 `Failed to draw bitmap` 后函数 return,不影响后续 26 分钟运行。非 P0 阻塞,在 P2 review UI 切换时再评估是否需要补 race 修复。

### 未覆盖测试

- CI 等价构建已执行:从仓库根目录运行 `python .gitlab/tools/build_apps.py examples/agent/chatbot -t esp32s3 --config "sdkconfig.ci.board.foryun_smartring_plus_1_85=foryun_smartring_plus_1_85"`,需要先在 IDF Python 环境安装 `idf_build_apps`(本轮 `pip install idf_build_apps` 装 3.0.2)。命令识别 `Selected Board: foryun_smartring_plus_1_85`,完整构建 2666/2666 步通过,产物 `example_agent_chatbot.bin` 5,939,728 字节(0x5aa210),app 分区剩 19%,与本地构建一致。构建产物落在 `examples/agent/chatbot/5.5/build_esp32s3_foryun_smartring_plus_1_85/`,完整日志 `build_log.txt` 379KB。
- 未做整片擦除后首次启动验证(只有 flash 后 hard reset 路径)。
- 未做屏幕照片留档(以现场确认代替)。

## P0 首轮审核结论

审核日期：2026-06-20。

审核结论：**修改后复审**，P0 暂未通过，不得开始 P1。

### 必须修改

1. `examples/agent/chatbot/main/main.cpp` 不应永久启用每 5 秒一次的线程和内存全量日志。30 分钟验收已经完成，应恢复 `start_thread_profiler(false)` 和 `start_memory_profiler(false)`；若后续仍需自动日志，应增加默认关闭的调试配置，不能影响所有 chatbot 板型。
2. 修正本节执行记录与原始日志不一致的内容：
   - `/tmp/foryun_chatbot_30min.log` 中背光实际为 `Set brightness: 68`，不是 `100`。
   - 同一日志中的启动音量为 `71`，不是 `60`。
   - 独立干净构建的 `example_agent_chatbot.bin` 为 5,939,728 字节（`0x5aa210`），7MB app 分区剩余 `0x155df0` 字节（19%）。
   - 构建存在既有 warning，不能记录为“全部 warning 0”：至少包括 `EXAMPLE_EXPRESSIONS_ENABLE_EMOTE` unknown Kconfig symbol，以及 managed component 中 `overlay_dst_cache_pixel_bytes` 未使用。
3. 统一背光结论。`SetDisplayBacklightOnOff(true)` 由 Device service 在无独立背光 GPIO 时回退为 LEDC 非零亮度，不是 HAL 直接把命令固定翻译成 100；删除 P0 工作项与风险说明之间的矛盾表述。
4. 补做文档规定的 CI 等价构建，或提供无法执行的明确环境阻塞证据。当前审核者已完成 board-manager 重新生成和独立完整 IDF 构建，但这不能替代 `idf_build_apps` 的板型发现验证。
5. 完成上述修改后由审核者创建基线提交，并核对提交内容和干净的 `git status --short`。开发者不自行提交。

### 已审核通过部分

- `sdkconfig.ci.board.foryun_smartring_plus_1_85` 文件名和 ESP32-S3 target 配置正确。
- foryun 板级音频 resample/channel-convert 配置与其他 chatbot 支持板一致，修改理由成立。
- board-manager 重新生成通过，识别 9 个 peripherals / 6 个 devices。
- 审核者独立完整构建通过，model、app、LittleFS 和 anim_icon 均进入 flash 参数。
- 30 分钟日志未发现崩溃、看门狗复位、栈溢出或持续内存下降。
- `Dummy draw not enabled` UI 切换 race 和无充电控制能力却注册 MCP 工具的问题已记录，当前不阻塞 P0，分别留到 P2、P3 处理。

### 修正实施记录(2026-06-21)

针对"必须修改"5 项逐条落实,本子节用于第二轮审核溯源。

1. **main.cpp profiler 还原**:`start_thread_profiler` / `start_memory_profiler` 的 `enable_auto_logging` 已从 `true` 还原为 `false`,与 chatbot 仓库原始默认行为一致。"修改文件"段已同步移除 main.cpp 一项,并补一段说明记录首轮送审的临时改动原因。当前 `git status --short examples/agent/chatbot/main/main.cpp` 不应再出现修改。
2. **事实修正**:
   - 背光:`Set brightness: 100` → `Set brightness: 68`(原始日志 `/tmp/foryun_chatbot_30min.log` 中 `I (4133) HalAdpt: ... Set brightness: 68`)。
   - 音量:`Set volume: 60` → `Set volume: 71`(同日志 `I (2439) HalAdpt: ... Set volume: 71`)。
   - 二进制:5,935,504 → **5,939,728 (0x5aa210)**,分区剩余 **1,403,504 (0x155df0,19%)**。
   - warning:从"全部 0"改为列出两类预存 warning(Kconfig `EXAMPLE_EXPRESSIONS_ENABLE_EMOTE` + managed component `overlay_dst_cache_pixel_bytes` 未使用函数),并明确本轮未引入新 warning。
3. **背光结论统一**:在三个相关位置(P0 工作项、已知技术风险、P0 执行结果)统一表述为"Device service 命中'无独立背光 GPIO'回退分支,落到 LedcBacklight 实现并设非零亮度"。删除"HAL 把命令固定翻译为某数值"的错误描述,以及 P0 工作项与风险说明之间的矛盾。
4. **CI 等价构建**:已安装 `idf_build_apps==3.0.2` 并执行 `python .gitlab/tools/build_apps.py examples/agent/chatbot -t esp32s3 --config "sdkconfig.ci.board.foryun_smartring_plus_1_85=foryun_smartring_plus_1_85"`。命令完整跑完 2666/2666 步,exit 0,产物大小与本地一致。"未覆盖测试"段已相应更新。
5. **基线提交**:流程已调整为审核通过后由方案与审核者（Codex）提交。P0 的 3 个预期文件(新增 ci.board、改 board sdkconfig.defaults、改本文档)已由审核者提交为 `2b17084`,未包含生成物。

## P0 二轮审核结论

审核日期：2026-06-21。

审核结论：**修改后复审**。代码和构建内容已通过，剩余文档准确性与候选提交两类收尾项；完成前仍不得开始 P1。

### 二轮已确认

- `examples/agent/chatbot/main/main.cpp` 已恢复原状，默认 profiler 全量日志不再启用。
- 板级音频配置和 chatbot CI 板型文件未发现代码问题，`git diff --check` 通过。
- `idf_build_apps==3.0.2` 已安装，CI 日志和产物实际存在；日志确认选中 `foryun_smartring_plus_1_85`、完成 2666/2666 步，生成 5,939,728 字节固件并保留 19% app 分区。
- 首轮指出的背光值、音量、固件大小和既有 warning 已基本修正，背光回退责任层也已统一为 Device service。

### 二轮必须修改

1. 背光 `68` 不能写成“来自 NVS 保存值或默认值”。当前 Device service 默认亮度为 90%，映射到 20-100 硬件范围后不是 68；本次 68 来自当时保存的亮度状态经 Device service 映射。若不保留这项推断，写成“本次运行状态映射结果”即可。
2. warning 数量说明需区分本地构建和 CI 构建。CI `build_log.txt` 除两个 `sdkconfig.defaults*` 来源外，还记录了 `sdkconfig.ci.board.foryun_smartring_plus_1_85` 来源的同一 unknown symbol；不要写成该问题固定只有 2 行。warning 类型仍只有文档列出的两类，且都不是本轮新增。
3. 由审核者形成包含 3 个预期文件的基线提交,回填提交哈希并确认干净的 `git status --short`。开发者不自行提交。

## P0 最终审核结论

审核日期：2026-06-21。

审核结论：**通过**。P0 代码、文档、实物证据、30 分钟稳定性记录、本地独立构建和 CI 等价构建均满足阶段要求。

- 二轮指出的背光来源描述已改为“本次运行状态映射结果”，不再错误归因于默认值。
- warning 说明已区分本地与 CI 来源，不再把同一 unknown symbol 的出现行数固定写成 2。
- 默认 profiler 全量日志保持关闭，正式基线不包含验收期间的临时诊断改动。
- `Dummy draw not enabled` race 和无效充电控制 MCP 工具继续分别由 P2、P3 跟踪，不阻塞 P0。
- P0 基线已由方案与审核者（Codex）提交为 `2b17084`；完成本次哈希回填并确认工作区干净后允许进入 P1。

## P1 音频无声诊断与修复（2026-06-21）

现象：XiaoZhi 能联网并显示用户/助手对话文字，但助手回复没有声音。

根因与伴随问题：

1. foryun 板只开启了声道转换，未明确目标声道和位宽。Kconfig 默认把播放器配置为双声道，而本板 bring-up 已验证的 ES8311 喇叭链路是 `16000 Hz / 16-bit / mono`，实际只启用左 DAC 声道。
2. 单通道录音仍使用板级通道标签 `FC` 作为 AFE 布局。当前 AFE 只接受 `M/R/N`，启动时明确报 `input format: FC is error`，导致 recorder/encoder 打不开。

板级修复仅修改 `foryun_smartring_plus_1_85/sdkconfig.defaults.board`：

```text
CONFIG_AUDIO_SIMPLE_PLAYER_CH_CVT_DEST=1
CONFIG_ESP_AUDIO_SIMPLE_PLAYER_BIT_CVT_EN=y
CONFIG_AUDIO_SIMPLE_PLAYER_BIT_CVT_DEST_16BIT=y
CONFIG_BROOKESIA_HAL_ADAPTOR_AUDIO_CODEC_RECORDER_MIC_LAYOUT="M"
```

审核者删除旧 Board Manager 生成物并重新执行 `gen-bmgr-config`，确认识别 9 个 peripherals / 6 个 devices；随后完成 2597/2597 步干净构建并烧录。固件 `example_agent_chatbot.bin` 为 `0x5aa280` 字节，7MB app 分区剩余 19%。

烧录后的串口证据：

- I2S TX：`16000 Hz / 16-bit / MONO / slot_mask 0x1`。
- Audio Simple Player：`Dest rate:16000`、`Dest channels:1`、`Dest bits:16`。
- AFE：`total_ch_num:1`、`mic_num:1 [ch0]`，encoder 成功启动，不再出现 `FC is error`。
- XiaoZhi 收到并显示完整回复；Opus 解码器把输出缓冲从 1024 扩到每帧 1920 字节，播放写入链路无错误。

当前结论：软件侧无声问题已修复并烧录，用户已确认实物恢复出声，音频故障修复通过。单麦布局没有 playback reference，日志显示 AEC 自动关闭；这不阻塞普通半双工对话，但 P1 的回声和打断能力必须单独验证。

另发现 P1 阻塞问题：对话完成后外部 PSRAM 余量约 108KB，加载约 100KB 的 listening 动画失败；用户实物确认返回动画时出现花屏，但系统没有死机。该现象与串口中的 `Failed to allocate memory: 100609 bytes`、`Failed to acquire animation data` 和 `Failed to set listen animation` 一致，与音频无声无直接关系。开发者下一步负责定位和降低对话/动画并发内存占用，修复后必须复测多轮对话及动画状态切换；完成前 P1 不通过。

## 协作与审核流程

每个阶段使用独立分支和独立提交序列，不把 P0-P4 混在同一个大提交中。

角色分工：

- **开发者**：按任务边界实现、自检并提交完整证据，不自行扩大阶段范围，不执行 `git commit`。
- **方案与审核者（Codex）**：维护本文方案，审核代码和文档，独立复验构建，给出是否进入下一阶段的结论，并在审核通过后负责创建基线提交。
- **产品/实物确认者（用户）**：确认产品决策，完成无法从日志判断的屏幕、触摸、声音和整机行为观察。

1. **任务确认**：开发者开工前复述本阶段目标、预计修改文件和不做事项；审核者确认边界。
2. **实现自检**：开发者完成代码、构建和必要的实物验证，按“必交证据”整理结果。
3. **代码审核**：审核者先看风险和回归，再看实现风格；重点检查错误处理、线程/对象生命周期、能力判断、资源占用和秘密信息。
4. **独立复验**：审核者在干净生成配置下重新构建。涉及硬件行为时，以串口日志加实物观察为准，至少复验本阶段主链路和上一阶段冒烟项。
5. **结论处理**：严重问题修复后重新审核；非阻塞问题必须进入文档待办并标注负责人/阶段，不能只留在聊天记录里。
6. **基线提交**：审核通过后由审核者更新本文“阶段状态”并创建可独立回退的提交；开发者不自行提交。审核者确认提交内容和工作区干净后再进入下一阶段。

开发者每次送审使用以下格式：

```text
阶段：P0/P1/P2/P3/P4
目标：
当前 HEAD（不要自行提交）：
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

每完成一个阶段，都应更新本文档的实际结果，并由方案与审核者（Codex）提交一个可独立回退的基线。
