/* The game's messages as printf formats and as plain text, safely (port/src/common/msg_format_pc.c).
 *
 * The game fills many messages in with sprintf (msgSearch's text is the format) and gives others, names too, to
 * winFontSet, whose text is a format as well. On the disc each has the conversions its call has arguments for. A
 * message can also come from somebody else: a mod, a language pack, a patched disc, a badge code's name. So:
 *
 *   MSG_SPRINTF(buf, msg, ...)  sprintf with a message as the format: a conversion that doesn't fit the call's next
 *                               argument stays as letters, and the result stays in buf (an array's own size)
 *   MSG_SPRINTF_N(buf, size, msg, ...)  the same, for a buffer that is a pointer
 *   MSG_PLAIN(msg)              a message or a name with nothing to fill in, as winFontSet's format and argument
 *   MSG_TEXT(buf)               a text already filled in, the same way
 *   MSG_COPY(buf, msg)          strcpy of a message into an array, as much of it as there is room for
 *   MSG_COPY_N(buf, size, msg)  the same, for a buffer that is a pointer or needs room left
 *   MSG_ADD(buf, size, msg)     strcat, the same way (size: the whole buffer's)
 *
 * driver/msgdrv.h has them as the plain calls for the matching build. */
#ifndef PORT_MSG_FORMAT_H
#define PORT_MSG_FORMAT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* kinds: a letter for each argument: 's' a text, 'f' a float, 'i' a number, 'w' a number as wide as a pointer (a
 * script's word: either). size: buf's, (size_t)-1 unknown. The length written. */
int portMsgPrintf(char* buf, size_t size, const char* kinds, const char* fmt, ...);
/* the format as portMsgPrintf uses it for these kinds, into out (tests) */
void portMsgFit(char* out, size_t size, const char* kinds, const char* fmt);
/* msg as it reads with nothing to fill in ("%%" is one '%'): msg itself, or a copy good for the next 32 calls */
const char* portMsgPlain(const char* msg);
/* msg into buf (size bytes), after what it holds (add) or in its place, cut to the room, never in a letter's middle */
void portMsgAdd(char* buf, size_t size, int add, const char* msg);

#ifdef __cplusplus
}
#endif

#define PORT_MSG_KIND(x)                                                                                              \
    (char)_Generic((x), char*: 's', const char*: 's', float: 'f', double: 'f', default: sizeof(x) == 8 ? 'w' : 'i')
#define PORT_MSG_K0() 0
#define PORT_MSG_K1(a) PORT_MSG_KIND(a), 0
#define PORT_MSG_K2(a, ...) PORT_MSG_KIND(a), PORT_MSG_K1(__VA_ARGS__)
#define PORT_MSG_K3(a, ...) PORT_MSG_KIND(a), PORT_MSG_K2(__VA_ARGS__)
#define PORT_MSG_K4(a, ...) PORT_MSG_KIND(a), PORT_MSG_K3(__VA_ARGS__)
#define PORT_MSG_K5(a, ...) PORT_MSG_KIND(a), PORT_MSG_K4(__VA_ARGS__)
#define PORT_MSG_K6(a, ...) PORT_MSG_KIND(a), PORT_MSG_K5(__VA_ARGS__)
#define PORT_MSG_K7(a, ...) PORT_MSG_KIND(a), PORT_MSG_K6(__VA_ARGS__)
#define PORT_MSG_K8(a, ...) PORT_MSG_KIND(a), PORT_MSG_K7(__VA_ARGS__)
#define PORT_MSG_PICK(a, b, c, d, e, f, g, h, i, n, ...) n
#define PORT_MSG_KINDS(...)                                                                                           \
    PORT_MSG_PICK(0, ##__VA_ARGS__, PORT_MSG_K8, PORT_MSG_K7, PORT_MSG_K6, PORT_MSG_K5, PORT_MSG_K4, PORT_MSG_K3,     \
                  PORT_MSG_K2, PORT_MSG_K1, PORT_MSG_K0)(__VA_ARGS__)

#define MSG_SPRINTF_N(buf, size, fmt, ...)                                                                            \
    portMsgPrintf(buf, size, (const char[]){PORT_MSG_KINDS(__VA_ARGS__)}, fmt, ##__VA_ARGS__)
#define MSG_SPRINTF(buf, fmt, ...) MSG_SPRINTF_N(buf, __builtin_object_size(buf, 1), fmt, ##__VA_ARGS__)
#define MSG_PLAIN(msg) "%s", portMsgPlain(msg)
#define MSG_TEXT(msg) "%s", msg
#define MSG_COPY(buf, msg) portMsgAdd(buf, sizeof(buf), 0, msg)
#define MSG_COPY_N(buf, size, msg) portMsgAdd(buf, size, 0, msg)
#define MSG_ADD(buf, size, msg) portMsgAdd(buf, size, 1, msg)

#endif
