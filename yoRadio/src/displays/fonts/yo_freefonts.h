#pragma once
#ifndef yo_freefonts_h
#define yo_freefonts_h

/*******************************************************************************
 *  yo_freefonts.h  –  DejaVu Sans GFXfont, teljes magyar karakterkészlettel
 *
 *  Az Adafruit_GFX drawChar() csak unsigned char (uint8_t) paramétert fogad,
 *  ezért az ő (U+0151) és ű (U+0171) csonkolódna 'Q'-ra és 'q'-ra.
 *  A yoDrawGlyph() saját glyph renderer uint16_t kódponttal oldja meg ezt.
 *
 *  ── 汉字扩展 (2026-12-02) ────────────────────────────────────────────────
 *  ASCII (U+0020..U+007E) → 仍由 DejaVu GFXfont 渲染, 外观/字宽/排版不变
 *  非 ASCII (汉字/全角)   → cn_font.h 的汉字点阵 (字号随 textsize 档位)
 *  分流逻辑集中在本文件的 yoStringWidth / yoDrawGlyph / yoPrintUtf8 内,
 *  因此 widgets.cpp 等所有调用点无需修改即可支持汉字。
 ******************************************************************************/

#ifndef DSP_LCD

#include <Adafruit_GFX.h>
#include "../fonts/DejaVuSansBold16_HU.h"
#include "../fonts/DejaVuSansBold14_HU.h"
#include "../fonts/DejaVuSansBold12_HU.h"
#include "../fonts/DejaVuSans13_HU.h"
#include "../fonts/DejaVuSans11_HU.h"
#include "../fonts/DejaVuSans8_HU.h"
#include "../fonts/DejaVuSansBold8_HU.h"

/* 汉字字库与编码转换 (cn/ 子目录) */
#define YO_CN_ENABLE 1
#if YO_CN_ENABLE
  #include "cn_font.h"
  #include "cn/cn_gbkconv.h"
#endif

/* ── Font szerepkör leképzés ─────────────────────────────────────────────── */
inline const GFXfont* yoScrollFont(uint8_t textsize) {
  switch (textsize) {
    case 6:  return &DejaVuSansBold8_HU;
    case 5:  return &DejaVuSans11_HU;
    case 4:  return &DejaVuSansBold16_HU;   // állomásnév
    case 3:  return &DejaVuSansBold14_HU;
    case 2:  return &DejaVuSansBold12_HU;   // előadó  (Bold 10→12)
    case 1:  return &DejaVuSans13_HU;       // dalcím  (Sans 11→13)
    default: return &DejaVuSans8_HU;
  }
}

inline const GFXfont* yoTextFont(uint8_t /*textsize*/) {
  return &DejaVuSans8_HU;
}

#if YO_CN_ENABLE
/* ── GFXfont → 汉字字号档位反查 ──────────────────────────────────────────
 *  widgets.cpp 传进来的是 GFXfont*, 而汉字点阵按 textsize 档位选字号。
 *  这里按指针身份直接匹配 —— 全部在编译期确定, 开销为几次指针比较。
 *  返回 1/2/3 (telsize 档), 0 表示该字体没有对应汉字档 (按 1 档处理)。 */
inline uint8_t yoCnTextsizeFromFont(const GFXfont* f) {
  if (!f) return 0;
  /* ── 快路径: 指针身份 ───────────────────────────────────────────────
     ── 兜底: yAdvance ────────────────────────────────────────────────
     各 GFXfont 定义在头文件里且带 const, C++ 中 const 变量是内部链接,
     每个 include 它的 .cpp 会各生成一份私有副本。若本 inline 函数被链接器
     合并到另一个编译单元, 这里的 &DejaVuSans*_HU 就不是调用方传入的那份,
     指针比较会全部失配 —— 汉字就会一律回落到最小档, 表现就是"汉字偏小"。
     六个字体的 yAdvance 各不相同(13/18/19/22/23/26), 足以唯一区分档位,
     故用 pgm 读出的行高做最终判定, 与实例地址无关。 */
  if (f == &DejaVuSansBold16_HU) return 4;
  if (f == &DejaVuSansBold14_HU) return 3;
  if (f == &DejaVuSansBold12_HU) return 2;   /* 曲目名/列表主用档 */
  if (f == &DejaVuSans13_HU)     return 1;
  if (f == &DejaVuSans11_HU)     return 5;
  if (f == &DejaVuSans8_HU)      return 6;
  if (f == &DejaVuSansBold8_HU)  return 6;

  uint8_t ya = pgm_read_byte(&f->yAdvance);
  if (ya >= 25) return 4;   /* DejaVuSansBold16_HU */
  if (ya == 23) return 3;   /* DejaVuSansBold14_HU */
  if (ya == 22) return 1;   /* DejaVuSans13_HU     */
  if (ya == 19) return 2;   /* DejaVuSansBold12_HU */
  if (ya == 18) return 5;   /* DejaVuSans11_HU     */
  if (ya == 13) return 6;   /* Sans8 / Bold8       */
  return 0;
}
#endif

