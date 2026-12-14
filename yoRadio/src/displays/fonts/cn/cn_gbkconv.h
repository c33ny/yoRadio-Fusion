#pragma once
#ifndef cn_gbkconv_h
#define cn_gbkconv_h

/*******************************************************************************
 *  cn_gbkconv.h  –  网络串流字符编码自动识别与转换
 *
 *  问题:
 *      国内网络电台 (Icecast/Shoutcast) 的 StreamTitle 多数按 GBK 发送,
 *      国际电台按 UTF-8。yoRadio 原样把字节串丢给显示层, 于是 GBK 名称
 *      在 UTF-8 字库下必然查不到字 → 乱码或空框。
 *
 *  做法:
 *      cnDetectEncoding() 用合法性校验判断, cnConvToUtf8() 就地转换成 UTF-8。
 *      判据 (按可信度从高到低):
 *        1. 纯 ASCII                    → UTF8 (无需转换)
 *        2. 整体能按 UTF-8 严格解码     → UTF8
 *        3. 否则若能按 GBK 双字节解码   → GBK, 转换之
 *        4. 都不成立                     → 原样返回 (交由缺字占位处理)
 *
 *  输出缓冲由调用方提供, 不做 malloc。
 ******************************************************************************/

#include <Arduino.h>
#include "cnfont_data.h"
#include "gbkmap_data.h"

enum CnEncoding { CN_ENC_ASCII = 0, CN_ENC_UTF8, CN_ENC_GBK, CN_ENC_UNKNOWN };

/* ── 严格校验是否为合法 UTF-8 ───────────────────────────────────────────── */
inline bool cnIsValidUtf8(const uint8_t *p, size_t len) {
  size_t i = 0;
  while (i < len) {
    uint8_t c = p[i];
    if (c < 0x80) { i++; continue; }
    uint8_t n;
    uint32_t cp;
    if ((c & 0xE0) == 0xC0)      { n = 2; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { n = 3; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { n = 4; cp = c & 0x07; }
    else return false;                       /* 0x80..0xBF 或 0xF8+ 非法 */
    if (i + n > len) return false;
    for (uint8_t k = 1; k < n; k++) {
      if ((p[i + k] & 0xC0) != 0x80) return false;
      cp = (cp << 6) | (p[i + k] & 0x3F);
    }
    /* 拒绝过长编码与代理区 */
    if (n == 2 && cp < 0x80) return false;
    if (n == 3 && cp < 0x800) return false;
    if (n == 4 && cp < 0x10000) return false;
    if (cp >= 0xD800 && cp <= 0xDFFF) return false;
    if (cp > 0x10FFFF) return false;
    i += n;
  }
  return true;
}

/* ── 严格校验是否可整体按 GBK 解码 ─────────────────────────────────────── */
inline bool cnIsValidGbk(const uint8_t *p, size_t len) {
  size_t i = 0;
  bool hasWide = false;
  while (i < len) {
    uint8_t c = p[i];
    if (c < 0x80) { i++; continue; }
    if (i + 1 >= len) return false;               /* 尾部孤立首字节 */
    uint8_t c2 = p[i + 1];
    if (c < GBKMAP_HI0 || c > 0xFE) return false;
    if (c2 < GBKMAP_LO0 || c2 > 0xFE || c2 == 0x7F) return false;
    /* 索引用 uint32 计算, 避免 uint16 乘法溢出 */
    uint32_t idx = (uint32_t)(c - GBKMAP_HI0) * GBKMAP_WIDTH + (c2 - GBKMAP_LO0);
    if (idx >= (uint32_t)GBKMAP_SIZE) return false;
    if (pgm_read_word(&gbk_unicode_table[idx]) == 0) return false;
    hasWide = true;
    i += 2;
  }
  return hasWide;                                  /* 纯 ASCII 不算 GBK */
}

/* ── 识别 ──────────────────────────────────────────────────────────────── */
inline CnEncoding cnDetectEncoding(const char *s) {
  if (!s || !*s) return CN_ENC_ASCII;
  const uint8_t *p = (const uint8_t *)s;
  size_t len = strlen(s);
  bool ascii = true;
  for (size_t i = 0; i < len; i++) if (p[i] >= 0x80) { ascii = false; break; }
  if (ascii) return CN_ENC_ASCII;
  if (cnIsValidUtf8(p, len)) return CN_ENC_UTF8;
  if (cnIsValidGbk(p, len))  return CN_ENC_GBK;
  return CN_ENC_UNKNOWN;
}

/* ── 码点 → UTF-8 字节写入 dst, 返回写入长度 ───────────────────────────── */
inline uint8_t cnPutUtf8(char *dst, uint32_t cp) {
  if (cp < 0x80)    { dst[0] = (char)cp; return 1; }
  if (cp < 0x800)   { dst[0] = (char)(0xC0 | (cp >> 6));
                      dst[1] = (char)(0x80 | (cp & 0x3F)); return 2; }
  if (cp < 0x10000) { dst[0] = (char)(0xE0 | (cp >> 12));
                      dst[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
                      dst[2] = (char)(0x80 | (cp & 0x3F)); return 3; }
  dst[0] = (char)(0xF0 | (cp >> 18));
  dst[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
  dst[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
  dst[3] = (char)(0x80 | (cp & 0x3F));
  return 4;
}

/* ── GBK → UTF-8 (就地写入 out) ────────────────────────────────────────────
 *  out 需 >= in 长度 * 1.5 + 1 (GBK 双字节变 UTF-8 三字节)
 *  返回写入的字节数 (不含结尾 0) */
inline size_t cnGbkToUtf8(const char *in, char *out, size_t outSize) {
  if (!in || !out || outSize < 2) return 0;
  const uint8_t *p = (const uint8_t *)in;
  size_t o = 0;
  while (*p && o + 5 < outSize) {
    if (*p < 0x80) { out[o++] = (char)*p++; continue; }
    if (!p[1]) break;
    uint8_t c1 = *p, c2 = p[1];
    /* 先校验字节范围, 非法组合直接跳过, 不触碰映射表 */
    if (c1 < GBKMAP_HI0 || c1 > 0xFE || c2 < GBKMAP_LO0 || c2 > 0xFE || c2 == 0x7F) {
      out[o++] = '?';
      p++;
      continue;
    }
    uint32_t idx = (uint32_t)(c1 - GBKMAP_HI0) * GBKMAP_WIDTH + (c2 - GBKMAP_LO0);
    uint16_t cp = (idx < (uint32_t)GBKMAP_SIZE) ? pgm_read_word(&gbk_unicode_table[idx]) : 0;
    p += 2;
    if (cp == 0) { out[o++] = '?'; continue; }
    o += cnPutUtf8(&out[o], cp);
  }
  out[o] = '\0';
  return o;
}

/* ── 自动识别并转成 UTF-8 ────────────────────────────────────────────────
 *  out 与 in 长度相同时: ASCII/UTF-8 只做 strlcpy, 不额外膨胀 */
inline CnEncoding cnConvToUtf8(const char *in, char *out, size_t outSize) {
  CnEncoding e = cnDetectEncoding(in);
  switch (e) {
    case CN_ENC_GBK:
      cnGbkToUtf8(in, out, outSize);
      break;
    case CN_ENC_ASCII:
    case CN_ENC_UTF8:
    case CN_ENC_UNKNOWN:
    default:
      strlcpy(out, in ? in : "", outSize);
      break;
  }
  return e;
}

#endif  /* cn_gbkconv_h */
