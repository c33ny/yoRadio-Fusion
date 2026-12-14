# yoRadio-Fusion · 工程说明 / Engineering Notes

本目录记录 ES3C28P 定制固件的工程现状、已完成的改造与未启用能力的评估结论。
This directory documents the current state, completed modifications, and assessments of unused capabilities for the ES3C28P custom firmware.

---

## 文档索引 / Index

| 文档 | 内容 |
|---|---|
| [01-hardware-build.md](01-hardware-build.md) | 硬件配置、引脚分配、分区表、构建环境、体积占用<br>*Hardware, pin map, partitions, build setup* |
| [02-station-list-two-level.md](02-station-list-two-level.md) | 两级电台列表（分类 → 电台）的数据模型与实现<br>*Two-level station list: data model and implementation* |
| [03-deep-sleep.md](03-deep-sleep.md) | 深睡机制可达性、实现缺陷与收益评估<br>*Deep sleep: reachability, defects, benefit assessment* |
| [04-infrared.md](04-infrared.md) | 红外遥控接口的硬件缺失、编译门控与启用代价<br>*Infrared: missing hardware, compile gates, enablement cost* |
| [05-known-issues.md](05-known-issues.md) | 已知遗留问题与维护约定<br>*Known issues and maintenance conventions* |

---

## 平台速览 / Platform at a Glance

| 项目 | 值 |
|---|---|
| 目标板 | ES3C28P（ESP32-S3，16 MB flash QIO + 8 MB PSRAM OPI） |
| 显示 | 2.8" ILI9341 320×240，SPI |
| 触摸 | FT6X36 电容屏，I²C |
| 音频 | I²S 外部 DAC（板载 ES8311 已禁用） |
| 输入 | 增量式编码器（含按键）、电容触摸 |
| 固件基线 | yoRadio-Fusion，基于 ёRadio v0.9.720 |
| 分区 | 双 OTA，app 槽各 6.5 MB |
| 当前占用 | Flash 86.7%（5 911 680 / 6 815 744 B） |

> EN: ESP32-S3 (16 MB flash + 8 MB PSRAM), ILI9341 320×240, FT6X36 touch, external I²S DAC,
> rotary encoder, dual-OTA layout with 6.5 MB app slots, Flash usage 86.7%.

---

## 阅读约定 / Conventions

- 文中 `文件:行号` 指仓库内相对路径，随代码演进而可能偏移，以函数名为准。
- 涉及设备实机地址处统一写作 `<device-ip>`，请勿在公开文档中写入内网地址与凭据。
- 每节末尾以 `> EN:` 给出英文结论，正文保持中文。

> EN: `file:line` references may drift as code evolves — trust function names over line numbers.
> Device addresses are written as `<device-ip>`; never commit internal addresses or credentials.