/* ── Segédfüggvények ─────────────────────────────────────────────────────── */
inline uint16_t yoFontHeight(const GFXfont* f) {
  if (!f) return 8;
  return pgm_read_byte(&f->yAdvance);
}

inline int16_t yoBaselineOffset(const GFXfont* f) {
  if (!f) return 0;
  uint8_t yAdv = pgm_read_byte(&f->yAdvance);
  return (int16_t)(yAdv - yAdv / 5);
}

inline uint8_t yoGlyphWidth(const GFXfont* f, uint16_t cp) {
  if (!f) return 6;
  uint16_t first = pgm_read_word(&f->first);
  uint16_t last  = pgm_read_word(&f->last);
  if (cp < first || cp > last) return 0;
  const GFXglyph* g = (const GFXglyph*) pgm_read_ptr(&f->glyph);
  return pgm_read_byte(&(g[cp - first].xAdvance));
}

inline uint16_t yoStringWidth(const GFXfont* f, const char* str) {
  if (!f || !str) return strlen(str) * 6;
#if YO_CN_ENABLE
  {
    /* 含汉字时: 按 glyph 的 yAdvance 反推当前字号档位, 取对应点阵格宽 */
    uint8_t ts = yoCnTextsizeFromFont(f);
    if (!ts) return cnStringWidth(f, 1, 1, str);
    return cnStringWidth(f, ts, 1, str);
  }
#else
  uint16_t w = 0;
  const uint8_t* p = (const uint8_t*)str;
  while (*p) {
    uint32_t cp;
    if      (*p < 0x80)            { cp = *p++; }
    else if ((*p & 0xE0) == 0xC0) { cp = (*p++ & 0x1F) << 6;  if (*p) cp |= (*p++ & 0x3F); }
    else if ((*p & 0xF0) == 0xE0) { cp = (*p++ & 0x0F) << 12; if (*p) cp |= (*p++ & 0x3F) << 6; if (*p) cp |= (*p++ & 0x3F); }
    else                           { cp = *p++; }
    w += yoGlyphWidth(f, (uint16_t)cp);
  }
  return w;
#endif
}

inline void yoApplyFont(Adafruit_GFX& gfx, const GFXfont* f) {
  gfx.setFont(f);
  gfx.setTextSize(1);
}

/* ── Saját glyph renderer – megkerüli a drawChar uint8_t korlátját ──────────
 *
 *  Az Adafruit_GFX drawChar(x, y, unsigned char c, ...) csak uint8_t
 *  karakterkódot fogad – az ő (U+0151=337) és ű (U+0171=369) csonkolódna.
 *  Ez a függvény közvetlenül olvassa a GFXfont bitmap adatát és drawPixel-lel
 *  rajzolja ki, pontosan ahogy a drawChar tenné – de uint16_t cp-vel.
 * ───────────────────────────────────────────────────────────────────────────  */
inline void yoDrawGlyph(Adafruit_GFX& gfx, const GFXfont* f,
                        uint16_t cp, int16_t x, int16_t y,
                        uint16_t fg, uint16_t bg) {
  if (!f) return;

#if YO_CN_ENABLE
  /* ── 汉字点阵分流 ────────────────────────────────────────────────────────
   *  判据: 当前英文字体没有这个字形 (cp > font->last) 才走点阵。
   *  不能写成 cp >= 0x80 —— DejaVu*_HU 覆盖 U+0020..U+017E, 里面的
   *  ° · é ü 等 Latin-1 符号本该由英文字体绘制, 塞进 20x21 汉字格会变成:
   *    · 查不到该码点 (字库存的是 U+30FB) → 空心方框
   *    ° 被画成小撇, 格子大字形小且偏高
   *  字库按 baseline 对齐生成: 格内第 (h-1-3) 行是基线, 最后 3 行留给中文
   *  框形字 (国/日/皿) 低于基线的 3px 下沉量。
   *  绘制时把那行贴到 GFX 基线上 → top = y - (cf.h - 4)。 */
  const uint16_t cnLast  = pgm_read_word(&f->last);
  if (cp >= 0x80 && cp > cnLast) {
    /* 按 GFXfont 的实际行高选档, 不能用 textsize 数字:
       列表 playlistConf 是 textsize=1 (Sans13, 行高 22), 但它比 textsize=2 的
       Bold12(行高 19) 还大, 按数字分档会把列表汉字误判成最小档 (表现为"列表
       汉字只有英文的 2/3")。 */
    CnFace cf = cnFaceForFont(f);
    int16_t top = y - (int16_t)(cf.h - 4);
    uint16_t adv = cnDrawGlyph(gfx, cf, cp, x, top, fg, bg);
    gfx.setCursor(x + adv, y);
    return;
  }
#endif

  uint16_t first = pgm_read_word(&f->first);
  uint16_t last  = pgm_read_word(&f->last);
  if (cp < first || cp > last) return;

  const GFXglyph* glyphs = (const GFXglyph*) pgm_read_ptr(&f->glyph);
  const GFXglyph* glyph  = &glyphs[cp - first];
  const uint8_t*  bitmap = (const uint8_t*)  pgm_read_ptr(&f->bitmap);

  uint16_t bo  = pgm_read_word(&glyph->bitmapOffset);
  uint8_t  w   = pgm_read_byte(&glyph->width);
  uint8_t  h   = pgm_read_byte(&glyph->height);
  uint8_t  adv = pgm_read_byte(&glyph->xAdvance);
  int8_t   xo  = pgm_read_byte(&glyph->xOffset);
  int8_t   yo  = pgm_read_byte(&glyph->yOffset);

  if (w == 0 || h == 0) {
    gfx.setCursor(x + adv, y);
    return;
  }

  // Háttér törlése (drawChar bg-kezelése alapján)
  // (opcionális, a psFrameBuffer fillRect már kitörölte)

  // Bitmap kirajzolás – folyamatos bit stream olvasás
  uint8_t  bits = 0, bit = 0;
  uint16_t b    = bo;
  for (uint8_t yy = 0; yy < h; yy++) {
    for (uint8_t xx = 0; xx < w; xx++) {
      if (!(bit++ & 7)) bits = pgm_read_byte(&bitmap[b++]);
      if (bits & 0x80)  gfx.drawPixel(x + xo + xx, y + yo + yy, fg);
      else if (bg != fg) gfx.drawPixel(x + xo + xx, y + yo + yy, bg);
      bits <<= 1;
    }
  }
  gfx.setCursor(x + adv, y);
}

