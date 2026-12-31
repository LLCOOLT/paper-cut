#ifndef PORT_KANA_KEY_H
#define PORT_KANA_KEY_H

#include <stddef.h>

/* What the Japanese game sorts a badge by name with (src/mario/mario_pouch.c): its id, which is its name in kana.
 * Paper Cut's own badges have an id in letters, before every kana: theirs is the name shown (Shift-JIS), its hiragana
 * as katakana, as the ids are written. out: room for it. */
static inline const char* portKanaKey(const char* id, const char* shown, char* out, size_t size) {
    size_t n = 0;
    if (id == NULL || (unsigned char)id[0] >= 0x80 || shown == NULL || size < 3) {
        return id != NULL ? id : "";
    }
    while (*shown != '\0' && n + 2 < size) {
        const unsigned lead = (unsigned char)shown[0], trail = (unsigned char)shown[1];
        unsigned c = lead << 8 | trail;
        if (!((lead >= 0x81 && lead <= 0x9F) || (lead >= 0xE0 && lead <= 0xFC)) || trail == 0) {
            out[n++] = *shown++;
            continue;
        }
        if (c >= 0x829F && c <= 0x82F1) {
            c += c < 0x82DE ? 0xA1 : 0xA2; /* (as pouchHiraToKata) */
        }
        out[n++] = (char)(c >> 8);
        out[n++] = (char)c;
        shown += 2;
    }
    out[n] = '\0';
    return out;
}

#endif
