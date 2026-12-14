# 两级电台列表 / Two-Level Station List

将原来的单层电台列表改为「分类 → 电台」两级结构，触屏与编码器两种输入方式保持一致，Web 端同步提供分类筛选。

> EN: The flat station list became a two-level structure (category → station), with identical navigation for
> touch and rotary encoder, plus a matching category filter in the web UI.

## 1. 数据模型 / Data Model

**不新增文件、不新增列**：直接复用 `playlist.csv` 的第 4 列。该列在 Web 前端原本即命名为 `genre`，旧固件完全忽略它，因此格式向后兼容——旧固件读同一张表只是看不到分类。

行格式（制表符分隔）：

```
名称 \t URL \t 备注 \t 分类
```

> EN: Category is stored in the existing 4th column (`genre`). No schema change, fully backward compatible.

分类在固件侧的约束：

| 常量 | 值 | 含义 |
|---|---|---|
| `CAT_MAX` | 12 | 最大分类数 |
| `CAT_NAME_LEN` | 24 | 分类名缓冲长度 |
| `CAT_ALL` | 0xFF | 「全部电台」视图 / 未归类标记 |

内存代价：每台 1 字节（`_catOf[]`），314 条约 314 B；分类名 12×24 B。

> EN: 1 byte per station for the category id, plus a small fixed table for names — negligible at 314 stations.

当前 314 条的实际分布：

| 分类 | 条数 |
|---|---|
| 地方广播 | 130 |
| 外语电台 | 66 |
| 电视伴音 | 50 |
| 音乐台 | 38 |
| 网络特色 | 15 |
| 央广·国家台 | 15 |
| 合计 | 314 |

分类顺序由 `_sortCategories()` 按预设优先级重排，不依赖 CSV 中首次出现的顺序。

> EN: Category order is fixed by `_sortCategories()`, not by first appearance in the CSV.

## 2. 视图映射 / View Mapping

两级结构引入了「视图位置」与「电台全局号」两个坐标，二者必须显式换算，这是本次改造的核心风险点。

| 接口 | 语义 |
|---|---|
| `viewLength()` | 当前视图条目数（过滤视图含首行「返回」，故为 分类条数 + 1） |
| `viewToStation(pos)` | 视图位置（1 基）→ 电台号（1 基）；返回 **0** 表示「返回」行 |
| `stationToView(st)` | 电台号 → 视图位置；返回 0 表示不在当前视图 |
| `viewLine(pos, ...)` | 按视图位置取显示文本，内部完成换算与「返回」行构造 |
| `categoryOfStation(st)` | 电台所属分类 id，返回 `CAT_ALL` 表示未归类 |
| `setViewCat(c)` / `viewFiltered()` | 切换视图 / 判断当前是否过滤 |

「全部电台」视图下视图位置与电台号恒等，因此旧行为不受影响。

> EN: `currentPlItem` now denotes a **view position**, not a global station index. Every site that consumed it as
> an index must route through `viewToStation()`. In the "All" view the two are identical, so legacy behaviour holds.

## 3. 固件改动 / Firmware Changes

### 配置层 `src/core/config.h` / `config.cpp`

- 新增 `buildCategories()`：在 `indexPlaylist()` 末尾与 `initPlaylist()`（索引已存在分支）调用，单次扫描建立分类表，不额外读文件。
- 新增 `_sortCategories()`：按预设顺序重排并重映射分类 id。
- 新增第 2 节列出的全部视图接口，以及 `catTotal()` / `catCountAt()` / `catNameAt()` 供渲染层使用。
- `viewLine()` 的返回行文本为 `CAT_BACK_LABEL`，中文 `< 返回`、英文 `< BACK`。

### 渲染层 `src/displays/widgets/widgets.cpp` / `.h`