/* ── UTF-8 nagybetűsítés (Latin + Latin Extended-A) ─────────────────────────
 *  A toupper() csak ASCII-ra működik. Ez a függvény UTF-8 streamet dekódol
 *  és a Latin/Latin Extended-A karaktereket nagybetűre konvertálja.
 *  Lefedi: á→Á, é→É, ő→Ő, ű→Ű, ö→Ö stb.
 * ───────────────────────────────────────────────────────────────────────────  */
inline uint32_t yoToUpperCP(uint32_t cp) {
  if (cp >= 'a' && cp <= 'z') return cp - 32;
  if (cp >= 0x00E0 && cp <= 0x00FE && cp != 0x00F7) return cp - 32;
  if (cp >= 0x0101 && cp <= 0x017E && (cp & 1)) return cp - 1;
  return cp;
}

inline void yoUtf8ToUpper(char* dst, const char* src, size_t maxlen) {
  const uint8_t* p = (const uint8_t*)src;
  size_t out = 0;
  while (*p && out < maxlen - 1) {
    uint32_t cp; uint8_t bytes;
    if      (*p < 0x80)            { cp = *p; bytes = 1; }
    else if ((*p & 0xE0) == 0xC0) { cp = (*p & 0x1F) << 6  | (*(p+1) & 0x3F); bytes = 2; }
    else if ((*p & 0xF0) == 0xE0) { cp = (*p & 0x0F) << 12 | (*(p+1) & 0x3F) << 6 | (*(p+2) & 0x3F); bytes = 3; }
    else                           { cp = *p; bytes = 1; }
    cp = yoToUpperCP(cp);
    if      (cp < 0x80)  { if (out+1 >= maxlen) break; dst[out++] = (char)cp; }
    else if (cp < 0x800) { if (out+2 >= maxlen) break; dst[out++] = (char)(0xC0|(cp>>6)); dst[out++] = (char)(0x80|(cp&0x3F)); }
    else                 { if (out+3 >= maxlen) break; dst[out++] = (char)(0xE0|(cp>>12)); dst[out++] = (char)(0x80|((cp>>6)&0x3F)); dst[out++] = (char)(0x80|(cp&0x3F)); }
    p += bytes;
  }
  dst[out] = '\0';
}

/* ── UTF-8 string nyomtatása – saját glyph rendererrel ──────────────────── */
inline void yoPrintUtf8(Adafruit_GFX& gfx, const char* str,
                        uint16_t fgcolor, uint16_t bgcolor,
                        const GFXfont* f) {
  if (!str || !f) return;
  int16_t x = gfx.getCursorX();
  int16_t y = gfx.getCursorY();
  const uint8_t* p = (const uint8_t*)str;
  while (*p) {
    uint32_t cp;
#if YO_CN_ENABLE
    uint8_t n = cnUtf8Next(p, &cp);
    if (!n) break;
    p += n;
    if (cp > 0xFFFF) continue;          /* 字库只到 BMP, 超出部分跳过 */
#else
    if      (*p < 0x80)            { cp = *p++; }
    else if ((*p & 0xE0) == 0xC0) { cp = (*p++ & 0x1F) << 6;  if (*p) cp |= (*p++ & 0x3F); }
    else if ((*p & 0xF0) == 0xE0) { cp = (*p++ & 0x0F) << 12; if (*p) cp |= (*p++ & 0x3F) << 6; if (*p) cp |= (*p++ & 0x3F); }
    else                           { cp = *p++; }
#endif
    if (cp >= 0x20) {
      yoDrawGlyph(gfx, f, (uint16_t)cp, x, y, fgcolor, bgcolor);
      x = gfx.getCursorX();  // yoDrawGlyph frissíti a cursort
    }
  }
}

#endif  // !DSP_LCD
#endif  // yo_freefonts_h