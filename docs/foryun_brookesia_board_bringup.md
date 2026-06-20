# foryun 1.85 寸 ESP32-S3 板级跑通说明

## 文档由来

这份文档记录 foryun / SmartRing-Plus 1.85 寸 ESP32-S3 圆屏板在当前 `esp-brookesia` 工程里的板级 bring-up 过程。

当前目标不是马上做完整应用，而是先把最小硬件闭环跑通：

1. LCD QSPI 显示和背光。
2. CST816S 触摸。
3. LittleFS / SD。
4. 音频 codec。
5. QMI8658A IMU。

外部资料包里的代码和示例只作为硬件参考，不整包迁移应用逻辑。后续 AI 智能体、音频服务、相册、视频、小游戏等功能继续基于当前 Brookesia 的 service / agent / LVGL 结构开发。

## 资料来源

本阶段参考了以下本地资料。新电脑上的资料包路径为 `/home/zyu/source/1.85小智资料包`，下面保留旧电脑 Windows 路径用于追溯原始记录：

- 主工程：`E:\source\ESP32\demo\esp-brookesia`
- 原理图：`E:\source\ESP32\1.85小智资料包\1.85小智资料包\原理图\SCH_SmartRing-Plus_2025-11-18.pdf`
- LVGL 验屏示例：`E:\source\ESP32\1.85小智资料包\1.85小智资料包\代码\LVGL 常规屏+新屏 源码\esp_magnescreen`
- 完整设备示例：`E:\source\ESP32\1.85小智资料包\1.85小智资料包\代码\小智常规屏+新屏+原版表情+喵伴表情 源码\xiaozhi-esp32-echoear`
- 实测完整日志：`C:\Users\zyu\Desktop\[161326.262]收←◆read from dev 30.txt`

## 关键结论

2026-06-17 的最新结论：这块板不应该继续直接套用 `esp_vocat_board_v1_2`。

`esp_vocat_board_v1_2` 可以编译、烧录、启动，日志里也能看到 LCD 软件初始化成功和彩条绘制成功。但实物屏幕没有亮，I2C 上的 ES8311、ES7210、CST816S 全部 NACK。结合 SmartRing-Plus 原理图和 LVGL BSP 后，确认原因很可能是板级引脚不匹配。

最明显的冲突是：

- 旧 Vocat 配置把 GPIO9 当作 `lcd_sdcard_power`。
- SmartRing-Plus 原理图里 GPIO9 是 `TP_SCL`。

因此旧配置可能一边在错误 GPIO 上做 LCD/SD 供电控制，一边又没有使用真实的触摸 I2C 引脚，导致 I2C NACK、屏幕不亮都符合现象。

## SmartRing-Plus 已确认引脚

从原理图和 `esp_magnescreen` LVGL BSP 的 `PCB_STATE=1` 配置确认，当前板的关键引脚如下。

### LCD ST77916 QSPI

| 信号 | GPIO |
| --- | --- |
| `LCD_QSPI_SCL` | GPIO10 |
| `LCD_QSPI_CS` | GPIO11 |
| `LCD_QSPI_D0` | GPIO12 |
| `LCD_QSPI_D1` | GPIO13 |
| `LCD_QSPI_D2` | GPIO15 |
| `LCD_QSPI_D3` | GPIO14 |
| `LCD_RST` | GPIO39 |
| `LCD_BLK` | GPIO46 |
| `LCD_DC` | 无独立引脚（QSPI 命令模式不需要 DC） |

### CST816S 触摸

| 信号 | GPIO |
| --- | --- |
| `TP_SDA` | GPIO8 |
| `TP_SCL` | GPIO9 |
| `TP_RST` | GPIO40 |
| `TP_INT` | GPIO41 |

### SD / TF 卡

2026-06-19 从 `SCH_SmartRing-Plus_2025-11-18.pdf` 的同坐标网名确认，SDMMC 引脚如下。当前先启用 1-bit 模式，只使用 `CLK/CMD/D0`，减少变量。

| 信号 | GPIO | 当前用途 |
| --- | --- | --- |
| `SDMMC_D0` | GPIO3 | 已启用 |
| `SDMMC_SCK` | GPIO4 | 已启用 |
| `SDMMC_CMD` | GPIO5 | 已启用 |
| `SDMMC_D1` | GPIO2 | 暂未启用 |
| `SDMMC_D2` | GPIO7 | 暂未启用 |
| `SDMMC_D3` | GPIO6 | 暂未启用 |

### QMI8658A IMU

2026-06-19 使用 `pdftotext -layout` 从原理图确认，板上 IMU 是 `QMI8658A`，和触摸共用 I2C 总线：

| 信号 | GPIO / 连接 |
| --- | --- |
| `I2C_SDA` | GPIO8 / `TP_SDA` |
| `I2C_SCL` | GPIO9 / `TP_SCL` |
| `IMU_INT1` | GPIO42 |
| `IMU_INT2` | 原理图有芯片侧网名，暂未在 MCU 侧确认到 GPIO |

