/*******************************************************************************
 *  utf8Cn.cpp  —  简体中文的 utf8To / strlen_utf8
 *
 *  为什么必须单独写一份：
 *    其他语言的 utf8XX.cpp 都是把 UTF-8 的 Latin-1 / 拉丁扩展 / 西里尔字节
 *    **转成 LCD 的单字节码**（0x80..0x9F 那套私有映射），或者做音译。
 *    中文不能这么干 —— 汉字点阵字库是按 UTF-8 解码后的 Unicode 码点索引的，
 *    一旦被逐字节改写，码点就对不上，屏幕上全是方框。
 *
 *  所以这里只做两件事：
 *    1. 原样复制（strlcpy 截断保护）；
 *    2. 需要大写时**只对 ASCII 字节**做 toupper，>=0x80 的字节一律跳过。
 *       这一点很关键：toupper() 作用在多字节序列的高位字节上会破坏编码。
 ******************************************************************************/
#include "Arduino.h"
#include "../../core/options.h"
#if L10N_LANGUAGE == LANG_CN
#include "../dspcore.h"
#include "utf8To.h"

size_t strlen_utf8(const char* s) {
  size_t count = 0;
  while (*s) {
    count++;
    if ((*s & 0xF0) == 0xF0)      s += 4;   // 4 字节（emoji / 扩展区）
    else if ((*s & 0xE0) == 0xE0) s += 3;   // 3 字节（汉字、全角标点）
    else if ((*s & 0xC0) == 0xC0) s += 2;   // 2 字节（Latin-1、° · 等）
    else                          s += 1;   // ASCII
  }
  return count;
}

char* utf8To(const char* str, bool uppercase) {
  static char out[BUFLEN];
  strlcpy(out, str, BUFLEN);

  if (uppercase) {
    for (char* p = out; *p; ++p) {
      uint8_t b = (uint8_t)*p;
      if (b < 0x80) *p = (char)toupper(b);
      /* b >= 0x80: 属于多字节序列的组成字节, 原样保留 */
    }
  }
  return out;
}

#endif  // L10N_LANGUAGE == LANG_CN
