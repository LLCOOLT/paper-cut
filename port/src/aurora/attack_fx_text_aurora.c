/* The game's own Attack FX badges' descriptions (port/include/port/attack_fx_text.h): the sound each one plays, as the
 * PM64 Attack FX A-E's say (pm64_badges_pc.c). What each is was read from the recorded sound of the GameCube game and
 * of the remake's pairs (remake_sfx_pairs_pc.c), the same five in both. No Peach or Bowser by name: Play as swaps the
 * pick's name with Mario's, and the sound stays theirs. */
#include "port/attack_fx_text.h"
#include "port/postgame_extra.h"
#include "port/settings.h"
#include "port/toggles.h"
#include "port/tr.h"

#include <stdio.h>
#include <string.h>

#define COLS 30 /* a help box's line, as the other badges' */

enum { FX_R, FX_Y, FX_B, FX_G, FX_P, FX_COUNT };

static const char* const kText[FX_COUNT] = {
    "Mario's attacks chirp like a cricket.",
    "Mario's attacks ring like a bell that rises in pitch.",
    "Mario's attacks squeak like a mouse.",
    "Mario's attacks giggle like a princess.",
    "Mario's attacks growl like the Koopa King.",
};
static const char kFrog[] = "Mario's attacks croak like a frog.";

/* the badge whose description (msg_pikkyoro_X: the shops, a pick-up) or menu description (menu_pikkyoro_X) tag is */
static int badgeOf(const char* tag) {
    static const char kLetters[] = "RYBGP";
    const char* at;
    if (strncmp(tag, "msg_pikkyoro_", 13) == 0) {
        tag += 13;
    } else if (strncmp(tag, "menu_pikkyoro_", 14) == 0) {
        tag += 14;
    } else {
        return -1;
    }
    if (tag[0] == '\0' || tag[1] != '\0' || (at = strchr(kLetters, tag[0])) == NULL) {
        return -1; /* (msg_pikkyoro_B2, the trouble's parcel: the game's) */
    }
    return (int)(at - kLetters);
}

/* R's sound is a frog's in the Japanese release, a cricket's in the others' texts ("Hooktail fears frogs" puts the
 * frog back: restorations_aurora.c) */
static int frogNow(void) {
    const int* v;
    if (PORT_GAME_ID[3] == 'J') {
        return 1;
    }
    v = portSettingsDeclare("pg_jp_hooktail_frogs", 0, 0, 1);
    return v != NULL && *v != 0;
}

const char* portAttackFxTextMsg(const char* tag) {
    static char sText[FX_COUNT][512];
    static int sMade[FX_COUNT]; /* the language and the frog a text was made for, + 1 */
    const int i = badgeOf(tag);
    int now;
    if (i < 0 || portConsoleAccurate()) {
        return NULL;
    }
    now = portTrLanguage() * 2 + (i == FX_R && frogNow()) + 1;
    if (sMade[i] != now) {
        const char* english = i == FX_R && frogNow() ? kFrog : kText[i];
        const char* text = portTrMessage(english);
        /* (Japanese, Korean and Chinese have their line breaks written: the layout takes Korean's spaces out) */
        portTextForGame(strchr(text, '\n') != NULL ? text : portGameLayout(text, COLS, 0), sText[i], sizeof(sText[i]));
        sMade[i] = now;
        printf("[attackfx] text %s: %s\n", tag, english);
        fflush(stdout);
    }
    return sText[i];
}
