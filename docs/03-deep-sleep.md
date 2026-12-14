# 深睡能力评估 / Deep Sleep Assessment

## 1. 结论 / Conclusion

深睡代码在固件中存在且实现基本完整，但**在本机型的配置下不可达**：没有唤醒引脚、没有触发入口、没有 Web 界面。即使重新接通入口，在本板的供电形态下（USB 常供、外设未断电）也拿不到可观的功耗收益。

建议维持现状，把 `?sleep=N` 当作「定时复位」类隐藏接口使用，不主动启用。

> EN: The deep-sleep implementation exists and is largely correct, but is unreachable in this build: no wake pin,
> no trigger path, no web entry. Even if reconnected, the power savings on this board (permanently USB-powered,
> peripherals never de-powered) would be marginal. Recommendation: leave it as-is.

## 2. 已有实现 / Existing Implementation

全部位于 `src/core/config.cpp`，无编译开关，**始终参与编译**。

| 函数 | 行为 |
|---|---|
| `Config::doSleep()` | 背光 PWM 归零 → `display.deepsleep()` → 配置 ext1 唤醒（`WAKE_PIN1/2`，低电平）→ 配置定时器唤醒 `sleepfor × 60 s` → `esp_deep_sleep_start()` |
| `Config::doSleepW()` | 同上，但**不配定时器**，仅 ext1 唤醒（「按键唤醒」式睡眠） |
| `Config::sleepForAfter(sf, sa)` | `sa` 分钟后执行睡眠，时长 `sf` 分钟；`sa = 0` 立即睡 |

定时器参数为 `config.sleepfor * 60ULL * 1000000ULL`，分钟换算微秒，量纲正确。

ext1 唤醒电平按目标芯片分支：classic ESP32 用 `ESP_EXT1_WAKEUP_ALL_LOW`，其余（含 ESP32-S3）用 `ESP_EXT1_WAKEUP_ANY_LOW`。

> EN: Three functions, always compiled. `doSleep()` arms both ext1 and a timer; `doSleepW()` arms ext1 only;
> `sleepForAfter()` schedules the former after a delay.

## 3. 可达性分析 / Reachability

深睡入口只有两条，且都是隐藏接口：

```
GET /?sleep=30            → 立刻睡 30 分钟，到点复位开机
GET /?sleep=30&after=5    → 5 分钟后睡，睡 30 分钟后开机
telnet <device-ip> 23 → sleep 30 [5]
```

四个断点使实机无法通过正常交互进入深睡：

| # | 位置 | 状态 | 后果 |
|---|---|---|---|
| 1 | `WAKE_PIN1` / `WAKE_PIN2` 未定义（默认 255） | `rtc_gpio_is_valid_gpio()` 恒假，`mask = 0` | 深睡后**无按键可唤醒**，只能靠定时器或断电 |
| 2 | `IR_PIN` 未定义（默认 255） | `irWakeup()` 及其 `setup()` 调用点均在 `#if IR_PIN != 255` 内 | 红外唤醒链路整体不编译 |
| 3 | `EVT_BTNMODE` 中的 `doSleepW()` 被注释；`IR_POWER` 仅 `putRequest(NEWMODE, SLEEPING)` | 按键与遥控只显示一行 "SLEEPING" 文字 | 不进入深睡 |
| 4 | Web 前端（`script.js` / `options.html` / `updform.html` / `player.html` / `customize.html`）检索 `sleep` | 命中 0 次 | 无图形入口 |

> EN: Four breaks: no wake pin (mask = 0), IR wake path compiled out, key/IR handlers only draw a "SLEEPING"
> dialog, and no web entry anywhere in the front-end bundle.

## 4. 实现缺陷 / Defects

### 4.1 无引脚保持处理

工程内检索 `gpio_hold_en` / `gpio_deep_sleep_hold` 无任何结果。`doSleep()` 用 `analogWrite(BRIGHTNESS_PIN, 0)` 关背光，但进入深睡后数字域掉电、LEDC 停止，GPIO45 变为悬空：最终电平取决于外部上拉/下拉。若背光电路为低电平点亮，背光会重新亮起。同理，`MUTE_PIN` 也不再维持使能禁止电平。

该项必须实机用电流表与示波器确认，不能仅凭代码判断。

> EN: No `gpio_hold` anywhere. After entering deep sleep the backlight and mute pins float; their final state
> depends entirely on external pull resistors. Requires bench verification.

### 4.2 延时睡眠会被其他定时任务静默覆盖

`TimeKeeper::waitAndDo()` 只有一组槽位（`_doAfterTime` / `_aftercallback`），却有三个使用者：

