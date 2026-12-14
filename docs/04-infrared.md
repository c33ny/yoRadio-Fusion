# 红外遥控评估 / Infrared Assessment

## 1. 结论 / Conclusion

红外功能当前处于「前端留着、后端被裁、硬件没有」的半废状态。

- **硬件**：ES3C28P 原理图中不存在红外接收电路，需外接 38 kHz 解调头（如 VS1838B）。
- **固件**：因 `IR_PIN` 未定义（默认 255），20 余处 `#if IR_PIN != 255` 分支全部不编译，接收、录制、唤醒、导出链路整体缺席。
- **前端**：`/ir.html` 与 `/irrecord.html` 仍返回 200，页面能打开，但所有操作无效。

> EN: Half-removed. The board has no IR receiver, the firmware compiles the whole IR path out (`IR_PIN = 255`),
> and while `/ir.html` still renders, every action behind it is absent.

## 2. 硬件现状 / Hardware

对照 `cyd28/sch_en.md` 的电路分节：MIC、ES8311 codec（I²C 0x38）、Type-C、5V→3.3V、复位键、18P LCD、MicroSD + Download 键、电池充放电与电量检测、背光、RGB 三色灯、功放、扩展 IO、主控、电容触摸（0x18）——**没有红外接收/解调电路**。

结论：引脚可以给，器件不存在，必须外接。

> EN: No IR receiver stage exists on the board; an external demodulator is required.

## 3. 编译门控 / Compile Gates

`myoptions.h` 中 `//#define IR_PIN 21` 处于注释状态，`options.h` 回落默认 `255`。以下内容因此不进入固件：

| 被剔除项 | 位置 |
|---|---|
| `IRrecv` 实例、`pinMode`、`enableIRIn()` | `src/core/controls.cpp` |
| `irWakeup()`、`isIrPowerCode()`、`irBlink()` | `src/core/controls.cpp` |
| `config.ircodes`、`irBtnId`、`irBankId` 成员 | `src/core/config.h` |
| `saveIR()` / `exportIR()` / `importIR()` | `src/core/config.h` |
| `GET /ircodes.csv` 路由 | `src/core/netserver.cpp` |
| `irbtn` / `chkid` / `irclr` 命令 | `src/core/commandhandler.cpp` |
| `{"irvals":[...]}` WebSocket 下发 | `src/core/netserver.cpp` |

> EN: Everything behind `IR_PIN != 255` is compiled out: receiver instance, wake logic, code table, CSV route,
> IR commands and the `irvals` websocket push.

## 4. 实机实测 / Device Probe

对当前运行固件（`<device-ip>`）实测：

| 路径 | 结果 | 含义 |
|---|---|---|
| `/ir.html` | 200 | SPA 骨架存在，前端路由接管 |
| `/irrecord.html` | 200 | 录制页面静态资源存在 |
| `/ircodes.csv` | 404 | 后端路由已被裁掉 |

即：网页能看到完整的遥控器按键图形，按下去不会有任何反应——`irbtn` / `chkid` / `irclr` 命令不存在，`irvals` 也不会回传。

> EN: Pages serve, API 404s. The UI renders but cannot record or read codes.

## 5. 序列化与 EEPROM / Storage

`ircodes_t` 为 `uint64_t irVals[20][3]`，共 480 B，存放于 EEPROM 偏移 0–479；`store` 结构从偏移 500 开始。二者不重叠，**启用红外不会破坏现有配置**，无需重配 WiFi 或播放列表。

> EN: IR codes occupy EEPROM 0–479 while `store` starts at 500 — enabling IR does not disturb existing settings.

## 6. 引脚选择 / Pin Choice

红外接收本身不需要 RTC 引脚；只有「深睡时靠红外唤醒」才要求 GPIO 0–21。

- **仅遥控**：4–9、18、38–42、47、48 均可用。
- **兼做深睡唤醒**：仅 4–9、18（GPIO 12 已被 `TFT_SCK` 占用）。

注意：原 `myoptions.h` 中 `//#define IR_PIN 21` 的设想已失效，GPIO21 现由编码器按键 `ENC_BTNB` 使用。

若需启用，建议 **GPIO18**：位于 RTC 域、当前空闲、非 strapping 引脚。

> EN: IR input needs no RTC pin. For wake-capable use, only 4–9 and 18 remain free. GPIO18 is the recommended pick.

## 7. 启用代价 / Enablement Cost

**Flash 是主要约束。** 当前余量约 883 KB（6 815 744 − 5 911 680 B）。工程未定义任何 `DECODE_*` 裁剪宏，一旦实例化 `IRrecv` 并调用 `decode()`，库会带入全部协议，预计占用 300–500 KB。

两种取舍：

| 方案 | 体积 | 兼容性 |
|---|---|---|
| 全协议（不定义裁剪宏） | 300–500 KB | 最好，冷门协议也能录 |
| 裁剪至 NEC/SONY/RC5/RC6/SAMSUNG + `DECODE_HASH` | 约 60–100 KB | 主流遥控器够用，冷门协议录不到 |

此外还需：补 Web 菜单入口、重新培训 19×3 组按键码（当前全 0）。

> EN: Full protocol set costs 300–500 KB against 883 KB free. Trimming to five common protocols plus `DECODE_HASH`
> brings it to roughly 60–100 KB at the cost of exotic remotes.

## 8. 适用性判断 / Judgement

本机已有编码器、触屏、Web、MQTT/HA 四条控制通道，红外是第五条，边际价值有限，代价是近半剩余 Flash 与一个焊接位。

唯一明确值得做的场景是：需要继续使用某个既有红外遥控器，且接受协议裁剪与 Flash 余量压缩。此时选 GPIO18，只开常用五协议。

「用红外从深睡唤醒」不构成理由——本板深睡本身收益有限（见 [03-deep-sleep.md](03-deep-sleep.md)）。

> EN: With four control paths already available, IR is low-value here unless an existing remote must be reused.
> IR-based wake-up is not a justification, given deep sleep itself is of limited benefit on this board.
