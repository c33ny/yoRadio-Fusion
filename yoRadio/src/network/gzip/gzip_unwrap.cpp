#include "gzip_unwrap.h"
#include "tinf.h"

bool gzUnwrap(const uint8_t *src, size_t srcLen,
              uint8_t *dst, size_t dstCap, size_t *outLen) {
  if (!src || !dst || !outLen || srcLen == 0 || dstCap < 2) return false;

  unsigned int dlen = (unsigned int)(dstCap - 1);  // 留 1 字节给 '\0'
  int res = tinf_gzip_uncompress(dst, &dlen, src, (unsigned int)srcLen);
  if (res != TINF_OK) return false;

  *outLen = (size_t)dlen;
  return true;
}