| 调用点 | 用途 |
|---|---|
| `config.cpp` `sleepForAfter()` | 睡眠倒计时 → `doSleep` |
| `netserver.cpp`（`submitplaylistdone`） | 保存播放列表后 5 s 触发 `mqttplaylistSend` |
| `network.cpp`（SoftAP 模式） | `softapdelay` 分钟后 `rebootTime` |

因此设定 `&after=N` 后，只要在 N 分钟内从网页保存过一次播放列表（MQTT 已启用时），倒计时会被改写为「5 秒后发 MQTT 列表」，`doSleep` 永不执行，且无任何提示。

已确认列表页的自动返回使用独立成员 `_returnPlayerTime`，与本项无关。

> EN: `waitAndDo()` has a single slot shared by sleep countdown, delayed MQTT playlist push, and SoftAP reboot
> timer. A playlist save within the countdown window silently cancels the sleep.

### 4.3 `sleepfor` 未初始化且不持久化

`sleepfor` 在 `config.h` 中仅声明、无初值（全局对象零初始化 = 0），且不属于 `store` 结构、不写 EEPROM。

- 正常路径都先经 `sleepForAfter()` 赋值，因此不会触发问题；
- 但任何直接调用 `doSleep()` 的新代码都会得到 `esp_sleep_enable_timer_wakeup(0)`，即**睡下立刻醒**，形成重启循环；
- 重启后 `sleepfor` 归零，每次使用都必须重新下发。

> EN: `sleepfor` starts at 0 and is not persisted. Direct `doSleep()` calls would arm a zero-length timer and
> reboot in a loop; after any reboot the value is lost.

### 4.4 `doSleepW()` 缺少兜底

`doSleepW()` 不配定时器。在 `mask = 0` 的当前配置下若被调用，设备将**永久睡死**，只能按 RST 或断电恢复。这很可能是该调用点被注释的原因。

> EN: `doSleepW()` arms no timer; with `mask = 0` it would sleep forever, recoverable only by reset or power cycle.

## 5. 收益评估 / Benefit Assessment

深睡可把 ESP32-S3 主控降到微安级，但本板外设没有一处被真正断电：

| 外设 | 深睡时的状态 |
|---|---|
| LCD | `dsp.sleep()` 发送 `SLPIN` + `DISPOFF`，面板确实进入睡眠（此项正确） |
| 触摸 FT6X36 | 未发送任何休眠命令，控制器持续工作并周期性拉 INT |
| 外部 DAC / 功放 | I²S 三线悬空，静音脚悬空（见 4.1） |
| USB 通路 | 设备常插 USB 供电，桥片与 LDO 静态电流照常消耗 |

因此实际待机电流大概率仍在毫安量级，与「开机但熄屏」差别不大。**该结论为基于电路结构的推断，未经实测**；要定论需用 USB 电流表对比 `dspon=0` 与 `?sleep=1` 两种状态。

> EN: The panel does enter sleep-in, but the touch controller, DAC/amp and USB bridge stay powered. Expect
> mA-level standby rather than µA. Inference from circuit structure — not yet measured.

## 6. 语义注意 / Semantics

深睡唤醒等价于**复位**：从 `setup()` 重新执行，重连 WiFi、按 `lastStation` 恢复播放。因此该机制本质是「定时关机 + 定时开机」，不是「低功耗待机后恢复现场」。

RTC 走时不被 `millis()` 继承，醒来后需 NTP 重新校准，联网完成前时钟显示不可靠。

> EN: Wake-up equals reset, not resume: the device reboots, reconnects, and resumes the last station. RTC keeps
> time, but the clock display is unreliable until NTP sync completes.

## 7. 若要启用 / If Enabling

需同时处理四件事：

1. 选定 `WAKE_PIN1`：RTC 域内当前空闲为 **4–9、18**（GPIO 12 已被 `TFT_SCK` 占用，不可用）。
2. 把 `IR_POWER` / `EVT_BTNMODE` 改为调用 `doSleep()`（带定时器，可自恢复），而非 `doSleepW()`。
3. 补 `gpio_hold`（背光、静音脚）或改用 RTC GPIO 维持关断态；触摸与 DAC 需硬件级断电。
4. 把 `sleepForAfter` 的倒计时从 `waitAndDo` 单槽中拆出，或为 `waitAndDo` 增加独立槽位。

> EN: Needs a wake pin (4–9 or 18), `doSleep()` instead of `doSleepW()`, GPIO hold handling, and a dedicated
> timer slot so the countdown cannot be overwritten.
