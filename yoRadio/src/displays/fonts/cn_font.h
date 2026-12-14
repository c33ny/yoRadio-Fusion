#pragma once
#ifndef cn_font_h
#define cn_font_h

/*******************************************************************************
 *  cn_font.h  –  汉字点阵渲染层 (与 yo_freefonts.h 配合)
 *
 *  分工:
 *      ASCII (U+0020..U+007E) → 继续用原有 GFXfont (DejaVu), 一字不改
 *      非 ASCII (汉字/全角标点) → 查 cnfont_data.h 点阵并逐像素绘制
 *
 *  这样英文数字的外观、字宽、排版完全保持原样, 只有中文走新字库。
 *
 *  档位映射 (textsize → 字号):
 *      0 与 1 → cn12 (12px, 状态栏小字)
 *      2 及以上 → cn20 (20px, 曲目名/电台名/列表)
 *
 *  字符集: GB2312 全集 (7444 个字符, 含 6763 汉字), 以 uint16 排序表 + 二分查找。
 *  无动态内存分配, 点阵在 Flash (PROGMEM) 中直接读取。
 ******************************************************************************/

#include <Adafruit_GFX.h>
#include "cn/cnfont_data.h"

/* ── 一个档位的描述 ─────────────────────────────────────────────────────── */
struct CnFace {
  const uint8_t *bitmap;
  uint8_t  w;      /* 格宽 */
  uint8_t  h;      /* 格高 (含上下留白) */
  uint8_t  rowbytes;
  uint8_t  size;   /* 字号 px, 用于行高换算 */
};

/* ── 尺寸覆盖开关 ────────────────────────────────────────────────────────
 *
 *  0   = 按字体行高自动选档 (默认, 绝大多数控件用这个)
 *  17  = 强制用 cn17 档 (天气跑马灯)
 *  20  = 强制用 cn20 档
 *
 *  为什么需要它: 汉字点阵不能缩放, 档位是编译期生成的定宽位图。
 *  曲目名与天气行的 textsize 都是 2 (Bold12), 自动分档必然同档,
 *  但两者视觉需求不同。用一个全局开关在绘制期间临时指定档位,
 *  由 CnSizeGuard 在作用域结束时自动复位, 不影响其它控件。
 */
extern uint8_t cnSizeOverride;

/* 按像素字号选档位 —— 字库只有 12/17/20 三档 */
inline CnFace cnFacePx(uint8_t px) {
  CnFace f;
  if (px >= 19) {
    f.bitmap = cn20_bitmap; f.w = CN20_W; f.h = CN20_H; f.rowbytes = CN20_ROWBYTES; f.size = 20;
  } else if (px >= 14) {
    f.bitmap = cn17_bitmap; f.w = CN17_W; f.h = CN17_H; f.rowbytes = CN17_ROWBYTES; f.size = 17;
  } else {
    f.bitmap = cn12_bitmap; f.w = CN12_W; f.h = CN12_H; f.rowbytes = CN12_ROWBYTES; f.size = 12;
  }
  return f;
}

inline CnFace cnFaceFor(uint8_t textsize) {
  /* 字库只有 cn12/cn17/cn20 三档:
       textsize >= 2  → cn20   (曲目名 2 / 电台名 3 / 大标题 4 都是正文以上)
       textsize <= 1  → cn12   (小字、状态栏)
     20px 是缩到 GB2312 字符集(6763 字)换来的: 字库 1.85MB, 固件占用回落到
     约 58%。若回到 GBK 全集(21791 字)则只能做到 16px, 视觉明显偏小。

     注意: 本函数按 textsize 数字判断, 只在没有 GFXfont 时使用。
     控件绘制请一律走 cnFaceForFont(), 因为 textsize 与字号是非线性的。 */
  return cnFacePx(textsize >= 2 ? 20 : 12);
}

/* ── 按 GFXfont 的实际行高选汉字档位 (控件绘制必须用这个) ────────────────
 *
 *  为什么不能用 textsize 数字分档:
 *      yoRadio 的 textsize 与字号并非线性对应 ——
 *        textsize 1 → DejaVuSans13    yAdvance 22
 *        textsize 2 → DejaVuSansBold12 yAdvance 19
 *     也就是说 textsize=1 的字其实比 textsize=2 还高。
 *     而选台列表 playlistConf 恰恰用的是 textsize=1, 旧逻辑按 "<=1 用小档"
 *     处理 → 列表汉字只有 12px, 同排英文却是 12px 大写, 视觉上汉字只剩 2/3。
 *
 *  判据: 以 19 为界 —— 六个字体的行高是 13/18/19/22/23/26, 唯一可分:
 *        19,22,23,26 (Bold12/Sans13/Bold14/Bold16) → cn20  正文档
 *        13,18       (Sans8/Bold8/Sans11)          → cn12  小字档
 */
