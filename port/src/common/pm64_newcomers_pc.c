/* The Tattle Log's Paper Mario 64 page: the newcomers with no page among the enemies (port/include/port/pm64_enemy.h,
 * portPm64Newcomer*). pm64_bosses/story_foes.c's units that join a mode's or the story's fights with their own moves
 * and have no TTYD cousin: the first four (Forest Fuzzy, the Hyper Goombas, Shy Guy) are enemies of kEnemies too,
 * the other seven were met in battle and had no page at all (owner, 12-20). Each has Paper Cut's own Tattle here,
 * in Goombella's words (written for Paper Cut, not the ROM's), and its own "Not met yet" place: the Pit of 100
 * Trials from the floor whose depth (pm64_media_aurora.c portPm64ModeNow: 1 + floor * 7 / 100) reaches its home
 * chapter less 2, and Master Quest from that chapter (pm64_bosses_aurora.c modeFoePick); tools/port/
 * pm64_tattle_reach.py --check reads both from story_foes.c and checks them. */
#include "port/pm64.h"
#include "port/pm64_enemy.h"
#include "port/tr.h"

#include <stdio.h>
#include <string.h>

static const struct {
    const char* english; /* story_foes.c's name */
    int nameMsg;         /* the ROM's enemy names (0x29), as story_foes.c */
    int home;            /* its PM64 home chapter, as story_foes.c */
    const char* tattle;  /* Paper Cut's own, in English (pm64-newcomers.txt) */
} kNew[] = {
    {"Groove Guy", 0x28, 4,
     "That's a Groove Guy. It's a Shy Guy who just can't stop dancing! It tackles, or it twirls so fast that the "
     "spin hits all of us at once. Take it down before it finds its rhythm. ...Its footwork is actually pretty "
     "good, though."},
    {"Spy Guy", 0x29, 4,
     "That's a Spy Guy, a Shy Guy dressed up to sneak around in the bushes. Some keep their distance and shoot a "
     "slingshot, others run up and bonk you with a mallet. Look at what it's holding and you'll know which!"},
    {"Pyro Guy", 0x2A, 5,
     "That's a Pyro Guy. It's a Shy Guy that's on fire... all the time! Its tackle burns, and it hits a lot harder "
     "than the plain ones. Get rid of it first, before it singes somebody."},
    {"Medi Guy", 0x2C, 4,
     "That's a Medi Guy, a Shy Guy with a propeller who plays doctor. Once it's hurt, it patches itself right back "
     "up, so don't spread your hits around: finish it off in one go. Its own swoop barely stings."},
    {"Clubba", 0x24, 3,
     "That's a Clubba. They're big, tough guards who swing a huge spiked club, and that swing really hurts. They "
     "aren't that hard to knock over, though. Hit it hard and fast, before it gets a second swing in."},
    {"Duplighost", 0x4C, 7,
     "That's a Duplighost. Where it comes from, it disguises itself as your friends to trick you! This one just "
     "leaps at you in a big flying tackle. It has a lot of HP for a ghost, so get ready for a long fight."},
    {"Spear Guy", 0x36, 5,
     "That's a Spear Guy, a Shy Guy from the jungle with a mask and a long spear. It runs straight up to you and "
     "jabs. It has to come close to hit, so give it a good whack while it's in reach!"},
};
#define NEWCOMERS (int)(sizeof(kNew) / sizeof(kNew[0]))

int portPm64NewcomerCount(void) {
    return NEWCOMERS;
}

const char* portPm64NewcomerEnglish(int i) {
    return i >= 0 && i < NEWCOMERS ? kNew[i].english : "";
}

int portPm64NewcomerHome(int i) {
    return i >= 0 && i < NEWCOMERS ? kNew[i].home : 0;
}

const char* portPm64NewcomerName(int i, char* out, int size) {
    if (out == NULL || size <= 0) {
        return out;
    }
    out[0] = '\0';
    if (i < 0 || i >= NEWCOMERS) {
        return out;
    }
    if (portPm64MessageText(PM64_MSG(0x29, kNew[i].nameMsg), portPm64GameLanguage(), out, (size_t)size) <= 0) {
        snprintf(out, (size_t)size, "%s", kNew[i].english);
    }
    return out;
}

const char* portPm64NewcomerTattle(int i, int game, char* out, int size) {
    if (out == NULL || size <= 0) {
        return out;
    }
    out[0] = '\0';
    if (i >= 0 && i < NEWCOMERS) {
        snprintf(out, (size_t)size, "%s", game ? portTrGame(kNew[i].tattle) : portTr(kNew[i].tattle));
    }
    return out;
}

/* the first Pit floor (1..100) whose depth reaches a newcomer's home less 2 */
int portPm64NewcomerPitFloor(int i) {
    const int need = portPm64NewcomerHome(i) - 2;
    int floor;
    for (floor = 1; floor < 100 && 1 + floor * 7 / 100 < need; floor++) {
    }
    return floor;
}

/* the first Master Quest chapter it joins (1 at least: the prologue's sewers have the plain enemies) */
int portPm64NewcomerMqChapter(int i) {
    const int c = portPm64NewcomerHome(i) - 2;
    return c < 1 ? 1 : c;
}

const char* portPm64NewcomerWhere(int i, char* out, int size) {
    if (out == NULL || size <= 0) {
        return out;
    }
    snprintf(out, (size_t)size,
             portTrGame("Not met yet. It joins fights in the Pit of 100 Trials from floor %d on, and in Master "
                        "Quest from chapter %d on."),
             portPm64NewcomerPitFloor(i), portPm64NewcomerMqChapter(i));
    return out;
}
