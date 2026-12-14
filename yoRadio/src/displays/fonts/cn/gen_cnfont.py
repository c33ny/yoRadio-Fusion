# -*- coding: utf-8 -*-
"""
yoRadio 汉字点阵字库生成器
=========================
输出 cnfont_data.h (纯数据) —— 不含任何渲染逻辑。

设计要点
--------
1. 字符集 = GBK 可解码全集 (约 21886 个) + ASCII 0x20..0x7E。
   查询: 二分查找 codepoint 在 cn_cp_table[] 中的下标,
   直接按下标 × 字形大小 定位点阵 —— 无哈希、无内存分配。

2. 定宽点阵 (每个字符固定 w×h 位), 以便:
      - 宽度计算 = 字符数 × (w + 间距), 简单稳定
      - 不依赖 GFXfont 的 yAdvance/xOffset 元数据
   中文宽度由 cnWidth() 直接算。

3. 按字节对齐: 每行 ceil(w/8) 字节, 每字 h 行。

输出文件头结构:
    cn_cp_table[]   uint16  排序好的码点
    cnXX_bitmap[]   uint8   定宽点阵
"""
import struct, sys, os
from PIL import Image, ImageDraw, ImageFont

FONT_HEI = r"C:\Windows\Fonts\simhei.ttf"       # 黑体: 笔画均匀, 小字号清晰
FONT_YH  = r"C:\Windows\Fonts\msyh.ttc"         # 微软雅黑 常规(<-- 不是 msyhbd, 那是 Bold)
HERE = os.path.dirname(os.path.abspath(__file__))

# (名称前缀, 像素字号, 字体文件, 格子高度)
#
# 字体选择依据:
#   cn20 是曲目名/电台名/列表的主用档。
#   早期 16px 用的是 simhei, 汉字显示出来明显比同排英文小 (用户反馈),
#   当时的判断是笔画太细, 于是换成微软雅黑 Bold —— 事后查明主因其实是
#   绘制锚点错位把字压小了, 与该换字重无关。字号提到 20px 后 Bold 的笔画
#   变成 3px, 实心像素是常规体的 1.74 倍, 屏上显得又黑又糊
#   (用户反馈"汉字是不是 bold 了, 显得很粗"), 故改回微软雅黑**常规** msyh.ttc。
#   注意: 目标始终是"与同排英文协调、不比英文小", 不是"压过英文" ——
#   用户从未提出后者, 那是早期误加的设计假设。
#   cn12 是小字档(状态栏/IP), 汉字极少出现, 保留黑体常规避免小字号加粗糊成一团。
#
# 格子高度比字号大 1px: 汉字基线落在倒数第 4 行, 多出的 3 行留给超密字
# (麓/鑫/擎 等笔画顶到 em 上沿的字) 与低于基线的下沉量, 避免被裁。
SIZES = [
    ("cn12", 12, FONT_HEI, 13),   # textsize <=1  状态栏小字
    ("cn17", 17, FONT_YH,  19),   # 天气跑马灯等需要比正文档小一号的场合
    ("cn20", 20, FONT_YH,  21),   # 正文档  电台名/曲目名/列表
]

# cn17 是"中间档": 天气跑马灯的 textsize=2 (Bold12) 与曲目名同档,
# 但曲目名在 20px 下正合适, 天气行却偏大。汉字点阵不能缩放, 只能单独生成一档。
#   20px → 墨迹 17~19px, 与同排 Bold12 英文(12px) 比例约 1.5, 用户反馈偏大
#   18px → 墨迹约 17.0px, 比例约 1.4, 用户仍反馈"还是偏大"
#   17px → 墨迹 15~17px, 比例约 1.4, 按用户反馈继续收小后的定稿
# 注: 这里的"比例"只作横向参考, 定档依据始终是用户看屏的主观反馈,
#     "汉字必须比英文大"不是用户要求, 不要拿它当判据。
# 格高 19 = 17px + 2: 17px 汉字的墨迹约 16.5px 高, 基线之上需要 15 行,
# 基线之下框形字再占 2px。若格高只给 18 (baseline=14), 顶部会被裁掉一栏,
# 所以沿用 cn18 验证过的 19 行几何, 只把字号调小。
# 代价: 7444 字 × 9B/行 × 19 行 ≈ 1.21MB。

# 灰度级数: 4bit = 16 级 (0=透明/背景, 15=完全前景)
# 抗锯齿靠边缘像素取中间灰度与背景混色实现, 视觉上消除锯齿
GRAY_LEVELS = 16