实测 I2C 扫描结果：

```text
I2C scan on i2c_master found 3 device(s): 0x15,0x18,0x6B
QMI8658A candidate address 0x6A probe: ESP_ERR_NOT_FOUND
QMI8658A candidate 0x6B: WHO_AM_I ret=ESP_OK value=0x05, REVISION ret=ESP_OK value=0x7C
```

这说明 QMI8658A 的 7-bit I2C 地址是 `0x6B`，`WHO_AM_I=0x05` 符合预期。后续采样、动态显示和实测结果见“2026-06-19 QMI8658A 采样验证”及“2026-06-20 IMU/触摸实时仪表盘上屏”。

### 电池与电源

| 信号 | GPIO / 连接 |
| --- | --- |
| `BAT_ADC` | GPIO1 / ADC1_CH0，R18=10k 与 R21=10k 构成 1:1 分压 |
| `PW_OFF` | GPIO47，高电平驱动 Q4 将 U4 KEY 拉低，模拟按下电源键 |
| 充电状态 | ETA6002 `STAT` 只接 LED1，未接 MCU |

因此软件可读取电池电压并估算百分比，但不能从现有连线可靠判断“充电中/已充满”。插入电源后 BAT_ADC 电压可能上升，但仅凭电压趋势无法区分正在充电、已经充满或负载变化；若产品必须显示充电状态，需要硬件将 ETA6002 `STAT` 或 VBUS 检测信号接到 MCU。

`PW_OFF` 不是直接断电信号，GPIO47 高电平使 Q4（SI1308EDL）导通，将电源控制器 U4（EC190707-4-0480）的 `KEY` 拉低。实测物理按键长按约 3 秒可开机/关机，因此软件关机应模拟同样动作：GPIO47 默认低，明确收到关机命令后拉高约 3 秒。当前已增加 `gpio_power_off` 板级 peripheral（OUTPUT、pull-down、default 0），但 bring-up dashboard 不主动触发关机，避免误触导致调试中断。

### 外部 Flash / PSRAM

- 原理图标注 U3 为 `W25Q128JVPIQ`（16MB SPI NOR）。
- 实物 `esptool flash_id` 返回 manufacturer `0x85`、device `0x2018`、16MB、Quad、3.3V。Winbond JEDEC manufacturer ID 是 `0xEF`，因此实物是兼容替代料，不是原理图标注的 Winbond 原厂型号；具体厂牌需看芯片丝印确认。
- 启动日志确认 QIO 80MHz、16MB；bootloader、partition、app 及 10MB LittleFS 均已整区擦写并通过 SHA 回读校验，LittleFS 可挂载并读取音频文件。外部 flash 基础读写链路已验证，剩余只是可选的长时间/掉电压力测试。
- ESP32-S3 内置 8MB Octal PSRAM 已识别为 AP 64Mbit、80MHz，并通过启动内存测试。

## 当前新增板型

已经在当前工程中新增独立板型：

```text
hal/brookesia_hal_boards/boards/foryun/foryun_smartring_plus_1_85
```

配套 CI 配置：

```text
examples/service/device/sdkconfig.ci.board.foryun_smartring_plus_1_85
```

这套板型当前启用：

- `display_lcd`：ST77916 QSPI，360 x 360。
- `lcd_brightness`：LEDC 背光，GPIO46。
- `lcd_touch`：CST816S，I2C GPIO8/GPIO9。
- `LittleFS`：用于保留 device 示例的存储查询能力。
- `fs_sdcard`：SDMMC 1-bit，GPIO4/GPIO5/GPIO3。
- `audio_dac`：ES8311 DAC 放音，I2S + 共享 codec I2C。
- `audio_adc`：ES8311 ADC 单麦录音，与 DAC 共用 I2S 全双工。
- `Power:Battery`：GPIO1 ADC 电池电压，10k/10k 分压。

原理图中的 ES7210 四麦阵列方案在此版本实物上未贴片。

## 当前测试程序状态

`examples/service/device/main/main.cpp` 当前是外设 bring-up 实时仪表盘：

- 强制设置亮度 100。
- 强制打开背光。
- 实时显示 QMI8658A 加速度、陀螺仪和温度。
- 每约 4.5 秒显示一次 BAT_ADC 电池电压和估算百分比。
- 实时显示 CST816S 触摸坐标；触摸下半屏触发一次 PCM 放音。
- 实时读取 ES8311 ADC，并显示麦克风峰值电平条。
- 在绘图前查询 Storage 文件系统，确认 LittleFS 和 SD 卡挂载状态。
- 不运行原示例后续的通用 display/audio/power/reset 控制流程，避免 `app_main` 返回后 HAL deinit，把背光和 LCD 关掉。

这是一个 bring-up 临时程序；LCD、触摸、SD、IMU、放音和录音均已实测通过，后续可整理成独立外设示例或恢复正常 service demo。

## 构建状态

当前 foryun 板型已经构建通过：

