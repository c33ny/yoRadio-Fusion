/* 汉字档位覆盖开关的唯一定义
 * 声明在 cn_font.h (extern uint8_t cnSizeOverride), 这里给实体。
 * 单独放在 .cpp 里而不是头文件, 避免每个 include 的编译单元各存一份,
 * 否则多个副本会导致"有的地方生效、有的地方不生效"。
 */
#include "../cn_font.h"

uint8_t cnSizeOverride = 0;