def load_charset():
    """字符集 = GB2312 全集 (6763 汉字 + 682 符号), 按码点排序去重

    设计约束 (用户要求): 字母、数字等 ASCII 一律沿用原 DejaVu 字体,
    不进字库。只收 U+0080 以上的字符 —— 即汉字 + 全角标点 + 中文符号。

    为什么从 GBK 全集 (21791) 缩到 GB2312 (7445):
    字库体积与字符数成正比。21791 字要占 5.17MB, 固件已到 8MB app 分区的
    96.4%, 汉字只能做到 16px 墨迹 —— 用户反馈明显小于英文。
    缩到 GB2312 后字库降到约 1.85MB, 换来两件事:
      1. 正文档从 16px 提到 20px 格 (墨迹 19.6px), 视觉比原来大 40%;
      2. 固件占用回落到约 58%, 给后续功能留出 3MB 余量。
    GB2312 覆盖日常用字 99.7%, 网络电台名几乎不会出现它的字集外字符;
    真遇到生僻字 (人名/古字), 渲染端会画空心方框占位, 不会吞字或越界。
    """
    cs = set()
    for hi in range(0x81, 0xFF):
        for lo in range(0x40, 0xFF):
            try:
                ch = bytes([hi, lo]).decode("gbk")
            except UnicodeDecodeError:
                continue
            if len(ch) != 1 or ord(ch) < 0x80:
                continue
            try:
                ch.encode("gb2312")          # 只保留 GB2312 可表示的字符
            except UnicodeEncodeError:
                continue
            cs.add(ord(ch))
    return sorted(cs)


def render_all(codepoints, px, font_path, cell_h):
    """渲染 4bit 灰度点阵。

    ── 抗锯齿原理 ─────────────────────────────────────────────────────────
    PIL 用 "L" (8bit 灰度) 模式渲染, FreeType 会做亚像素覆盖率计算,
    笔画边缘自然产生 0..255 的中间灰。再量化为 16 级 (0..15),
    绘制时按 alpha 与背景混色, 边缘即为半透明过渡 → 视觉上无锯齿。

    ── 存储格式 ───────────────────────────────────────────────────────────
    每像素 4bit, 一行 cell_w 个像素 = (cell_w+1)//2 字节 (高半字节在左)。
    12px 宽 → 6B/行, 20px 宽 → 10B/行。整字节对齐, 便于按字定位。

    返回 (bitmap_bytes, cell_w, cell_h)
    """
    font = ImageFont.truetype(font_path, px)
    cell_w = px                  # 汉字等宽, 格宽即字号
    rowbytes = (cell_w + 1) // 2  # 4bit/像素
    glyph_size = rowbytes * cell_h

    total = len(codepoints) * glyph_size
    print(f"  格子 {cell_w}x{cell_h}, {rowbytes}B/行, {glyph_size}B/字, 总计 {total/1048576:.2f} MB")
    if total > 6 * 1048576:
        sys.exit(f"ERROR: {px}px 4bit 字库 {total/1048576:.2f}MB 过大, 超出 app 分区余量")

    buf = bytearray(total)
    canvas = Image.new("L", (cell_w, cell_h), 0)
    draw = ImageDraw.Draw(canvas)
    # 锚点必须用 "ms" (水平居中 + 底部对齐 baseline), 不能用默认的 "la"。
    # 原因: 雅黑 Bold 的 ascender 比汉字实际字面高 5px, 若按 ascender 顶端对齐,
    #       字形会整体下沉 5px —— 19 行的格子只有 14 行落到墨迹上, 汉字被压小 26%。
    #
    # baseline 不放在最后一行, 而要往上留 DESCENT_MARGIN 行:
    #   中文方块字并非严格坐在基线上, "国/日/皿" 这类封口框的底横会低 3px
    #   (英文的 descender)。若 baseline 贴底, 这 3px 会被裁掉, 墨迹凭空少 3px。
    #   预留之后 20px 字的 19px 实际字面能完整落在 21 行格子里。
    DESCENT_MARGIN = 3
    baseline = cell_h - 1 - DESCENT_MARGIN
    for i, cp in enumerate(codepoints):
        draw.rectangle([0, 0, cell_w, cell_h], fill=0)
        try:
            # fill=255 = 完全前景; FreeType 抗锯齿产生中间灰
            draw.text((cell_w / 2.0, baseline), chr(cp), font=font, fill=255, anchor="ms")
        except Exception:
            pass
        px_data = canvas.load()
        base = i * glyph_size
        for y in range(cell_h):
            byte_base = base + y * rowbytes
            for xb in range(rowbytes):
                hi_x = xb * 2
                lo_x = hi_x + 1
                v_hi = (px_data[hi_x, y] * 15 + 127) // 255 if hi_x < cell_w else 0
                v_lo = (px_data[lo_x, y] * 15 + 127) // 255 if lo_x < cell_w else 0
                buf[byte_base + xb] = ((v_hi & 0x0F) << 4) | (v_lo & 0x0F)
        if (i + 1) % 5000 == 0:
            print(f"    {i+1}/{len(codepoints)}")
    return bytes(buf), cell_w, cell_h


