#ifndef PORT_SHOWN_TEXT_H
#define PORT_SHOWN_TEXT_H

/* The language and the names of the text on the screen, where that is not what the release's own language number
 * says: the US release with the European disc's text (port/include/port/text_language.h), a player's own translation,
 * a mod's text pack or the remake's text (port/src/common/shown_text_pc.c). */

#ifdef __cplusplus
extern "C" {
#endif

/* The language of the game's messages, in gp->language's numbers (0 Japanese, 1 English, 2 German, 3 French,
 * 4 Spanish, 5 Italian, 6 English): gp->language, but the European text's where the US release shows that.
 * text: a message about to be filled in, or NULL: one with an English article marker (<AN>, <AN_ITEM>) is English
 * whatever the language (a line the European text lacks). */
int portShownLanguage(const char* text);

/* Is typed (the name-entry screen's) the answer the story asks for? own: the release's; shown: the same word as the
 * text on the screen has it. Either is right, so that whoever read it in one language can still answer after the
 * other was picked; on a plain disc both are the same word. only (or NULL): the one answer a text pack gives. */
int portTypedAnswerIs(const char* typed, const char* own, const char* shown, const char* only);

/* The game's own text for a message, whatever stands over it (a mod's, a text pack's, the remake's), or NULL
 * (src/driver/msgdrv.c). */
const char* portMsgGameText(const char* tag);

#ifdef __cplusplus
}
#endif

#endif
