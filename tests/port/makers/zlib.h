/* zlib for the makers' test: the bytes as they are (a level's code is checked by its own sum either way) */
#pragma once
#include <cstring>
typedef unsigned long uLong, uLongf;
typedef unsigned char Bytef;
#define Z_OK 0
inline uLong compressBound(uLong n) { return n; }
inline int compress2(Bytef* out, uLongf* outLen, const Bytef* in, uLong n, int) {
  if (*outLen < n) return -5;
  std::memcpy(out, in, n);
  *outLen = n;
  return Z_OK;
}
inline int uncompress(Bytef* out, uLongf* outLen, const Bytef* in, uLong n) {
  return compress2(out, outLen, in, n, 0);
}
