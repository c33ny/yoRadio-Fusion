/* 自动生成 —— GBK 双字节 → Unicode 码点映射表
   索引 = (hi - 0x81) * 191 + (lo - 0x40),  值 0 表示该组合无字符
   生成器: gen_gbkmap.py
   本头文件只做 extern 声明, 数据实体在 gbkmap_data.cpp */
#pragma once
#include <Arduino.h>

#define GBKMAP_HI0   0x81
#define GBKMAP_LO0   0x40
#define GBKMAP_WIDTH 191
#define GBKMAP_SIZE  24066

extern const uint16_t gbk_unicode_table[GBKMAP_SIZE];
