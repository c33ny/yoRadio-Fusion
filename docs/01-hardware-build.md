# 硬件与构建 / Hardware and Build

## 1. 目标板 / Target Board

ES3C28P 模组：ESP32-S3（Xtensa LX7 双核，240 MHz），16 MB QIO flash + 8 MB OPI PSRAM，板载 2.8 英寸 ILI9341 电阻/电容屏版本。

> EN: ESP32-S3 with 16 MB QIO flash and 8 MB OPI PSRAM, 240 MHz, on a 2.8-inch 320×240 ILI9341 panel.

板载 ES8311 codec 在本工程中**已禁用**（`ES8311_ENABLE 0`），音频改由外部 I²S DAC 输出。`MUTE_PIN` 置为常关电平（`MUTE_LOCK true`），避免板载功放与外部 DAC 抢输出。

> EN: The onboard ES8311 codec is disabled; audio goes to an external I²S DAC. `MUTE_PIN` is held at shutdown level to keep the onboard amplifier out of the path.

## 2. 引脚分配 / Pin Map

| 功能 | 信号 | GPIO | 说明 |
|---|---|---|---|
| LCD | TFT_CS | 10 | 片选 |
| LCD | TFT_DC | 46 | 数据/命令 |
| LCD | TFT_SCK | 12 | SPI 时钟 |
| LCD | TFT_MOSI | 11 | SPI 数据 |
| LCD | TFT_MISO | 13 | SPI 回读 |
| LCD | BRIGHTNESS_PIN | 45 | 背光 PWM |
| 触摸 | TS_SCL | 15 | I²C 时钟 |
| 触摸 | TS_SDA | 16 | I²C 数据 |
| 触摸 | TS_INT | 17 | 中断 |
| 音频 | I2S_DOUT | 2 | 数据 |
| 音频 | I2S_BCLK | 3 | 位时钟 |
| 音频 | I2S_LRC | 14 | 帧时钟 |
| 音频 | MUTE_PIN | 1 | 功放使能（常关） |
| 编码器 | ENC_BTNL | 43 | A 相 |
| 编码器 | ENC_BTNR | 44 | B 相 |
| 编码器 | ENC_BTNB | 21 | 按键 |

**不可再分配的引脚**：GPIO 26–37 被 flash/PSRAM 占用；GPIO 19/20 为原生 USB（本机作 CDC 串口，即 `COM9`）；GPIO 0 为 BOOT strapping 键。

**当前空闲且可用于外设的引脚**：

- RTC 域（GPIO 0–21，可做深睡唤醒源）：**4、5、6、7、8、9、18**
- 非 RTC 域：38、39、40、41、42、47、48

> EN: Free pins inside the RTC domain (0–21) are 4–9 and 18; non-RTC candidates are 38–42, 47, 48.
> GPIO 26–37 are consumed by flash/PSRAM, 19/20 by native USB, 0 by the BOOT strap.

## 3. 分区表 / Partition Layout

文件：`partitions/partition_16MB_dual_ota.csv`（16 MB，双 OTA）

| 名称 | 类型 | 偏移 | 大小 |
|---|---|---|---|
| nvs | data/nvs | 0x009000 | 0x005000（20 KB） |
| otadata | data/ota | 0x00E000 | 0x002000（8 KB） |
| app0 | app/ota_0 | 0x010000 | 0x680000（6.5 MB） |
| app1 | app/ota_1 | 0x690000 | 0x680000（6.5 MB） |
| spiffs | data/spiffs | 0xD10000 | 0x2E0000（2.875 MB） |
| coredump | data/coredump | 0xFF0000 | 0x010000（64 KB） |

双槽设计支持 Web OTA 写入非运行槽后自动切换，实测下发 5.9 MB 固件耗时约 46 s。

> EN: Dual-OTA layout with two 6.5 MB app slots and a 2.875 MB SPIFFS partition; a full firmware upload takes about 46 seconds.

## 4. 体积占用 / Size Budget

| 指标 | 数值 | 占比 |
|---|---|---|
| firmware.bin | 5 911 680 B | — |
| app 槽容量 | 6 815 744 B | — |
| Flash 使用率 | 86.7% | 余量 ≈ 883 KB |
| 静态 RAM | 约 29.6% | — |

余量对新增功能约束明显：例如完整引入红外解码库（未裁剪协议集）预计占用 300–500 KB，属于不可忽略的开销，详见 [04-infrared.md](04-infrared.md)。

> EN: Flash is at 86.7% (≈883 KB free). Adding an untrimmed IR decoding library would consume 300–500 KB — a material cost.

## 5. 构建环境 / Build Setup

```ini
[env:yoradio-esp32s3n16r8-es3c28p]
platform = https://github.com/pioarduino/platform-espressif32/releases/download/55.03.37/platform-espressif32.zip
board    = esp32-s3-devkitc1-n16r8
framework = arduino
```

- 使用 **pioarduino** 分支平台（Arduino core 3.x）；标准 PlatformIO 的 espressif32 不含该版本，混用会触发平台重新下载。
- Flash 模式 `qio`，PSRAM 模式 `qio_opi`，`-DBOARD_HAS_PSRAM`。
- 文件系统 `spiffs`，静态资源位于 `data/www/`，以 `.gz` 形式存储并由服务端补 `Content-Encoding: gzip`。
- 串口监控 115200，上传 460800，`upload_protocol = esptool`。
- 库依赖显式固定版本（`Adafruit GFX@^1.12.3`、`Adafruit ILI9341@^1.6.2`、`Adafruit NeoPixel@^1.12.0`），避免非交互环境下的版本询问阻塞构建。

> EN: Built on the pioarduino platform (55.03.37) with Arduino core 3.x; QIO flash, OPI PSRAM, SPIFFS filesystem,
> and pinned library versions to keep non-interactive builds deterministic.

## 6. 可选功能开关 / Optional Feature Switches

| 功能 | 开关 | 当前状态 |
|---|---|---|
| MQTT | `mqttoptions.h` 是否存在（`options.h` 用 `__has_include` 探测） | 仅本地存在，不入版本库 |
| 红外遥控 | `IR_PIN != 255` | 关闭（未定义，默认 255） |
| 深睡唤醒 | `WAKE_PIN1/WAKE_PIN2` | 未定义（默认 255） |
| 屏幕背光 | `BRIGHTNESS_PIN` | 启用（GPIO45） |
| LED 灯带 | `USE_LEDSTRIP_PLUGIN` | 关闭 |

`mqttoptions.h` 不纳入版本库是刻意设计：该文件保存 broker 地址与账号口令，缺失时宏未定义、相关代码由 `#ifdef MQTT_ROOT_TOPIC` 整体剔除，工程仍可正常编译运行。

> EN: `mqttoptions.h` is intentionally untracked — it holds broker credentials. Absent, MQTT code is compiled out
> via `#ifdef MQTT_ROOT_TOPIC` and the project still builds and runs.
