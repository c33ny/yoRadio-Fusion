#ifndef dsp_full_loc
#define dsp_full_loc

/*******************************************************************************
 *  displayL10n_cn.h  —  简体中文 locale
 *
 *  由 displayL10n_en.h fork 而来。除中文文案外，en 版里已经修好的两处缺陷
 *  也一并带了过来，不要退回去：
 *
 *   1. 天气长串里的 \011 是**八进制转义的 TAB(0x09)**，不是度数符号。
 *      en 版原文是 "... feels like: %.1f\011C ..."，
 *      渲染时 TAB 被跳过 → 第二个温度显示成 "5.7C"，缺 ° 且留一块空隙。
 *      本文件直接写 UTF-8 的 ° (U+00B0=0xC2 0xB0)。
 *      注意：° 的码点 0xB0 小于英文字体的 last(0x17E)，会走 DejaVu 的
 *      5x5 小字形，不再用 20x21 的汉字格子画，位置和大小都正常。
 *
 *   2. 分隔符不用 · (U+00B7)。中文语境下用全角逗号「，」更自然，
 *      顺带彻底绕开 DejaVu 6px 小圆点与汉字格子的基线差异。
 *
 *  字库约束：文案中的每个汉字都已对照 GB2312 7444 字集合逐字校验，
 *  无缺字（缺字会画成空心方框）。
 ******************************************************************************/

#include <pgmspace.h>
#include "../src/core/config.h"
#include "../myoptions.h"

const char mon[] PROGMEM = "一";
const char tue[] PROGMEM = "二";
const char wed[] PROGMEM = "三";
const char thu[] PROGMEM = "四";
const char fri[] PROGMEM = "五";
const char sat[] PROGMEM = "六";
const char sun[] PROGMEM = "日";

const char monf[] PROGMEM = "星期一";
const char tuef[] PROGMEM = "星期二";
const char wedf[] PROGMEM = "星期三";
const char thuf[] PROGMEM = "星期四";
const char frif[] PROGMEM = "星期五";
const char satf[] PROGMEM = "星期六";
const char sunf[] PROGMEM = "星期日";

const char jan[] PROGMEM = "1月";
const char feb[] PROGMEM = "2月";
const char mar[] PROGMEM = "3月";
const char apr[] PROGMEM = "4月";
const char may[] PROGMEM = "5月";
const char jun[] PROGMEM = "6月";
const char jul[] PROGMEM = "7月";
const char aug[] PROGMEM = "8月";
const char sep[] PROGMEM = "9月";
const char octt[] PROGMEM = "10月";
const char nov[] PROGMEM = "11月";
const char decc[] PROGMEM = "12月";

// ============================================================
// 风向 – 短（16 方位，中文气象惯例：北北东 = NNE）
// ============================================================
const char wn_N_s[]      PROGMEM = "北";
const char wn_NNE_s[]    PROGMEM = "北北东";
const char wn_NE_s[]     PROGMEM = "东北";
const char wn_ENE_s[]    PROGMEM = "东北东";
const char wn_E_s[]      PROGMEM = "东";
const char wn_ESE_s[]    PROGMEM = "东南东";
const char wn_SE_s[]     PROGMEM = "东南";
const char wn_SSE_s[]    PROGMEM = "南南东";
const char wn_S_s[]      PROGMEM = "南";
const char wn_SSW_s[]    PROGMEM = "南南西";
const char wn_SW_s[]     PROGMEM = "西南";
const char wn_WSW_s[]    PROGMEM = "西南西";
const char wn_W_s[]      PROGMEM = "西";
const char wn_WNW_s[]    PROGMEM = "西北西";
const char wn_NW_s[]     PROGMEM = "西北";
const char wn_NNW_s[]    PROGMEM = "北北西";

const char *const wind_short[] PROGMEM = {
  wn_N_s, wn_NNE_s, wn_NE_s, wn_ENE_s,
  wn_E_s, wn_ESE_s, wn_SE_s, wn_SSE_s,
  wn_S_s, wn_SSW_s, wn_SW_s, wn_WSW_s,
  wn_W_s, wn_WNW_s, wn_NW_s, wn_NNW_s, wn_N_s
};

// ============================================================
// 风向 – 长（同一方位加「风」）
// ============================================================
const char wn_N_l[]   PROGMEM = "北风";
const char wn_NNE_l[] PROGMEM = "北北东风";
const char wn_NE_l[]  PROGMEM = "东北风";
const char wn_ENE_l[] PROGMEM = "东北东风";
const char wn_E_l[]   PROGMEM = "东风";
const char wn_ESE_l[] PROGMEM = "东南东风";
const char wn_SE_l[]  PROGMEM = "东南风";
const char wn_SSE_l[] PROGMEM = "南南东风";
const char wn_S_l[]   PROGMEM = "南风";
const char wn_SSW_l[] PROGMEM = "南南西风";
const char wn_SW_l[]  PROGMEM = "西南风";
const char wn_WSW_l[] PROGMEM = "西南西风";
const char wn_W_l[]   PROGMEM = "西风";
const char wn_WNW_l[] PROGMEM = "西北西风";
const char wn_NW_l[]  PROGMEM = "西北风";
const char wn_NNW_l[] PROGMEM = "北北西风";

