#ifndef PORT_PM64_TEXT_H
#define PORT_PM64_TEXT_H

/* The Paper Mario 64 partners' battle and menu words (port/src/common/pm64_text_pc.c): each move's name and
 * explanation, and what the Party tab and the battle's Change Partner list say of each partner; and Paper Mario 64's
 * badges' and foods' names and descriptions (portPm64ItemWords).
 *
 * The linked ROM's own words where it has the game's text language (portPm64TextLanguage: a US ROM is English only,
 * so on the European release in Spanish it has none; a Japanese or an iQue ROM's letters aren't in the US and
 * European releases' font). Else Paper Cut's own words, translated as its other texts are
 * (port/assets/lang/<code>/pm64-moves-071.txt): never the words of the TTYD partner in whose place they stand, which
 * tell of another move.
 *
 * p: the partner (PM64_PARTNER_*, 1..8); move: 0..3, PM64's order. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    PM64_WORDS_HOST = 0, /* the host's own: only Goombario's Tattle, on Goombella's Tattle (one move, one name) */
    PM64_WORDS_ROM = 1,
    PM64_WORDS_OWN = 2,
};

/* whose words move `move` of partner p has now (PM64_WORDS_*); cheap: asked each frame for every move */
int portPm64MoveWords(int p, int move);
/* its name and explanation for portModsSetMessage (UTF-8, or a Japanese ROM's Shift-JIS); returns as above, both
 * empty at PM64_WORDS_HOST. Either may be NULL. */
int portPm64MoveWordsText(int p, int move, char* name, size_t nameSize, char* desc, size_t descSize);
/* its name in the game's encoding, as a menu prints it; "" at PM64_WORDS_HOST */
void portPm64MoveNameShown(int p, int move, char* out, size_t size);
/* what partner p is and does in the field, one text without the game's line breaks (a Japanese one keeps its own);
 * its first sentence stands alone (the Change Partner list's two lines). {X}: the partner button. PM64_WORDS_ROM or
 * _OWN, 0 no such partner. */
int portPm64PartnerWords(int p, char* out, size_t size);
/* A Paper Mario 64 item's (a badge's, a food's) name and description by the same rule: messages nameMsg and descMsg of
 * the ROM (0 none), else ours translated: english (never "" here) and own ("" with own NULL). For portModsSetMessage as
 * above. A name of ours in German, French or Spanish begins with the disc's own gender mark for its articles ("<F>"),
 * and a ROM's name that is the same word gets it too. Whose the name is: PM64_WORDS_ROM or _OWN. What is saved, sent or
 * matched (records, the randomizer, Archipelago) is the English name of the table, never this one. */
int portPm64ItemWords(const char* english, unsigned nameMsg, const char* own, unsigned descMsg, char* name,
                      size_t nameSize, char* desc, size_t descSize);
/* The ROM's Tattle tattleMsg (section 0x1C) in the game's language, its HP and attack numbers as the enemy has them
 * here (hp 0 or less: the ROM's own); its length, 0 none. The one way every Paper Mario 64 enemy, boss and card gets it. */
int portPm64TattleText(int tattleMsg, int hp, int attack, char* out, int size);
/* A Tattle's HP and attack numbers rewritten in place (attack under 0: left): english is the same message in the ROM's
 * English, by whose words each number is known. A number that can't be told, or that the Tattle hasn't, is left: never
 * its Defense, a move's own power or any other. */
void portPm64TattleNumbers(char* text, size_t size, const char* english, int hp, int attack);
/* text is UTF-8 (one of these texts, or a Japanese ROM's Shift-JIS with its own lines) */
int portPm64Utf8(const char* text);
/* changes whenever any of these texts may read otherwise (the ROM, the game's or the menus' language) */
unsigned portPm64WordsKey(void);
/* the message id of partner p's move's full description, by which the move table's row is found */
unsigned portPm64MoveFullMsg(int p, int move);
/* p's place in PM64's own order of its partners (its messages') */
int portPm64PartnerOrder(int p);

#ifdef __cplusplus
}
#endif

#endif
