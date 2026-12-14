// 문자열을 정해진 버퍼에 넣되, 넘치면 UTF-8 글자 경계에서 자른다.
// snprintf("%s") 는 바이트 단위로 잘라 한글(3바이트)이 중간에서 끊기면 깨진 글자가 그려진다.
#ifndef STRUTIL_H
#define STRUTIL_H
#include <stddef.h>
#include <string.h>

static inline void str_put(char *dst, size_t n, const char *src) {
    if (n == 0) return;
    size_t i = 0;
    while (src[i] && i + 1 < n) i++;
    if (src[i]) while (i > 0 && ((unsigned char)src[i] & 0xC0) == 0x80) i--;   // 잘린 글자의 앞부분까지 버림
    memmove(dst, src, i);
    dst[i] = 0;
}
#endif