- `_loadPlaylistPage()` 与 `_fillPlMenu()` 由「按原始索引 seek 文件」改为「经 `config.viewLine()` 取行」，从而同时支持分类过滤与返回行。
- 新增 `drawCategories(selected)`：绘制分类页，`selected = 0` 表示「全部电台」，行数 = `catTotal() + 1`，复用原有字体与配色。

### 显示层 `src/core/display.h` / `display.cpp`

- `displayMode_e` 新增 `CATEGORIES`；`displayRequestType_e` 新增 `DRAWCATEGORIES`。
- 新增成员 `catPlItem`（分类页高亮项，0 = 全部）。
- 进入 `STATIONS` 时用 `stationToView(lastStation)` 定位；若落在「返回」行则改到首台。

### 输入层 `src/core/controls.cpp`

- 新增宏 `IS_LIST_MODE()`：`STATIONS || CATEGORIES`，统一两类列表的行为分支。
- 播放页转动 → 进入 `CATEGORIES`（原为直接进 `STATIONS`）。
- 分类页确认 → `setViewCat()` 后进入 `STATIONS`；「全部电台」映射为 `CAT_ALL`。
- 电台页首行「返回」→ 退回分类页；长按逐级后退（电台 → 分类 → 播放）。
- 红外/物理 UP/DOWN 在列表模式下只移动高亮，不再改变播放。

### 触摸层 `src/core/touchscreen.cpp`

- 播放页下滑 → 分类页（原为直接进电台列表）。
- 分类页与电台页滑动移动高亮，轻点确认，长按逐级后退。

### 联动修正

- `src/core/timekeeper.cpp`：`directChannelChange` 直选功能改用 `viewToStation(currentPlItem)`，落在「返回」行时不切台。
- `src/core/netserver.cpp`：收到 `PLAYLISTSAVED` 后调用 `setViewCat(CAT_ALL)`，避免换表后停留在已失效的分类。

> EN: Key edits: new `CATEGORIES` mode and `DRAWCATEGORIES` request; `viewLine()`-based list rendering;
> `IS_LIST_MODE()` unifying encoder/IR/physical-key handling; `viewToStation()` in direct-channel-change;
> and a view reset after playlist upload.

## 4. Web 端改动 / Web Changes

- 播放列表页新增第一级「分类条」（`#catbar`）：`全部 (314)` 加各分类，并带条目计数 chip；点击即过滤第二级列表，过滤时同步 chip 高亮状态。
- 列表编辑行的分类输入改为带候选：`list="genres"` 绑定动态生成的 `<datalist>`，占位符改为「分类」。
- 分类数据源与设备一致，均取自第 4 列，因此 Web 端改动立即反映到设备的两级导航。

> EN: A category chip bar filters the list client-side; the per-row category input now offers a datalist
> of known categories. Both read the same 4th column the firmware uses.

## 5. 验证 / Verification

| 项目 | 结果 |
|---|---|
| 编译 | Flash 86.7%（5 911 680 / 6 815 744 B），静态 RAM 29.6% |
| OTA 下发 | 返回 OK，约 47 s，自动从新分区启动 |
| 播放列表一致性 | 设备端 `playlist.csv` 与本地 md5 一致 |
| 索引重建 | `index.dat` = 1 256 B = 314 × 4 |
| 映射算法 | 用脚本复刻 `viewToStation` / `stationToView` 做全量往返校验，结果 PASS，各分类条目数与首台均正确 |

映射算法的离线复刻校验是这次改造的主要验证手段：它覆盖了「全部」与 6 个分类视图下的每一个视图位置，逐点验证「位置 → 电台 → 位置」往返一致，可在不接触实机的情况下排除索引偏移类错误。

> EN: The mapping was verified by re-implementing `viewToStation`/`stationToView` in a script and running an
> exhaustive round-trip over every view position; all views passed.

**待实机确认**：分类页与两级交互的视觉表现（高亮位置、返回是否顺滑）无法远程触发，需现场点验。

> EN: On-screen interaction still needs a hands-on check; it cannot be triggered remotely.
