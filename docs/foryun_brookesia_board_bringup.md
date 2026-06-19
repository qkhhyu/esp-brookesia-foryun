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
| `LCD_DC` | GPIO17 |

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

### 目前暂缓的外设

音频还没有放进第一版 foryun 板型。原因是当前最小目标是先点亮屏幕；外部 BSP 里的音频引脚存在和 LCD 复位等信号共享/冲突的可疑点，需要在显示闭环后单独核对。

QMI8658A IMU 后续再补，优先确认 I2C 地址、`IMU_INT1/IMU_INT2`、供电域和中断触发方式。

## 当前新增板型

已经在当前工程中新增独立板型：

```text
hal/brookesia_hal_boards/boards/foryun/foryun_smartring_plus_1_85
```

配套 CI 配置：

```text
examples/service/device/sdkconfig.ci.board.foryun_smartring_plus_1_85
```

这套板型当前只启用：

- `display_lcd`：ST77916 QSPI，360 x 360。
- `lcd_brightness`：LEDC 背光，GPIO46。
- `lcd_touch`：CST816S，I2C GPIO8/GPIO9。
- `LittleFS`：用于保留 device 示例的存储查询能力。
- `fs_sdcard`：SDMMC 1-bit，GPIO4/GPIO5/GPIO3。

当前刻意禁用了：

- audio device
- power battery

这样做是为了减少变量，先验证 LCD/背光/触摸。

## 当前测试程序状态

`examples/service/device/main/main.cpp` 已经临时改成触摸方向确认测试：

- 强制设置亮度 100。
- 强制打开背光。
- 绘制固定四象限参考图：左上红、右上绿、左下蓝、右下白，中间黑块。
- 进入 CST816S 坐标日志循环，串口持续打印触摸点坐标。
- 在绘图前查询 Storage 文件系统，确认 LittleFS 和 SD 卡挂载状态。
- 不再继续 audio/power/reset，避免 `app_main` 返回后 HAL deinit，把背光和 LCD 关掉。

这是一个 bring-up 临时改动。等触摸方向、镜像、旋转确认后，再恢复或整理成更干净的最小验屏示例。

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
- app 大小约 `0x15dee0`
- 16MB 分区下 app partition 仍有约 73% 空余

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

## 当前最重要的下一步

当前 LCD、背光、像素写入、CST816S 初始化、触摸坐标方向和 SDMMC 1-bit 都已经通过。下一步按这个顺序推进：

1. 把当前 LCD/Touch 基线提交固定。
2. QMI8658A IMU 后续单独验证 I2C 地址、中断脚和初始化流程。
3. 音频 codec 最后推进，先不要套用外部 BSP 的 GPIO39/40/41 音频引脚；那组会和当前 LCD/Touch 已验证引脚冲突。
