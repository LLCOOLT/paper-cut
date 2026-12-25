/* Readable names for the game's music tracks (port/include/port/music_names.h). Paper Cut's own words: where a track
 * plays, or what it is for. Only the tracks whose place is sure have one; the game's name always works. A place's
 * second and third tracks are numbered (rogueport-sewers-2). Never rename one: a player's or a mod's file is named
 * after it. tools/port/gen_music_tracks.py reads this table for docs/MUSIC_TRACKS.md. */
#include "port/music_names.h"

#include <stddef.h>
#include <string.h>

extern int portBgmCount(void);
extern const char* portBgmName(int id);

static const struct {
    const char* track;
    const char* name;
} kNames[] = {
    /* menus, the story's start and end */
    {"BGM_TITLE1", "title"},
    {"BGM_FILE_MENU1", "file-select"},
    {"BGM_DEMO1", "storybook"},
    {"BGM_OPENING1", "opening"},
    {"BGM_ENDING1", "ending-1"},
    {"BGM_ENDING2", "ending-2"},
    {"BGM_ENDING3", "ending-3"},
    {"BGM_ENDING4", "ending-4"},
    {"BGM_ENDING5", "ending-5"},
    {"BGM_STAFF_ROLL1", "staff-roll"},
    /* places */
    {"BGM_STG0_GOR1", "rogueport"},
    {"BGM_STG0_CSN1", "pianta-parlor"},
    {"BGM_STG0_TIK1", "rogueport-sewers"},
    {"BGM_STG0_TIK2", "rogueport-sewers-2"},
    {"BGM_STG0_100DN1", "pit-of-100-trials"},
    {"BGM_STG1_HEI1", "petal-meadows"},
    {"BGM_STG1_NOK1", "petalburg"},
    {"BGM_STG1_TORIDE1", "shhwonk-fortress"},
    {"BGM_STG1_GON1", "hooktail-castle"},
    {"BGM_STG2_WIN1", "boggly-woods"},
    {"BGM_STG2_MRI1", "great-tree"},
    {"BGM_STG2_MRI2", "great-tree-2"},
    {"BGM_STG3_TOU1", "glitzville"},
    {"BGM_STG3_TOU2", "glitzville-2"},
    {"BGM_STG4_USU1", "twilight-town"},
    {"BGM_STG4_GRA1", "twilight-trail"},
    {"BGM_STG4_JIN1", "creepy-steeple"},
    {"BGM_STG5_MUJ1", "keelhaul-key"},
    {"BGM_STG5_DOU1", "pirates-grotto"},
    {"BGM_STG6_HOM1", "riverside-station"},
    {"BGM_STG6_RSH1", "excess-express"},
    {"BGM_STG6_RSH2", "excess-express-2"},
    {"BGM_STG6_RSH3", "excess-express-3"},
    {"BGM_STG6_PIK1", "poshley-heights"},
    {"BGM_STG6_PIK2", "poshley-heights-2"},
    {"BGM_STG7_BOM1", "fahr-outpost"},
    {"BGM_STG7_MON1", "moon"},
    {"BGM_STG7_DUN1", "x-naut-fortress"},
    {"BGM_STG7_DUN2", "x-naut-fortress-2"},
    {"BGM_STG8_LST1", "palace-of-shadow"},
    {"BGM_STG8_LST2", "palace-of-shadow-2"},
    {"BGM_STG8_LST3", "palace-of-shadow-3"},
    /* battles */
    {"BGM_ZAKO_BATTLE1", "battle"},
    {"BGM_KOBOSS_BATTLE1", "small-boss-battle"},
    {"BGM_CHUBOSS_BATTLE1", "boss-battle"},
    {"BGM_BOSS_STG1_GONBABA1", "hooktail-battle"},
    {"BGM_BOSS_STG3_3WOMEN1", "shadow-sirens-battle"},
    {"BGM_BOSS_STG3_CHAMP1", "rawk-hawk-battle"},
    {"BGM_BOSS_STG3_GANCE1", "macho-grubba-battle"},
    {"BGM_BOSS_STG4_RUNPELL1", "doopliss-battle"},
    {"BGM_BOSS_STG5_KORTESS1", "cortez-battle"},
    {"BGM_BOSS_STG6_GREAT_MOAMOA1", "smorg-battle"},
    {"BGM_BOSS_STG8_KOOPA", "bowser-battle"},
    {"BGM_BOSS_STG8_LAST_BOSS1", "shadow-queen-battle"},
    {"BGM_BOSS_STG8_LAST_BOSS2", "shadow-queen-battle-2"},
    /* after a battle, fanfares */
    {"BGM_BATTLE_WIN1", "battle-won"},
    {"BGM_BATTLE_LOSE1", "battle-lost"},
    {"BGM_FF_GET_STARSTONE1", "crystal-star"},
    {"BGM_FF_GET_KEYITEM1", "key-item"},
    {"BGM_FF_GET_BADGE1", "badge"},
    {"BGM_FF_GET_ITEM1", "item"},
    {"BGM_FF_GET_PARTY1", "new-partner"},
    {"BGM_FF_GET_STARPIECE1", "star-piece"},
    /* scenes */
    {"BGM_EVT_COOKING1", "cooking"},
    {"BGM_EVT_PEACH1", "peach"},
    {"BGM_EVT_PEACH_WALTZ1", "peach-waltz"},
    {"BGM_EVT_MARIO_HOUSE1", "marios-house"},
    {"BGM_EVT_KUPPA1", "bowser"},
};
#define COUNT ((int)(sizeof(kNames) / sizeof(kNames[0])))

/* a name as names are compared: lower-case letters and digits, '-', '_' and ' ' all one */
static void keyOf(const char* s, char* out, size_t size) {
    size_t k = 0;
    for (; s != NULL && *s != '\0' && k + 1 < size; s++) {
        char c = *s;
        if (c >= 'A' && c <= 'Z') {
            c = (char)(c - 'A' + 'a');
        }
        if (c == '_' || c == ' ') {
            c = '-';
        }
        out[k++] = c;
    }
    out[k] = '\0';
}

const char* portMusicNameTrack(const char* readable) {
    char want[64], have[64];
    int i;
    keyOf(readable, want, sizeof(want));
    for (i = 0; want[0] != '\0' && i < COUNT; i++) {
        keyOf(kNames[i].name, have, sizeof(have));
        if (strcmp(want, have) == 0) {
            return kNames[i].track;
        }
    }
    return NULL;
}

const char* portMusicNameOf(const char* track) {
    int i;
    for (i = 0; track != NULL && i < COUNT; i++) {
        if (strcmp(kNames[i].track, track) == 0) {
            return kNames[i].name;
        }
    }
    return NULL;
}

const char* portMusicTrackOfFile(const char* name) {
    int i;
    char want[64], have[64];
    if (name == NULL || name[0] == '\0') {
        return NULL;
    }
    keyOf(name, want, sizeof(want));
    for (i = 1; i < portBgmCount(); i++) {
        const char* n = portBgmName(i);
        if (n[0] != '\0') {
            keyOf(n, have, sizeof(have));
            if (strcmp(want, have) == 0) {
                return n;
            }
        }
    }
    return portMusicNameTrack(name);
}