```powershell
$env:PYTHONIOENCODING='utf-8'
$env:PYTHONUTF8='1'
$env:ESP_ROM_ELF_DIR='D:\Espressif\tools\esp-rom-elfs\20241011'
$env:IDF_PATH='D:\Espressif\frameworks\esp-idf-v5.5.1'
$env:IDF_TOOLS_PATH='D:\Espressif'
$env:IDF_PYTHON_ENV_PATH='D:\Espressif\python_env\idf5.5_py3.11_env'
$env:PATH='D:\Espressif\python_env\idf5.5_py3.11_env\Scripts;D:\Espressif\tools\xtensa-esp-elf\esp-14.2.0_20241119\xtensa-esp-elf\bin;D:\Espressif\tools\ninja\1.12.1;' + $env:PATH

& 'D:\Espressif\python_env\idf5.5_py3.11_env\Scripts\python.exe' `
  'D:\Espressif\frameworks\esp-idf-v5.5.1\tools\idf.py' `
  -B '5.5\build_esp32s3_foryun_smartring_plus_1_85' build
```

构建结果：

- `Project build complete`
- 2026-06-20 最新 app 大小 `0x1a3db0`
- 16MB 分区下最小 app partition 仍有约 67% 空余

当前生成的烧录命令等价于：

```powershell
python -m esptool --chip esp32s3 -b 460800 --before default_reset --after hard_reset write_flash --flash_mode dio --flash_size 16MB --flash_freq 80m `
  0x0 5.5\build_esp32s3_foryun_smartring_plus_1_85\bootloader\bootloader.bin `
  0x8000 5.5\build_esp32s3_foryun_smartring_plus_1_85\partition_table\partition-table.bin `
  0xb0000 5.5\build_esp32s3_foryun_smartring_plus_1_85\example_service_device.bin `
  0x5b0000 5.5\build_esp32s3_foryun_smartring_plus_1_85\littlefs_data.bin
```

## 烧录状态

foryun 新板型已经成功烧录到 `COM18`。

烧录命令：

```powershell
& 'D:\Espressif\python_env\idf5.5_py3.11_env\Scripts\python.exe' `
  'D:\Espressif\frameworks\esp-idf-v5.5.1\tools\idf.py' `
  -B '5.5\build_esp32s3_foryun_smartring_plus_1_85' `
  -p COM18 flash
