/* A name a player types or a shared code, a file or a chat carries, as text only, cleaned where it comes in: '<' and
 * '>' start and end the game's message tags ("<wait 9999>" would run wherever the name is shown, a '<' never closed
 * be read past the name's end) and '{' and '}' Paper Cut's button pictures', so each is a round bracket; control
 * letters are spaces; a UTF-8 letter cut in half by the name's length is left out. */
#ifndef PORT_NAME_CLEAN_H
#define PORT_NAME_CLEAN_H

#include <stddef.h>

static inline void portNameClean(char* name) {
    size_t n = 0, lead, need;
    for (; name[n] != '\0'; n++) {
        const unsigned char c = (unsigned char)name[n];
        if (c == '<' || c == '{') {
            name[n] = '(';
        } else if (c == '>' || c == '}') {
            name[n] = ')';
        } else if (c < 0x20 || c == 0x7F) {
            name[n] = ' ';
        }
    }
    for (lead = n; lead > 0 && n - lead < 3 && ((unsigned char)name[lead - 1] & 0xC0) == 0x80; lead--) {
    }
    if (lead > 0 && (unsigned char)name[lead - 1] >= 0xC0) {
        const unsigned char c = (unsigned char)name[lead - 1];
        need = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
        if (n - lead < need) {
            name[lead - 1] = '\0';
        }
    }
}

#endif
