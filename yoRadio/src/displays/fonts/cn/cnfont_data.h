/* 自动生成 —— 请勿手工编辑。生成器: gen_cnfont.py */
/* 字库: cn12=黑体(simhei) / cn20=微软雅黑常规(msyh)       */
/* 字符集: GBK 全集中的非 ASCII 部分                        */
/* 字母数字等 ASCII 不在此字库内, 仍由 DejaVu 字体渲染      */
/* 格式: 4bit 灰度抗锯齿, 每像素 0..15, 0=背景 15=前景      */
/*                                                          */
/* 本头文件只做 extern 声明 —— 数据实体在 cnfont_data.cpp。   */
/* 原因: 若在此处直接定义数组, 每个 include 它的 .cpp 都会    */
/* 生成一份私有副本, 字库会被复制多份而撑爆 Flash。          */
#pragma once
#include <Arduino.h>

#define CN_CHAR_COUNT 7444
#define CN_CP_IS16 1
#define CN_BITS_PER_PX 4      /* 灰度位深 */
#define CN_GRAY_LEVELS 16

#define CN12_W 12
#define CN12_H 13
#define CN12_ROWBYTES 6
#define CN17_W 17
#define CN17_H 19
#define CN17_ROWBYTES 9
#define CN20_W 20
#define CN20_H 21
#define CN20_ROWBYTES 10

extern const uint16_t cn_cp_table[CN_CHAR_COUNT];
extern const uint8_t cn12_bitmap[580632];
extern const uint8_t cn17_bitmap[1272924];
extern const uint8_t cn20_bitmap[1563240];