```

结果：

- `Chip is ESP32-S3 (QFN56) (revision v0.2)`
- `Features: WiFi, BLE, Embedded PSRAM 8MB (AP_3v3)`
- `Flash size 16MB`
- bootloader、partition table、app、LittleFS 全部写入并通过 hash 校验
- `Leaving... Hard resetting via RTS pin... Done`

## 最新运行结果

2026-06-17 新板型重新上电后，已抓到完整启动日志。当前结果是：LCD、背光、触摸的第一阶段 bring-up 成功；实物已经看到白/黑/蓝/红/绿变化，说明像素写入链路已经闭环。

关键日志：

```text
Found 3 devices
Successfully initialized LCD display: display_lcd
CST816S: IC id: 182
Successfully initialized LCD touch: lcd_touch, addr: 0x2a
LEDC initialized: speed_mode=0, channel=0, gpio=46, freq=4000Hz
Board info: { name: foryun_smartring_plus_1_85, chip: esp32s3, ... }
Touch reference pattern drawn: TL=red, TR=green, BL=blue, BR=white, center=black; size=360x360
Touch test hints: top-left should be near (0,0), top-right near (359,0), bottom-left near (0,359), bottom-right near (359,359), center near (180,180)
=== Touch Coordinate Logger ===
```

这说明：

- 当前固件确实运行的是 `foryun_smartring_plus_1_85`，不是旧的 `esp_vocat_board_v1_2`。
- ST77916 QSPI 初始化成功。
- 360 x 360 RGB565 像素写入已被实物画面确认。
- CST816S 已经在 I2C `0x2a` 应答，之前触摸 NACK 问题已解决。
- 背光走 GPIO46 LEDC，亮度控制日志正常。
- 程序已停在触摸坐标日志循环，不会再跑 reset/deinit 把屏关掉。

日志里还有一条：

```text
Backlight control GPIO not found, skip
```

这条不是当前阻塞项。当前板型使用 `LedcBacklight` 做亮度控制，没有配置额外的独立 backlight on/off GPIO；从后续 `Set brightness` 和实物亮屏来看，LEDC 背光路径已经可用。

## 2026-06-17 显示像素继续定位

原始“位彩条”图案不够直观，曾经出现日志显示已写屏但实物看不到彩条的情况。后续改成全屏纯色循环后，实物已经看到白、黑、蓝、红、绿变化，因此显示像素链路已确认。

当前需要保留的 LCD 成功点：

1. `setup_device.c` 保留资料包 LVGL BSP 里 `USE_OLD_LCD=0` 的 ST77916 新屏初始化表。
2. `board_devices.yaml` 保留当前显示参数：
   - `pclk_hz: 40000000`
   - `lcd_param_bits: 8`
   - `trans_queue_depth: 10`
   - `rgb_ele_order: LCD_RGB_ELEMENT_ORDER_RGB`
   - `data_endian: LCD_RGB_DATA_ENDIAN_BIG`
   - `bits_per_pixel: 16`
   - `need_reset: true`

不要回退到旧初始化表，也不要把 `need_reset` 改回 `false`。这两个点和当前显示参数共同组成了已验证的 LCD 基线。

## 2026-06-17 触摸坐标测试

当前 `main.cpp` 已从纯色循环改成正式的触摸坐标日志测试。原计划屏幕参考图如下：

```text
左上 red      右上 green
左下 blue     右下 white
中心 black
```

触摸时串口会打印：

```text
Touch sample #N: points=1, x=..., y=..., pressure=...
Touch released
```

期望坐标方向：

- 左上角接近 `(0,0)`。
- 右上角接近 `(359,0)`。
- 左下角接近 `(0,359)`。
- 右下角接近 `(359,359)`。
- 中心接近 `(180,180)`。

实测日志中已经看到一组接近四象限和中心的坐标：

```text
x=83,  y=89
x=269, y=98
x=98,  y=258
x=267, y=247
x=183, y=166~170
```

2026-06-19 在新电脑环境重新烧录后，曾实物确认：

- 实际显示为左上蓝色、右上红色、左下绿色、右下白色，中间黑色正方形。
- X 坐标从左到右增大。
- Y 坐标从上到下增大。

因此当前触摸方向正确，不需要交换 XY，也不需要镜像。

同日随后确认颜色偏差来自参考图绘制代码的 RGB565 字节序：`board_devices.yaml` 里 `data_endian` 为 `LCD_RGB_DATA_ENDIAN_BIG`，但 `main.cpp` 曾按低字节在前写入像素，导致红/绿/蓝被屏幕解释成蓝/红/绿。现已把 `fill_display_panel_rect_solid_color()` 改为高字节在前写入，重新构建并烧录通过。实物已确认显示回到代码语义：左上红色、右上绿色、左下蓝色、右下白色，中间黑色正方形。

## 2026-06-19 SD / TF 卡验证

新电脑环境下，重新生成 board-manager 代码、构建并通过 `/dev/ttyACM0` 烧录后，SDMMC 1-bit 已验证通过。

关键日志：

```text
DEV_FS_FAT_SUB_SDMMC: slot_config: cd=-1, wp=-1, clk=4, cmd=5, d0=3, d1=-1, d2=-1, d3=-1, width=1, flags=0x1
Name: APPSD
Speed: 40.00 MHz
Size: 481MB
Filesystem mounted, base path: /sdcard
BOARD_MANAGER: Device fs_sdcard initialized
Capability: StorageFs -> [Storage:GenralFS]
Storage capacity for /littlefs: { total_bytes: 10485760, used_bytes: 77824, free_bytes: 10407936 }
Storage capacity for /sdcard: { total_bytes: 503054336, used_bytes: 313081856, free_bytes: 189972480 }
```

这说明：

1. `fs_sdcard` 已经不再是 board-manager 设备找不到的问题。
2. SDMMC 使用 GPIO4/GPIO5/GPIO3 的 1-bit 模式可以初始化并挂载 FATFS。
3. 当前 Storage 能同时查询 `/littlefs` 和 `/sdcard` 容量。

## 当前剩余问题

设备仍然有一个操作习惯需要注意：烧录或 hard reset 后，板子可能会掉电或串口短暂消失，需要手动重新上电。新电脑当前串口是 `/dev/ttyACM0`，重新上电后可以继续用 monitor 看日志：

```bash
source /home/zyu/esp/esp-idf/export.sh
idf.py -B ../../5.5/build_esp32s3_foryun_smartring_plus_1_85 -p /dev/ttyACM0 monitor
```

## 本地构建注意事项

当前 `build_apps.py` / managed components 会刷新：

```text
examples/service/device/managed_components/espressif__esp_board_manager/CMakeLists.txt
```

刷新后可能需要给 `REQUIRES` 补充本板用到的 managed components：

```cmake
espressif__esp_lcd_st77916
espressif__esp_lcd_touch
espressif__esp_lcd_touch_cst816s
joltwallet__littlefs
```

这属于本地 bring-up 修补。后续应该通过更稳定的组件依赖方式解决，避免每次刷新 managed components 后手动补。

## 如果后续又出现黑屏

如果后续修改后又出现黑屏，按这个顺序查：

1. 确认日志中选中的板名是 `foryun_smartring_plus_1_85`，不是 `esp_vocat_board_v1_2`。
2. 看背光是否亮。如果背光不亮，优先查 GPIO46 的 LEDC 极性、背光供电和屏幕 FPC。
3. 看触摸是否还 NACK。如果 CST816S 仍 NACK，优先查 GPIO8/GPIO9、地址格式、上拉和触摸复位时序。
4. 如果背光亮但没有画面，再考虑把 `setup_device.c` 里的 ST77916 初始化表切换为外部 LVGL BSP 的 `USE_OLD_LCD=0` 新屏初始化序列。
5. 再检查 QSPI 相序、`lcd_cmd_bits=32`、QSPI D0-D3 顺序和 LCD reset 极性。

## 2026-06-19 QMI8658A 采样验证

烧录当前采样版固件后，QMI8658A 采样链路已闭环，accel/gyro/temp 数值都符合物理预期。I2C scan 仍稳定为 `0x15,0x18,0x6B`，`WHO_AM_I=0x05` @ `0x6B`。

实测样本（板子平放静止）：

```text
QMI8658A sample #0: accel_mg=(37.60, 25.15, -1014.65), gyro_dps=(3.95, 3.33, -0.44), temp_c=31.92
QMI8658A sample #1: accel_mg=(39.06, 25.39, -1019.04), gyro_dps=(4.33, 3.86, -0.22), temp_c=31.92
QMI8658A sample #2: accel_mg=(32.96, 20.75, -1018.31), gyro_dps=(3.89, 3.95, -0.44), temp_c=31.95
```

判读：

- accel Z ≈ -1015 mg（约 -1g），X/Y ≈ 0：符合平放时重力作用在单轴上的物理预期，方向取决于芯片贴装朝向，属正常。
- temp ≈ 31.9°C：合理的芯片自热温度。
- gyro 三轴 ≈ 0（带几 dps 零偏）：静止正常。

这次同时修正了 `main.cpp` 里 QMI8658A 配置函数的两处寄存器值（当前函数名为 `qmi8658_configure()`，依据 QMI8658A Datasheet Rev A 的 CTRL1/2/3 bit 定义核对）：

- `CTRL3`：`0x43` → `0x53`。原值 `gFS=100` 实际是 ±256 dps，但换算常数按 ±512 dps（64 LSB/dps），导致 gyro 被算大 2 倍。改为 `0x53`（`gFS=101`=±512 dps）后与常数匹配。
- `CTRL1`：`0x60` → `0x40`。原值 `BE=1`（大端读），但 `parse_le_i16()` 按小端解析，端序不自洽。改为 `0x40`（`BE=0` 小端、`ADDR_AI=1` 自增）后解析名实相符。
- `CTRL2=0x23`（`aFS=010`=±8g、`aODR=0011`=1000Hz）原值正确，未动，与 `ACCEL_8G_LSB_DIV=4096` 匹配。

修正后 accel/temp/gyro 三项的实测数值才合理，确认这两处改动是必要且正确的。不要把 `CTRL1` 改回 `0x60`、也不要把 `CTRL3` 改回 `0x43`。

烧录命令（新电脑环境）：

```bash
source /home/zyu/esp/esp-idf/export.sh
cd examples/service/device
idf.py -B ../../5.5/build_esp32s3_foryun_smartring_plus_1_85 build
idf.py -B ../../5.5/build_esp32s3_foryun_smartring_plus_1_85 -p /dev/ttyACM0 flash
```

`idf.py monitor` 在无 TTY 的环境（脚本/后台）会报 `Monitor requires standard input to be attached to TTY`，改用 pyserial 直读 `/dev/ttyACM0@115200`，并用 DTR/RTS 翻转触发 hard reset 来重新抓启动日志。

## 2026-06-20 IMU/触摸实时仪表盘上屏

把屏幕从静态四象限参考图升级成实时调试仪表盘。`main.cpp` 里：

- 新增自绘 5x7 点阵字体（公有领域表 `kFont5x7`）和 `draw_text()`：每行文字画到一个预填背景色的 RGB565 buffer 再 `draw_bitmap`，自擦除、无闪烁，支持 scale 像素复制放大。
- 把 QMI8658A 拆成 `qmi8658_acquire()` / `qmi8658_configure()` / `qmi8658_read_sample()` 三段，dashboard 持久持有 I2C handle，循环里每 ~150ms 采一次。
- 新增 `run_imu_touch_dashboard()`：上半屏 IMU（accel 绿/gyro 青/temp，标题黄），下半屏触摸 X/Y/P + LIVE/NO TOUCH。仅当某行字符串变化时才重画，省 QSPI 带宽。app_main 直接进它（死循环占住，不返回，避免 deinit 关屏）。
- 删掉旧的 `draw_touch_reference_pattern()` 和 `run_touch_coordinate_logger()`。

实测：板子平放时 az≈-1016 mg、ax/ay≈0、gyro≈0、T≈32.8°C；晃动板子时 accel 轴值和 gyro dps 明显跟随姿态变化，刷新稳定。这同时验证了 LCD 动态局部刷新链路（此前只验证过静态刷色块）。串口同步打印 `IMU ax=.. ay=.. az=.. mg | gx=.. gy=.. gz=.. dps | T=..C`。

显示约定（供后续维护）：RGB565 高字节在前（big-endian，与 `data_endian=BIG` 一致）；`put_pixel_be()` 写 `buf[0]=hi, buf[1]=lo`。`hal::get_first_interface<DisplayPanelIface>()` 返回 `shared_ptr`，传给函数用 `.get()` 取裸指针。`draw_bitmap` 是非 const 方法，所以绘制辅助函数的 panel 参数不能加 const。

### 圆屏裁切 + 闪烁修复

第一版左对齐（x=12）时，IMU 顶部标题/`A X/A Y` 行和触摸底部 `Y/P/NO TOUCH` 行被圆屏边角裁切（圆心 180,180、半径 180，左缘列 x=12 在 y 远离 180 处落在圆外）。改成**水平居中**（`draw_text_centered()`，行顶 y 用几何算到每行四角都在圆内）解决裁切。

居中又带来两个问题，已分别处理：

- **居中数字宽度变化时 x 偏移，旧行像素残留** → `draw_text_centered_if_changed()` 重画前先 `fill_display_panel_rect_solid_color` 擦一整条全宽（360×行高）背景，再居中画字。
- **IMU 6 行每帧都在变（传感器噪声），每行擦 360 全宽 + 画字，肉眼可见从上到下的闪屏** → IMU 数据行改回**固定左 x=80** 的左对齐（`draw_text_fixed_if_changed()`，不擦全宽，靠 `draw_text` 自带的 glyph-block 背景预填自擦除）。关键是数字用定宽格式（`%+6.0fmg`/`%+6.1fdps`），位数恒定 → 宽度恒定 → 新字块完全覆盖旧字块，无残留无闪烁。x=80 保证最宽行（`G Z:+NN.N T:NN.NC`）右端也在圆内。代价：A 行和 G 行左缘对齐（比居中更整齐），只是不再严格居中——可接受。
- 触摸行变化不频繁，仍用居中 + 全宽擦除，无闪烁问题。

结论：**IMU 区固定左对齐 x=80 + 定宽数字 + 自擦除；标题/触摸区居中。** 不要把 IMU 行改回居中（会重新引入闪屏），也不要把 x 改回 12（会裁切）。

## 2026-06-20 音频引脚核对

用 pymupdf（装在 IDF venv `~/.espressif/python_env/idf5.5_py3.12_env`，系统 Python 受 PEP668 限制）抽取 `SCH_SmartRing-Plus_2025-11-18.pdf`，原理图包含 **ES8311 + ES7210 预留设计**。后续实物确认当前版本只贴 ES8311，主麦克风接 ES8311 ADC；原理图里 I2S 有两套引脚分配（疑似两个 PCB 版本），**实物确认用方案 A**：

| 信号 | GPIO | 说明 |
| --- | --- | --- |
| I2S_WS（LRCK） | GPIO17 | |
| I2S_DI（←ES8311 ADC 麦数据） | GPIO18 | |
| I2S_MCLK | GPIO48 | |
| I2S_BCK（BCLK） | GPIO21 | |
| I2S_DO（→ES8311 喇叭数据） | GPIO16 | |
| PA_CTRL（功放使能） | GPIO45 | |
| codec 控制 I2C | 复用 `i2c_master`（GPIO8 SDA / GPIO9 SCL） | 与触摸/IMU 同一根总线 |

codec I2C 复用触摸那根总线这一点，由 I2C scan 印证：scan 一直读到 `0x15, 0x18, 0x6B` 三个地址——`0x15`=CST816S 触摸（7-bit，board 登记的 0x2a 是 8-bit 写地址）、`0x6B`=QMI8658A IMU、**`0x18`=ES8311**（ES8311 默认 7-bit 地址）。所以 **ES8311 不需要单独的 codec I2C**，当前配置直接复用这根总线。

这套引脚都不与已验证引脚（LCD 10-15/39/46、Touch 8/9/40/41、SD 3/4/5、IMU 8/9/42）冲突。

**GPIO17 的"冲突"已查清——其实不冲突**：ST77916 是 QSPI LCD，不需要独立 DC 引脚；原理图里 LCD 信号只有 `LCD_QSPI_SCL/CS/D0-D3/RST/BLK/TE`，**没有 `LCD_DC` 网名**。原 `board_devices.yaml` 的 `dc_gpio_num: 17` 是旧 SPI 屏配置的冗余错误项，现已删除；GPIO17 实际归 I2S_WS。

**ES7210 没读到（scan 里没有 0x41）**：后续实物检查确认当前板未贴 ES7210，它只是原理图中的四麦阵列预留方案；当前录音走 ES8311 ADC，详见后文录音验证。

## 2026-06-20 ES8311 放音已启用并验证

按确认的方案 A 引脚启用 ES8311 放音：

- `board_devices.yaml`：删掉 `display_lcd` 里冗余的 `dc_gpio_num: 17`（GPIO17 实际是 I2S_WS）；新增 `audio_dac` device（chip `es8311`，codec I2C 复用 `i2c_master`，**地址用 8-bit 写地址 `0x30`** = 7-bit 0x18<<1；PA_CTRL 引用 `gpio_pa_control`，active_level=1，gain=6）。
- `board_peripherals.yaml`：新增 `i2s_audio_out`（format `std-out`，pins mclk=48/bclk=21/ws=17/dout=16/din=18，sample_rate 48000/16bit/stereo）+ `i2s_audio_in`（同 config anchor，format `std-in`，供 ES8311 ADC 录音）+ `gpio_pa_control`（pin 45，OUTPUT，default_level 1）。
- `sdkconfig.defaults.board`：`CONFIG_BROOKESIA_HAL_ADAPTOR_ENABLE_AUDIO_DEVICE=y` + `...AUDIO_ENABLE_CODEC_PLAYER_IMPL=y`。
- **改 board yaml 后必须重新生成**：`rm -rf components/gen_bmgr_codes sdkconfig board_manager.defaults && idf.py gen-bmgr-config -b foryun_smartring_plus_1_85`，否则增量 build 会认为"sdkconfig 与 board 生成一致"而不重新生成（仍用旧的 4 设备代码，看不到 audio_dac）。生成成功会报 "Successfully validated 5 devices"。
- codec 组件 `espressif/esp_codec_dev` 由 esp_board_manager 在 `ESP_BOARD_DEV_AUDIO_CODEC_SUPPORT=y` 时自动拉取，无需手动加 dependencies 或补 REQUIRES。

`main.cpp` dashboard 里加了触摸触发播放：dashboard 初始化时拿 `AudioCodecPlayerIface` 并 open 一次、设音量 60；主循环里检测触摸下降沿（释放→按下），起一个 `boost::thread`（detach）调 `player_iface->write_data(pcm)` 播放 `/littlefs/audio.pcm`（67618 字节），后台线程播放不阻塞 dashboard 刷新。点屏幕下半部分即触发一次播放。

实测启动日志（软件链路全通）：

```text
I2S[0] STD, TX, ws: 17, bclk: 21, dout: 16, din: 18
ES8311: Work in Slave mode
Successfully initialized codec: audio_dac
Device audio_dac initialized
Set PA state: on                          ← PA_CTRL(GPIO45) 已拉高
Registered interface 'Audio:CodecPlayer'
Adev_Codec: Open codec device OK
Set volume: 75 / 60
Dashboard: audio player ready (67618 bytes PCM); touch the bottom half to play
```

**已验证**：触摸下半屏可听到 `/littlefs/audio.pcm` 的声音，ES8311 放音全链路（I2S → ES8311 codec → PA 功放 GPIO45 → 喇叭）闭环。

## 2026-06-20 ES8311 录音已启用并验证（单芯片全双工）

板上主麦克风接在 **ES8311 的 ADC（ADC_MIC1P/N）** 上（原理图 page 5，MIC 元件 ZTS6216）。ES8311 自带单通道 ADC，录音用 ES8311 的 ADC 即可——和放音共用同一颗 codec，单芯片全双工。

**这版板没有 ES7210**（实物确认未贴片，不是没上电）。原理图 page 10 虽画了 ES7210（标注 I2C 0x41）作为 4 麦阵列 ADC 的预留设计，但实际 BOM 没装，所以 I2C scan 永远扫不到 0x41。录音只走 ES8311 的 ADC（单麦），不存在"试 ES7210"的选项。

参考模板：`waveshare/esp32_s3_touch_amoled_1_8`（正是单颗 ES8311 同时做 DAC+ADC），而非 `esp_box_3`（那是 ES8311+ES7210 两颗）。

配置：

- `board_devices.yaml`：在 `audio_dac` 后加 `audio_adc`（同样 `chip: es8311`，`adc_enabled: true`，`adc_max_channel: 2`，`adc_channel_mask: "11"`，peripherals 用 `i2s_audio_in` + 同一 `i2c_master` 地址 0x30）。
- `sdkconfig.defaults.board`：加 `...AUDIO_ENABLE_CODEC_RECORDER_IMPL=y` + `...RECORDER_BITS=16`/`CHANNELS=1`/`SAMPLE_RATE=16000`/`MIC_LAYOUT="FC"`/`GENERAL_GAIN="30.0"`/`CHANNEL_GAINS="{}"`。
- 重新 `gen-bmgr-config`（报 "Successfully validated 6 devices"）+ build + flash。

`main.cpp` dashboard 加了 MIC 电平条：每轮读 512 字节（256 个 int16 样本），算峰值，画成 `MIC:[####......]`（10 段，# 随音量）。对着麦克风说话/吹气时电平条跳动。

实测启动日志：

```text
I2S[0] STD, RX, ws: 17, bclk: 21, dout: 16, din: 18     ← I2S 接收方向
ADC over I2S is enabled
Successfully initialized codec: audio_adc                ← ES8311 ADC 初始化
Registered interface 'Audio:CodecRecorder'
STD: RX, sample_rate_hz: 16000
Dashboard: recorder ready (1ch 16bit 16000Hz)
```

**已验证**：对着 MIC 说话，屏幕 `MIC:[####......]` 电平条明显跳动，ES8311 录音全链路闭环。放音（DAC）与录音（ADC）共用 I2S port 0 全双工，互不冲突。`AudioCodecPlayerIface::write_data`（放音）和 `AudioCodecRecorderIface::read_data`（录音）可同时工作。

## 2026-06-20 BAT_ADC 接入（ADC 链路已验证，电压待标定）

原理图确认 `BAT+ -> R18 10k -> BAT_ADC -> R21 10k -> GND`，`BAT_ADC` 接 ESP32-S3 GPIO1，即 `ADC1_CH0`。当前配置：

- `board_peripherals.yaml` 新增 `adc_battery_voltage`：ADC1 channel 0、12dB attenuation、oneshot。
- `sdkconfig.defaults.board` 启用 Brookesia `Power:Battery` ADC 实现。
- 分压倍率为 `2/1`，低电阈值 3500mV、临界阈值 3300mV。
- 百分比暂按 3300mV=0%、4200mV=100% 线性估算；电池电压是主数据，百分比后续可按实际电芯放电曲线校准。
- dashboard 每约 4.5 秒刷新 `BAT:xxxxmV xx%`，串口同步打印完整 battery state。

board-manager 已验证 9 个 peripherals / 6 个 devices（新增 `gpio_power_off` 后），完整构建通过，最新固件大小 `0x1ae4d0`，最小 app 分区剩余 66%。包含 BAT_ADC 与 `gpio_power_off` 配置的该版本已通过 `/dev/ttyACM0` 烧录，并完成启动串口回归；flash 各区域写入后 SHA 校验通过，LCD、触摸、SD、IMU、音频、电池采样均正常初始化。串口此前未被进程占用，普通沙箱只是看不到宿主机设备节点。

实测 ADC/HAL 链路：

```text
Registered interface 'Power:Battery'
Battery state: { is_present: true, power_source: Unknown, charge_state: Unknown,
  level_source: VoltageCurve, voltage_mv: 4372, percentage: 100, ... }
Battery state: { ..., voltage_mv: 4368, percentage: 100, ... }
Battery state: { ..., voltage_mv: 4376, percentage: 100, ... }
```

读数稳定在 4368-4376mV，说明 GPIO1 ADC、校准、2 倍分压换算、Power HAL 和 dashboard 均已闭环。该值高于常见 4.2V 电芯满电电压，现阶段只能标记为“读取通过、绝对值待标定”，不能直接据此认定电池确为 4.37V。

下一步应将屏幕/串口读数与电池端万用表读数比较。若固定存在明显偏差，优先校准 `VOLTAGE_SCALE_MUL/DIV`，不要靠修改百分比上下限掩盖电压误差。

## 当前最重要的下一步

LCD（含动态刷新）、背光、CST816S 触摸、SDMMC 1-bit、QMI8658A 轮询采样、ES8311 放音 + 录音均已通过。剩余项目按优先级如下：

1. **必须完成：BAT_ADC 标定**。GPIO1 ADC 链路已读通；用万用表对比当前约 4.37V 的换算值，分别观察插 USB 和拔 USB 时的读数。
2. **必须确认：电源路径**。观察 ETA6002 LED1、USB 供电与电池供电切换。`STAT` 未接 MCU，软件充电状态保持 Unknown 是硬件能力边界，不再把“软件检测充电”列为待办。
3. **建议验证：软件关机**。物理按键长按约 3 秒开/关机已通过；后续在正式产品关机流程中调用 `gpio_power_off`，GPIO47 拉高约 3 秒，验证 U4 KEY 软件模拟。bring-up dashboard 不提供易误触的关机入口。
4. **按需启用：IMU 中断**。QMI8658A `IMU_INT1` GPIO42 只在运动唤醒、手势或低功耗事件驱动采样时需要；当前轮询采样完整可用，不阻塞 bring-up。
5. **按需启用：LCD TE**。GPIO38 的 `LCD_TE` 只在高帧率刷新需要严格防撕裂时有价值；当前动态局部刷新稳定，ST77916 board-manager 路径也没有现成 TE 接入，暂不启用。
6. **保持 SDMMC 1-bit**。当前 40MHz 1-bit 已挂载并满足音频/资源文件吞吐，GPIO2/6/7 的 4-bit 模式只在明确需要更高 SD 吞吐时再测试。
7. **可选验证：存储与稳定性**。W25Q128 兼容 flash 的 16MB/QIO/大分区写入与 SHA 校验、8MB PSRAM 内存测试均已通过；若面向量产，再做 flash/SD 反复写入、掉电恢复，以及显示刷新、录放音、Wi-Fi 和电池采样并行的长时间温升测试。
8. **后续整理**。把临时 dashboard、QMI8658 轮询和绘字 helper 拆成正式示例或 board/service 层实现。

ES7210 在此版板上未贴片，不属于待验证功能。

Wi-Fi/BLE 使用 ESP32-S3 标准 IDF 能力，本轮不做专项测试；USB Serial/JTAG 已由反复烧录与监控验证。