inline CnFace cnFaceForFont(const GFXfont* f) {
  /* 控件显式指定的档位优先 (天气跑马灯要小一号) */
  if (cnSizeOverride) return cnFacePx(cnSizeOverride);
  uint8_t ya = f ? pgm_read_byte(&f->yAdvance) : 0;
  return cnFacePx(ya >= 19 ? 20 : 12);
}

/* ── 作用域内临时指定汉字档位, 退出时自动复位 ──────────────────────────
 *  用法:  CnSizeGuard _g(18);   // 本作用域内汉字按 18px 档绘制
 *  为什么要 RAII: 绘制函数里有多个提前 return 的分支, 手工置位/复位容易漏。
 */
struct CnSizeGuard {
  uint8_t _saved;
  explicit CnSizeGuard(uint8_t px) : _saved(cnSizeOverride) {
    if (px) cnSizeOverride = px;
  }
  ~CnSizeGuard() { cnSizeOverride = _saved; }
  CnSizeGuard(const CnSizeGuard&) = delete;
  CnSizeGuard& operator=(const CnSizeGuard&) = delete;
};

/* ── UTF-8 解码: 读一个码点, 返回消耗的字节数 (0 = 结束) ───────────────── */
inline uint8_t cnUtf8Next(const uint8_t *p, uint32_t *cp) {
  if (!p || !*p) { *cp = 0; return 0; }
  if (*p < 0x80)            { *cp = *p;             return 1; }
  if ((*p & 0xE0) == 0xC0)  { if (!p[1]) { *cp = *p; return 1; }
                              *cp = ((uint32_t)(*p & 0x1F) << 6) | (p[1] & 0x3F); return 2; }
  if ((*p & 0xF0) == 0xE0)  { if (!p[1] || !p[2]) { *cp = *p; return 1; }
                              *cp = ((uint32_t)(*p & 0x0F) << 12) | ((uint32_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F); return 3; }
  if ((*p & 0xF8) == 0xF0)  { if (!p[1] || !p[2] || !p[3]) { *cp = *p; return 1; }
                              *cp = ((uint32_t)(*p & 0x07) << 18) | ((uint32_t)(p[1] & 0x3F) << 12)
                                  | ((uint32_t)(p[2] & 0x3F) << 6) | (p[3] & 0x3F); return 4; }
  *cp = *p; return 1;   /* 非法起始字节, 跳过 */
}

/* ── 码点 → 字库下标 (二分查找, 找不到返回 -1) ─────────────────────────── */
inline int16_t cnGlyphIndex(uint32_t cp) {
  if (cp < 0x80 || cp > 0xFFFF) return -1;
  uint16_t key = (uint16_t)cp;
  int32_t lo = 0, hi = CN_CHAR_COUNT - 1;
  while (lo <= hi) {
    int32_t mid = (lo + hi) >> 1;
    uint16_t v = pgm_read_word(&cn_cp_table[mid]);
    if (v == key) return (int16_t)mid;
    if (v < key) lo = mid + 1; else hi = mid - 1;
  }
  return -1;
}

/* ── 判断码点是否需要走汉字字库 ──────────────────────────────────────────
 *
 *  判据不是"非 ASCII 就是汉字", 而是"当前英文字体没有这个字形才是汉字"。
 *
 *  原因: DejaVu*_HU 系列覆盖 U+0020..U+017E, 里面已经有
 *        °(U+00B0, 5x5)  ·(U+00B7, 2x3)  é(é 等 Latin-1 带音标字母),
 *        这些符号本就该用英文字体画 —— 尺寸、基线、前进宽度都正确。
 *
 *  旧判据 cp >= 0x80 会把它们全塞进汉字点阵:
 *        · 在字库里只存了 U+30FB(gb2312 解码的码点), 运行时的 U+00B7 查不到
 *        → 屏幕上那个空心方框就是它。天气行里有 4 个 ·, 一共 4 个框。
 *        ° 则被塞进 20x21 的汉字格, 字小格大、位置偏高, 看着像个小撇。
 *
 *  新判据: cp < 0x80              → ASCII, 英文字体
 *          cp <= font->last      → 英文字体有, 用它 (含 Latin-1 / Latin Ext-A)
 *          cp >  font->last      → 真汉字/全角/其他, 才走点阵
 *  传入 f = nullptr 时退回旧行为 (无 GFXfont 场景)。 */
inline bool cnIsWide(uint32_t cp, const GFXfont *f = nullptr) {
  if (cp < 0x80) return false;
  if (!f) return true;
  return cp > (uint32_t)pgm_read_word(&f->last);
}

/* ── 按 alpha(0..15) 把前景色与背景色混合 (RGB565) ───────────────────────
 *  抗锯齿的关键: 边缘像素取中间 alpha, 混合出的颜色介于前景与背景之间,
 *  视觉上即为平滑过渡。
 *  为速度考虑用整数近似: c = bg + (fg - bg) * a / 15, 逐通道独立计算,
 *  绿色分量 6bit 需单独处理, 避免跨通道进位污染。 */
inline uint16_t cnBlend565(uint16_t fg, uint16_t bg, uint8_t a) {
  if (a == 0)  return bg;
  if (a >= 15) return fg;
  uint16_t fr = (fg >> 11) & 0x1F, fgc = (fg >> 5) & 0x3F, fb = fg & 0x1F;
  uint16_t br = (bg >> 11) & 0x1F, bgc = (bg >> 5) & 0x3F, bb = bg & 0x1F;
  uint16_t r = br + (((int16_t)fr - (int16_t)br) * a) / 15;
  uint16_t g = bgc + (((int16_t)fgc - (int16_t)bgc) * a) / 15;
  uint16_t b = bb + (((int16_t)fb - (int16_t)bb) * a) / 15;
  return (uint16_t)(((r & 0x1F) << 11) | ((g & 0x3F) << 5) | (b & 0x1F));
}

/* ── 绘制一个汉字 (左上角 x,y; 返回绘制宽度) ─────────────────────────────
 *  4bit 灰度点阵: 每像素 0..15, 高半字节在左。逐像素按 alpha 混色绘制。
 *  优化: alpha==0 跳过, alpha==15 直接画前景色, 只有边缘像素才做混色,
 *        因此内部笔画(占比大)几乎无额外开销。 */
inline uint16_t cnDrawGlyph(Adafruit_GFX &gfx, const CnFace &f, uint16_t cp,
                            int16_t x, int16_t y, uint16_t fg, uint16_t bg) {
  int16_t gi = cnGlyphIndex(cp);
  if (gi < 0) {
    /* 字库缺字: 画一个空心方块占位, 保证不吞字符也不越界 */
    if (bg != fg) gfx.fillRect(x, y, f.w, f.h, bg);
    gfx.drawRect(x + 1, y + 1, f.w - 3, f.h - 3, fg);
    return f.w;
  }
  uint32_t base = (uint32_t)gi * f.rowbytes * f.h;
  for (uint8_t yy = 0; yy < f.h; yy++) {
    uint32_t rowbase = base + (uint32_t)yy * f.rowbytes;
    for (uint8_t xb = 0; xb < f.rowbytes; xb++) {
      uint8_t b = pgm_read_byte(&f.bitmap[rowbase + xb]);
      if (!b) {
        /* 整字节全透明 (两像素都是 0), 填背景后跳过 */
        if (bg != fg) gfx.drawPixel(x + xb * 2, y + yy, bg);
        if (bg != fg && xb * 2 + 1 < f.w) gfx.drawPixel(x + xb * 2 + 1, y + yy, bg);
        continue;
      }
      uint8_t a_hi = (b >> 4) & 0x0F;
      uint8_t a_lo = b & 0x0F;
      uint8_t xx = xb * 2;
      if (xx < f.w) {
        gfx.drawPixel(x + xx, y + yy, a_hi == 15 ? fg : cnBlend565(fg, bg, a_hi));
      }
      if (xx + 1 < f.w) {
        gfx.drawPixel(x + xx + 1, y + yy, a_lo == 15 ? fg : cnBlend565(fg, bg, a_lo));
      }
    }
  }
  return f.w;
}

/* ── 混合字符串宽度: ASCII 用 GFXfont 宽度, 汉字用格宽 ───────────────────
 *  gfxFont 可为 nullptr —— 此时 ASCII 按 textsize 的 6*size 估算, 与原生 5x7
 *  字体接近。汉字仍然按字库格宽计算。
 *  asciiSize: 原生字体缩放倍数 (textsize), 仅当 gfxFont == nullptr 时使用。 */
inline uint16_t cnStringWidth(const GFXfont *gfxFont, uint8_t cnTextsize,
                              uint8_t asciiSize, const char *str) {
  if (!str) return 0;
  CnFace cf = cnFaceForFont(gfxFont);   /* 按实际行高分档, 不用 textsize 数字 */
  uint16_t w = 0;
  const uint8_t *p = (const uint8_t *)str;
  while (*p) {
    uint32_t cp;
    uint8_t n = cnUtf8Next(p, &cp);
    if (!n) break;
    if (cnIsWide(cp, gfxFont)) {
      w += cf.w;
    } else if (gfxFont) {
      uint16_t first = pgm_read_word(&gfxFont->first);
      uint16_t last  = pgm_read_word(&gfxFont->last);
      if (cp >= first && cp <= last) {
        const GFXglyph *g = (const GFXglyph *)pgm_read_ptr(&gfxFont->glyph);
        w += pgm_read_byte(&g[cp - first].xAdvance);
      }
    } else {
      w += 6 * (asciiSize ? asciiSize : 1);
    }
    p += n;
  }
  return w;
}

/* ── 混合字符串打印: 光标起点取 gfx.getCursorX/Y ──────────────────────────
 *  ASCII 部分由调用方用原字体绘制 (这里不处理), 本函数只处理整串,
 *  所以 ASCII 也必须在这里画 —— 用 gfxFont 逐字绘制以保证与原逻辑一致。
 *
 *  baselineY: 汉字绘制起始 Y。GFXfont 的 cursor Y 是基线, 汉字格需要
 *  y = baseline - ascent(约 4/5 字高)。asciiSize 用于无 gfxFont 时。 */
inline void cnPrintUtf8(Adafruit_GFX &gfx, const char *str,
                        uint16_t fg, uint16_t bg,
                        const GFXfont *gfxFont, uint8_t cnTextsize, uint8_t asciiSize) {
  if (!str) return;
  CnFace cf = cnFaceForFont(gfxFont);   /* 按实际行高分档, 不用 textsize 数字 */
  int16_t x = gfx.getCursorX();
  int16_t y = gfx.getCursorY();

  const uint8_t *p = (const uint8_t *)str;
  while (*p) {
    uint32_t cp;
    uint8_t n = cnUtf8Next(p, &cp);
    if (!n) break;
    p += n;

    /* 只有当前英文字体没有的字才走点阵; 汉字 >= U+4E00 必然在此列 */
    if (cnIsWide(cp, gfxFont)) {
      /* 汉字: 格顶对齐到光标 y (调用方已按基线偏移算好) */
      x += cnDrawGlyph(gfx, cf, (uint16_t)cp, x, y, fg, bg);
    } else {
      /* ASCII 走原字体 */
      if (gfxFont) {
        gfx.drawChar(x, y, (unsigned char)cp, fg, bg, 1);
        uint16_t first = pgm_read_word(&gfxFont->first);
        uint16_t last  = pgm_read_word(&gfxFont->last);
        if (cp >= first && cp <= last) {
          const GFXglyph *g = (const GFXglyph *)pgm_read_ptr(&gfxFont->glyph);
          x += pgm_read_byte(&g[cp - first].xAdvance);
        } else {
          x += 6;
        }
      } else {
        uint8_t s = asciiSize ? asciiSize : 1;
        gfx.drawChar(x, y, (unsigned char)cp, fg, bg, s);
        x += 6 * s;
      }
    }
  }
  gfx.setCursor(x, y);
}

/* ── 判断字符串是否含需要汉字字库的字符 ────────────────────────────────── */
inline bool cnHasWide(const char *str) {
  if (!str) return false;
  const uint8_t *p = (const uint8_t *)str;
  while (*p) {
    if (*p >= 0x80) return true;
    p++;
  }
  return false;
}

#endif  /* cn_font_h */
