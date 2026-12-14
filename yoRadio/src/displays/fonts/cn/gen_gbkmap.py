# -*- coding: utf-8 -*-
"""
GBK 双字节 → Unicode 码点映射表生成器
输出:
    gbkmap_data.h   仅 extern 声明
    gbkmap_data.cpp 数据实体 (全工程唯一, 避免多份副本撑爆 Flash)
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
HI0, LO0 = 0x81, 0x40
HI1, LO1 = 0xFE, 0xFE
W = LO1 - LO0 + 1
N = (HI1 - HI0 + 1) * W

tab = [0] * N
cnt = 0
for hi in range(HI0, HI1 + 1):
    for lo in range(LO0, LO1 + 1):
        try:
            ch = bytes([hi, lo]).decode("gbk")
        except UnicodeDecodeError:
            continue
        if len(ch) == 1 and ord(ch) >= 0x80:
            tab[(hi - HI0) * W + (lo - LO0)] = ord(ch)
            cnt += 1
print(f"映射条目 {cnt}, 表长 {N}, 字节 {N * 2}")


def c_array(name, values, per_line=20):
    out = [f"const uint16_t {name}[{len(values)}] PROGMEM = {{"]
    items = [f"0x{v:04X}" for v in values]
    for i in range(0, len(items), per_line):
        out.append("  " + ",".join(items[i:i + per_line]) + ",")
    out.append("};")
    return "\n".join(out)


hdr_h = f"""/* 自动生成 —— GBK 双字节 → Unicode 码点映射表
   索引 = (hi - 0x{HI0:02X}) * {W} + (lo - 0x{LO0:02X}),  值 0 表示该组合无字符
   生成器: gen_gbkmap.py
   本头文件只做 extern 声明, 数据实体在 gbkmap_data.cpp */
#pragma once
#include <Arduino.h>

#define GBKMAP_HI0   0x{HI0:02X}
#define GBKMAP_LO0   0x{LO0:02X}
#define GBKMAP_WIDTH {W}
#define GBKMAP_SIZE  {N}

extern const uint16_t gbk_unicode_table[GBKMAP_SIZE];
"""

hdr_c = "/* 自动生成 —— 请勿手工编辑。生成器: gen_gbkmap.py */\n"
hdr_c += '#include "gbkmap_data.h"\n\n'
hdr_c += c_array("gbk_unicode_table", tab) + "\n"

hp = os.path.join(HERE, "gbkmap_data.h")
cp = os.path.join(HERE, "gbkmap_data.cpp")
open(hp, "w", encoding="utf-8", newline="\n").write(hdr_h)
open(cp, "w", encoding="utf-8", newline="\n").write(hdr_c)
print(f"输出 {hp}, {cp}")
