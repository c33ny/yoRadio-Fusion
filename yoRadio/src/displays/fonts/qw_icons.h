#ifndef QW_ICONS_H
#define QW_ICONS_H

#include <stdint.h>

/* 和风天气彩色图标：调色板 + RLE，64x64。
   数据源自 CYD35_WeatherPanel 的 tools/gen_qweather_icons.py，
   素材为和风官方 QWeather Icons（MIT / CC BY 4.0）。
   调色板索引 0 恒为透明；rle 为 {count, index} 段流。 */

#define WX_ICON_W 64
#define WX_ICON_H 64

typedef struct {
    const uint16_t *pal;
    uint16_t pal_len;
    const uint8_t *rle;
    uint16_t rle_len;
} wx_icon_dsc_t;

#ifdef __cplusplus
extern "C" {
#endif

extern const wx_icon_dsc_t wx_icons[];
extern const uint16_t wx_codes[];    /* 与 wx_icons[] 一一对应，升序 */
extern const uint8_t wx_icons_count;

#ifdef __cplusplus
}
#endif

#endif
