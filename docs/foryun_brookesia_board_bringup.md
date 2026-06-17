# foryun 1.85 寸 ESP32-S3 板级跑通说明

## 文档由来

这份文档记录 foryun / SmartRing-Plus 1.85 寸 ESP32-S3 圆屏板在当前 `esp-brookesia` 工程里的板级 bring-up 过程。

当前目标不是马上做完整应用，而是先把最小硬件闭环跑通：

1. LCD QSPI 显示和背光。
2. CST816S 触摸。
3. LittleFS / 后续 SD。
4. 音频 codec。
5. QMI8658A IMU。

外部资料包里的代码和示例只作为硬件参考，不整包迁移应用逻辑。后续 AI 智能体、音频服务、相册、视频、小游戏等功能继续基于当前 Brookesia 的 service / agent / LVGL 结构开发。

## 资料来源

本阶段参考了以下本地资料：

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

### 目前暂缓的外设

音频和 SD 还没有放进第一版 foryun 板型。原因是当前最小目标是先点亮屏幕；外部 BSP 里的音频引脚存在和 LCD 复位等信号共享/冲突的可疑点，需要在显示闭环后单独核对。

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

第一版刻意禁用了：

- audio device
- SD card
- power battery

这样做是为了减少变量，先验证 LCD/背光/触摸。

## 当前测试程序状态

`examples/service/device/main/main.cpp` 已经临时改成显示保持测试：

- 跑完 `demo_display_controls()` 后不再继续 audio/storage/power/reset。
- 强制设置亮度 100。
- 强制打开背光。
- 重新刷一遍彩条。
- 进入无限 sleep，避免 app_main 返回后 HAL deinit，把背光和 LCD 关掉。

这是一个 bring-up 临时改动。等屏幕确认点亮后，再恢复或改成更干净的最小验屏示例。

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

2026-06-17 新板型重新上电后，已抓到完整启动日志。当前结果是：LCD、背光、触摸的第一阶段 bring-up 成功。

关键日志：

```text
Found 3 devices
Successfully initialized LCD display: display_lcd
CST816S: IC id: 182
Successfully initialized LCD touch: lcd_touch, addr: 0x2a
LEDC initialized: speed_mode=0, channel=0, gpio=46, freq=4000Hz
Board info: { name: foryun_smartring_plus_1_85, chip: esp32s3, ... }
Filled display panel with 16 pixel-bit row color bars: 360x360
=== Device Service Display Hold ===
```

这说明：

- 当前固件确实运行的是 `foryun_smartring_plus_1_85`，不是旧的 `esp_vocat_board_v1_2`。
- ST77916 QSPI 初始化成功。
- 彩条已经写入 360 x 360 屏幕。
- CST816S 已经在 I2C `0x2a` 应答，之前触摸 NACK 问题已解决。
- 背光走 GPIO46 LEDC，亮度控制日志正常。
- 程序已停在 `Display Hold`，不会再跑 reset/deinit 把屏关掉。

日志里还有一条：

```text
Backlight control GPIO not found, skip
```

这条不是当前阻塞项。当前板型使用 `LedcBacklight` 做亮度控制，没有配置额外的独立 backlight on/off GPIO；从后续 `Set brightness` 和实物亮屏来看，LEDC 背光路径已经可用。

## 2026-06-17 显示像素继续定位

实物观察没有看到原始“彩条”图案，因此不能只按日志里的 `Filled display panel with color bars` 判定像素显示已经闭环。

已做两项修改用于继续定位：

1. `setup_device.c` 已从资料包 LVGL BSP 切换到 `USE_OLD_LCD=0` 的 ST77916 新屏初始化表。
2. `board_devices.yaml` 已补齐 BSP 对应参数：
   - `pclk_hz: 40000000`
   - `lcd_param_bits: 8`
   - `trans_queue_depth: 10`
   - `rgb_ele_order: LCD_RGB_ELEMENT_ORDER_RGB`
   - `data_endian: LCD_RGB_DATA_ENDIAN_BIG`
   - `bits_per_pixel: 16`
   - `need_reset: true`

同时 `main.cpp` 的保持测试已从“位彩条”改成更直观的全屏纯色循环：

```text
white -> black -> red -> green -> blue
```

每个颜色保持约 2 秒。当前日志已确认循环正在运行：

```text
Filled display panel with solid color: red, size=360x360
Filled display panel with solid color: green, size=360x360
Filled display panel with solid color: blue, size=360x360
Filled display panel with solid color: white, size=360x360
Filled display panel with solid color: black, size=360x360
```

如果实物能看到白/黑/红/绿/蓝变化，则像素写入链路已通，原始彩条只是测试图案不够直观。

如果实物仍然只有背光、没有任何白黑变化，则下一步重点不再是背光和触摸，而是：

- QSPI D0-D3 顺序是否和 ESP-IDF SPI bus 配置字段完全对应。
- `dc_gpio_num` GPIO17 是否确实需要、是否和面板 FPC/原理图一致。
- ST77916 QSPI panel IO 模式是否需要 `dc_low_on_data` / `dc_low_on_param` 等额外 flag。
- `data_endian` 是否需要从 `LCD_RGB_DATA_ENDIAN_BIG` 切到 `LCD_RGB_DATA_ENDIAN_LITTLE`。
- 是否需要先用资料包原始 LVGL 工程在同一硬件上跑一次，对照确认 FPC/屏幕硬件状态。

## 当前剩余问题

设备仍然有一个操作习惯需要注意：烧录或 hard reset 后，板子可能会掉电或 `COM18` 短暂消失，需要手动重新上电。重新上电后可以继续用 monitor 看日志：

```powershell
& 'D:\Espressif\python_env\idf5.5_py3.11_env\Scripts\python.exe' `
  'D:\Espressif\frameworks\esp-idf-v5.5.1\tools\idf.py' `
  -B '5.5\build_esp32s3_foryun_smartring_plus_1_85' `
  -p COM18 monitor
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

当前 LCD 背光、触摸和软件写屏 API 已经通过日志验证。下一步先看实物是否能看到全屏纯色循环：

1. 如果能看到纯色循环，再加触摸坐标日志，确认 CST816S 坐标方向、镜像、旋转是否正确。
2. 如果看不到纯色循环，继续查 QSPI 数据线、LCD DC、panel IO flags 和字节序。
3. 屏幕像素闭环后，再开始补音频 codec 和 SD/TF，不要混在当前 LCD 成功点里一起改。