const char *const wind_long[] PROGMEM = {
  wn_N_l, wn_NNE_l, wn_NE_l, wn_ENE_l,
  wn_E_l, wn_ESE_l, wn_SE_l, wn_SSE_l,
  wn_S_l, wn_SSW_l, wn_SW_l, wn_WSW_l,
  wn_W_l, wn_WNW_l, wn_NW_l, wn_NNW_l, wn_N_l
};

// ============================================================
// 风向表选择
// ============================================================
static inline const char *const *getWindTable() {
  return config.store.shortWeather ? wind_short : wind_long;
}

const char* const dow[]     PROGMEM = { sun, mon, tue, wed, thu, fri, sat };
const char* const dowf[]    PROGMEM = { sunf, monf, tuef, wedf, thuf, frif, satf };
const char* const mnths[]   PROGMEM = { jan, feb, mar, apr, may, jun, jul, aug, sep, octt, nov, decc };

const char    const_PlReady[]    PROGMEM = "[就绪]";
const char  const_PlStopped[]    PROGMEM = "[已停]";
const char  const_PlConnect[]    PROGMEM = "";
/* 无 ICY 元数据的电台：标题行占位，避免与第一行电台名重复 */
const char    const_PlOnAir[]    PROGMEM = "直播中";
/* 电池低于阈值时占用第二行标题，8 秒后恢复 */
const char   const_BattLow[]     PROGMEM = "电量低 请充电";
const char  const_DlgVolume[]    PROGMEM = "音量";
const char    const_DlgLost[]    PROGMEM = "* 已断线 *";
const char  const_DlgUpdate[]    PROGMEM = "* 更新中 *";
const char const_DlgNextion[]    PROGMEM = "* NEXTION *";
const char const_getWeather[]    PROGMEM = "";
const char  const_waitForSD[]    PROGMEM = "扫描SD卡";

const char        apNameTxt[]    PROGMEM = "热点名称";
const char        apPassTxt[]    PROGMEM = "密码";
const char       bootstrFmt[]    PROGMEM = "Trying to %s";
const char        apSettFmt[]    PROGMEM = "SETTINGS PAGE ON: HTTP://%s/";

#if (DSP_MODEL == DSP_ILI9341) || (DSP_MODEL == DSP_ST7735) || (DSP_MODEL == DSP_ST7789) || (DSP_MODEL == DSP_ST7789_76)

  #ifdef IMPERIALUNIT
  const char weatherFmtShort[] PROGMEM =
    "%.2f inHg，湿度 %d%%，%s%d级";
  #else
  const char weatherFmtShort[] PROGMEM =
    "%d hPa，湿度 %d%%，%s%d级";
  #endif

#elif (DSP_MODEL == DSP_ST7789_240) || (DSP_MODEL==DSP_GC9A01) || (DSP_MODEL==DSP_GC9A01A) || (DSP_MODEL==DSP_GC9A01_I80)

  #ifdef IMPERIALUNIT
  const char weatherFmtShort[] PROGMEM =
    "%.2f inHg，湿度 %d%%，%s%d级";
  #else
  const char weatherFmtShort[] PROGMEM =
    "%d hPa，湿度 %d%%，%s%d级";
  #endif

#else

  #ifdef IMPERIALUNIT
  const char weatherFmtShort[] PROGMEM =
    "%.2f inHg，湿度 %d%%，%s%d级";
  #else
  const char weatherFmtShort[] PROGMEM =
    "%d hPa，湿度 %d%%，%s%d级";
  #endif

#endif

/* 长天气串：中文用全角逗号分句，`%s` 是 OpenWeatherMap 的天气描述
   （weatherLang = "zh_cn"，返回「晴」「多云」「小雨」这类中文）。
   最坏情况（描述 10 字 + 三位数气压 + 四位风向北北西风）约 118 字节，
   weatherBuf 是 254 字节，安全。 */
#if EXT_WEATHER
  #ifdef IMPERIALUNIT
  const char weatherFmtLong[] PROGMEM =
    "现在天气实况：%s，%.1f°F，体感 %.1f°F，%.2f inHg，湿度 %d%%，%s%d级%s";
  #else
  const char weatherFmtLong[] PROGMEM =
    "现在天气实况：%s，%.1f°C，体感 %.1f°C，%d hPa，湿度 %d%%，%s%d级%s";
  #endif
#else
   #ifdef IMPERIALUNIT
  const char weatherFmtLong[] PROGMEM =
    "现在天气实况：%s，%.1f°F，%.2f inHg，湿度 %d%%，%s%d级%s";
  #else
  const char weatherFmtLong[] PROGMEM =
    "现在天气实况：%s，%.1f°C，%d hPa，湿度 %d%%，%s%d级%s";
  #endif
#endif

static inline const char* getWeatherFmt() {
  return config.store.shortWeather ? weatherFmtShort : weatherFmtLong;
}

#ifdef IMPERIALUNIT
const char     weatherUnits[]    PROGMEM = "imperial";   /* standard, metric, imperial */
#else
const char     weatherUnits[]    PROGMEM = "metric";   /* standard, metric, imperial */
#endif
/* zh_cn 让 OpenWeatherMap 直接返回中文描述，无需本地映射表。
   copyP 的目标缓冲是 char langBuf[8]，5 字符 + NUL 刚好够。 */
const char      weatherLang[]    PROGMEM = "zh_cn";    /* https://openweathermap.org/current#multi */

#endif
