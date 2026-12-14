#pragma once
#include <stdint.h>
#include <stddef.h>

/* 和风天气强制返回 gzip 编码（实测：即使请求不带 Accept-Encoding，
   响应仍带 Content-Encoding: gzip），因此必须自行解压。

   解压结果不写结尾 '\0'，调用方需在 dst 预留 1 字节自行补零。
   容量不足或数据损坏返回 false。 */
bool gzUnwrap(const uint8_t *src, size_t srcLen,
              uint8_t *dst, size_t dstCap, size_t *outLen);
