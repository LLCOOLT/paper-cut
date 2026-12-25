#ifndef PORT_REMAKE_TEXT_LANG_H
#define PORT_REMAKE_TEXT_LANG_H

/* Language > Text from the remake (GitHub #73): reads game messages from the player's own linked Switch remake
 * (port/include/port/remake_text.h) in the game's current text language. Off by default; greyed until a remake is
 * linked. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_REMAKE_TEXT_LANG_KEY "remake_text_lang"

/* 1 when Text from the remake is enabled, linked and ready; 0 otherwise (clearing any cached tags). */
int portRemakeTextLangActive(void);

/* msgdrv.c msgSearch: when enabled and the remake is linked, looks up tag in the remake's MSBT files (caching
 * hits in portModsSetMessage and misses in memory) and returns the game-encoded string, or NULL to keep the disc's.
 * original: the disc's text for the tag (NULL none). The remake's text takes its window's markup from it: the window
 * kind its start names (<system>, <small>, a continued text's <p>...) and how it ends (<k>, the <o> a question before
 * a choice stays open with, none); a choice's own text (<select>) is never replaced (GitHub #139). */
const char* portRemakeTextLangMsg(const char* tag, const char* langDir, int lang, const char* original);

/* The remake's text for label in lang (the game's language numbers: remake_text.h) as UTF-8, whatever Text from the
 * remake is set to: for the few things Remake rules take from it on their own (the places' names). 0 when the remake
 * is not linked and ready, has no folder for lang or no such label; else the text's length (out holds it, whole). */
int portRemakePlaceText(const char* label, int lang, char* out, size_t outSize);

/* A partner's hint (port/partner_hints.h) as a talk's text in the game's language and encoding, its button pictures and
 * pages with it, whatever Text from the remake is set to: 1, else 0 (out not to be used) */
int portRemakeTextHint(const char* label, const char* langDir, int lang, char* out, unsigned size);

#ifdef __cplusplus
}
#endif

#endif