def c_array(name, data: bytes, ctype="uint8_t", per_line=24, count=None):
    """count: 元素个数。uint16 数据必须显式给出, 否则会误用字节数当元素数。"""
    n = count if count is not None else len(data)
    out = [f"const {ctype} {name}[{n}] PROGMEM = {{"]
    if ctype == "uint16_t":
        vals = [f"0x{int.from_bytes(data[i:i+2], 'little'):04X}" for i in range(0, len(data), 2)]
    else:
        vals = [f"0x{b:02X}" for b in data]
    for i in range(0, len(vals), per_line):
        out.append("  " + ",".join(vals[i:i + per_line]) + ",")
    out.append("};")
    return "\n".join(out)


def main():
    cps = load_charset()
    maxcp = max(cps)
    print(f"字符集 {len(cps)} 个, 最大码点 U+{maxcp:04X}")

    use16 = maxcp <= 0xFFFF
    cp_bytes = b"".join(struct.pack("<H" if use16 else "<I", c) for c in cps)
    cp_ctype = "uint16_t" if use16 else "uint32_t"

    blocks = []
    meta = []
    for name, px, font_path, cell_h in SIZES:
        print(f"[{name}] {px}px  {os.path.basename(font_path)}")
        data, cw, ch = render_all(cps, px, font_path, cell_h)
        blocks.append((f"{name}_bitmap", data))
        meta.append((name, cw, ch))

    L = []
    L.append("/* 自动生成 —— 请勿手工编辑。生成器: gen_cnfont.py */")
    L.append("/* 字库: cn12=黑体(simhei) / cn20=微软雅黑常规(msyh)       */")
    L.append("/* 字符集: GBK 全集中的非 ASCII 部分                        */")
    L.append("/* 字母数字等 ASCII 不在此字库内, 仍由 DejaVu 字体渲染      */")
    L.append("/* 格式: 4bit 灰度抗锯齿, 每像素 0..15, 0=背景 15=前景      */")
    L.append("/*                                                          */")
    L.append("/* 本头文件只做 extern 声明 —— 数据实体在 cnfont_data.cpp。   */")
    L.append("/* 原因: 若在此处直接定义数组, 每个 include 它的 .cpp 都会    */")
    L.append("/* 生成一份私有副本, 字库会被复制多份而撑爆 Flash。          */")
    L.append("#pragma once")
    L.append("#include <Arduino.h>")
    L.append("")
    L.append(f"#define CN_CHAR_COUNT {len(cps)}")
    L.append(f"#define CN_CP_IS16 {1 if use16 else 0}")
    L.append("#define CN_BITS_PER_PX 4      /* 灰度位深 */")
    L.append(f"#define CN_GRAY_LEVELS {GRAY_LEVELS}")
    L.append("")
    for name, cw, ch in meta:
        L.append(f"#define {name.upper()}_W {cw}")
        L.append(f"#define {name.upper()}_H {ch}")
        L.append(f"#define {name.upper()}_ROWBYTES {((cw + 1) // 2)}")
    L.append("")
    L.append(f"extern const {cp_ctype} cn_cp_table[CN_CHAR_COUNT];")
    for name, data in blocks:
        L.append(f"extern const uint8_t {name}[{len(data)}];")
    L.append("")

    h_path = os.path.join(HERE, "cnfont_data.h")
    with open(h_path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(L))

    D = []
    D.append("/* 自动生成 —— 请勿手工编辑。生成器: gen_cnfont.py */")
    D.append("/* 字库数据实体: 全工程唯一一份, 必须只在本文件定义。         */")
    D.append("#include \"cnfont_data.h\"")
    D.append("")
    D.append(c_array("cn_cp_table", cp_bytes, cp_ctype, 16, count=len(cps)))
    D.append("")
    for name, data in blocks:
        D.append(c_array(name, data, "uint8_t", 24))
        D.append("")

    c_path = os.path.join(HERE, "cnfont_data.cpp")
    with open(c_path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(D))

    print(f"\n输出: {h_path}  ({os.path.getsize(h_path)/1024:.1f} KB)")
    print(f"输出: {c_path}  ({os.path.getsize(c_path)/1048576:.2f} MB)")


if __name__ == "__main__":
    main()
