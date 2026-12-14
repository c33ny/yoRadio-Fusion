# 已知遗留 / Known Issues

本清单只收录**已在当前代码上复核过**的条目；历史记录中未复核项不列入，以免误导。

> EN: Only items verified against the current tree are listed here.

## 1. `loop1()` 提前 return 导致功能互斥（高优先级）

`src/core/timekeeper.cpp` 中 `stallWatchdog` 分支在「不满足重连条件」时执行 `return true;`，这**会直接退出整个 `loop1()`**，而 `loop1()` 后续还有三段逻辑被一并跳过：

| 被跳过的内容 | 位置 |
|---|---|
| 换台超时跳台（`STALL_SKIP_SEC`） | `timekeeper.cpp` 跳台块 |
| 天气定时同步触发（`forceWeather`） | 同函数尾部 |
| NTP 定时同步触发 | 同函数尾部 |

触发条件是 `stallWatchdog != 0` **且** `eligible == false`。而 `eligible` 要求 `player.playAudioSeen`——即「曾经出过声」。这意味着：

> 一旦启用 `stallWatchdog`，**从未出声的电台必然命中 `!eligible`**，于是每轮都提前 return，换台超时跳台完全失效、天气与 NTP 同步也不再按时触发。

当前 `store.stallWatchdog` 默认为 0，走 `if (!stallWD)` 分支不返回，故功能正常。结论：**「断流重连」与「超时跳台」目前不能同时启用**，改动时须把该 `return` 改为只跳出所在块。

> EN: With `stallWatchdog` enabled, the `return true` fires for every station that has not produced audio yet,
> leaving `loop1()` early — which also skips stall-skip, weather and NTP scheduling. `stallWatchdog` and
> stall-skip are mutually exclusive today; the fix is to break out of the block instead of returning.

## 2. 播放列表存在重复条目

当前 314 条中有 **4 组重复 URL、合计 6 行**。均属可用电台，清理时会连带删除同 URL 的其它行，故未处理。

> EN: Four duplicate URLs (six lines) remain; all are working stations and were intentionally left alone.

## 3. 两级列表的实机交互未验收

映射算法已做全量往返校验，编译与 OTA 均通过，但分类页与两级导航的**视觉与手感**（高亮位置、返回是否顺滑、长按层级）无法远程触发，需现场点验。

> EN: Mapping verified programmatically; on-screen behaviour still needs a hands-on check.

## 4. 凭据管理 / Credential Handling

公开仓库，任何凭据都不得入库。

| 文件 | 现状 | 约定 |
|---|---|---|
| `yoRadio/data/data/wifi.csv` | 已被跟踪，**历史提交中含真实 SSID 与密码** | 不再提交该文件的修改；建议尽快轮换 WiFi 密码 |
| `yoRadio/mqttoptions.h` | 未跟踪 | 始终不入库；需要时复制 `mqttoptions.example.h` 后填写 |
| `HA/*.yaml` | 注释中出现过明文口令 | 提交前必须脱敏为占位符 |

`mqttoptions.h` 不存在的场景是受支持的：`options.h` 用 `__has_include` 探测，缺失时 MQTT 相关代码由 `#ifdef MQTT_ROOT_TOPIC` 整体剔除，工程照常编译运行。

若需从历史中彻底移除已泄露的 `wifi.csv`，需用 `git filter-repo` 重写历史并 `force-push`；这会改变所有既有提交 SHA，对 fork 关系有影响，应单独评估。

> EN: This is a public fork. `wifi.csv` has been tracked with a real SSID/password in history — rotate the
> credential. `mqttoptions.h` must never be committed; use the example file. HA YAML comments must be sanitised.
> Purging history requires a rewrite plus force-push and needs separate evaluation.

## 5. 未启用能力 / Dormant Capabilities

| 能力 | 状态 | 文档 |
|---|---|---|
| 深睡 | 代码存在、不可达、本板收益有限 | [03-deep-sleep.md](03-deep-sleep.md) |
| 红外遥控 | 无硬件、编译门控整体剔除、Flash 代价高 | [04-infrared.md](04-infrared.md) |

两者均已评估完毕，结论是维持关闭。

> EN: Both deep sleep and IR are implemented but dormant; assessments recommend leaving them off.

## 6. 维护约定 / Maintenance Notes

- 提交前检查 `git status` 全量输出，备份目录（`backup_*`）、`*.bak_*`、`*.before_cat` 等不应入库。
- 公开仓库中的设备地址统一写作 `<device-ip>`。
- 文档中的行号会随代码演进偏移，定位时以函数名与注释为准。
- 改动分区表后必须重新 `uploadfs`，否则 SPIFFS 与分区布局不一致；分区 CSV 不得带 UTF-8 BOM（会导致 `gen_esp32part.py` 解析失败）。

> EN: Keep backups out of the repo, redact device addresses, trust names over line numbers, re-flash SPIFFS after
> partition changes, and never save the partition CSV with a UTF-8 BOM.
