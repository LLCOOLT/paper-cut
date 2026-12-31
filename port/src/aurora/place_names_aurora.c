/* The area name banner on entering a place (port/include/port/place_names.h; GitHub #84, and Discord #support's
 * suggestion for 0.7.1):
 *
 *  - "area_banner_every" Banner: on every entry into a place other than the last one Mario was free in, once he is
 *    free here (a scene first, its own banner or not, plays out) the game's banner (evt_telop.c, the remake's place
 *    scroll with its UI look) shows the place's name for about three seconds.
 *  - "area_banner_every" Small sign (never picked: with the remake's menus): the remake's small sign at the edge
 *    instead, once the fade-in is done and Mario stands free, when the name differs from the last one; also up while
 *    the status bar is out by the button or by standing still. Without the remake's menus: a small window of the
 *    HUD's, the same times. A first visit's banner wins; a menu, a battle or a change of room closes it, a scene's
 *    black bars take it away at once.
 *  - "area_banner_more" (on): the places the game gives no banner of its own get theirs the first time Mario walks
 *    in, as the game does for the rest (the Rogueport Sewers, Shhwonk Fortress, Flurrie's House, Twilight Trail, the
 *    Excess Express, Poshley Sanctum, Bowser's Castle, the Pit of 100 Trials), once a file (its flag); and Paper
 *    Cut's own rooms (the trophy room, the screening room) on every arrival. Star Haven shows its own
 *    (pm64_haven_aurora.c).
 *
 * Skipped when the game shows its own banner for that entry, in battles, menus and Paper Cut's modes' runs. The
 * name: the remake's rename with "remake_place_names" ("Rogueport Underground"), the remake's own where its text is
 * read (Language > Text from the remake: "#h8e6e9435cbe78c11"), the game's own where its text has one
 * (menu_monosiri_<place>, the Journal's), else Paper Cut's, translated. Nothing of the remake's is kept here: its
 * names are read from the player's own files at run time. */
#include "port/place_names.h"
#include "port/hud.h"
#include "port/online_end.h"
#include "port/online_status.h"
#include "port/overlay_place.h"
#include "port/remake_icons.h"
#include "port/remake_telop.h"
#include "port/remake_toggle.h"
#include "port/settings.h"
#include "port/ui_kit.h"
#include "port/view.h"
#include "port/widescreen.h"
#include "driver/camdrv.h"
#include "driver/dispdrv.h"
#include "manager/fontmgr.h"
#include "port/remake_names.h"
#include "port/hook_list.h"
#include "port/mod_host.h"
#include "port/modes.h"
#include "port/save_words.h"
#include "port/tr.h"
#include "driver/msgdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "win/win_main.h"
#include <stdio.h>
#include <string.h>

int portSettingsIsOpen(void); /* port/settings/settings_ui.cpp: the settings page (F1) is up */

#define PORT_HOOK(index, name) static const int kSlot_##name = index;
PORT_HOOK_LIST
#undef PORT_HOOK

enum {
    KIND_GAME,    /* the game shows its own banner on the first visit (evt_telop_entry), or none is wanted then */
    KIND_FIRST,   /* Paper Cut's on the first visit ("area_banner_more"): its flag, while the story is still there */
    KIND_ARRIVAL, /* Paper Cut's own room: on every arrival ("area_banner_more") */
    KIND_OWN      /* the room shows its own (Star Haven: pm64_haven_aurora.c) */
};

/* the Pit's first visit: its deepest floor still the first (GSW_JON_DEEPEST_FLOOR), not a story step */
#define UNTIL_PIT (-2)

typedef struct Place {
    const char* map;  /* an area ("jon": every room of the game's there) or one room ("win_04", "tik_t0") */
    const char* code; /* the place (rooms of one place share it); its name is menu_monosiri_<code> where the game has one */
    const char* tag;  /* or NULL: a name tried first (the remake's own; there only with Text from the remake) */
    const char* name; /* its English: the US text's name (menu_monosiri_<code>) or Paper Cut's where the game has none */
    signed char kind;
    signed char flag; /* KIND_FIRST: its bit, PORT_GSWF_PLACE_BANNERS_FIRST + flag */
    short until;      /* KIND_FIRST: the last story step its first visit falls in (UNTIL_PIT: the Pit's own) */
    signed char more; /* 1: known only with "area_banner_more" on (without it, as before 0.7.1: no name of its own) */
} Place;

#define AREA(map, name, kind, flag, until, more) {map, map, NULL, name, kind, flag, until, more}

/* (rooms first, each before its area's row; the areas are port/settings/features/area_maps.cpp's, the places Mario
 * walks: none for the modes' and scenes' maps) */
static const Place kPlaces[] = {
    /* Paper Cut's own rooms (told apart from the sewers whose files they read) */
    {"tik_hv", "tik_hv", NULL, "Star Haven", KIND_OWN, -1, 0, 0},
    {"tik_t0", "tik_t0", NULL, "Trophy room", KIND_ARRIVAL, -1, 0, 0},
    {"tik_t1", "tik_t1", NULL, "Screening room", KIND_ARRIVAL, -1, 0, 0},
    /* places within an area that the game's Journal names (and the remake's place scroll shows) */
    /* (the same rooms as place_names_pc.c's kRoomPlaces, the exit signs' list; the English as the US text has it) */
    {"hei_07", "stn", NULL, "Shhwonk Fortress", KIND_FIRST, 0, STORY_STG1_06_01_GOLD_FUZZY, 1},
    {"hei_08", "stn", NULL, "Shhwonk Fortress", KIND_FIRST, 0, STORY_STG1_06_01_GOLD_FUZZY, 1},
    {"hei_09", "stn", NULL, "Shhwonk Fortress", KIND_FIRST, 0, STORY_STG1_06_01_GOLD_FUZZY, 1},
    {"hei_10", "stn", NULL, "Shhwonk Fortress", KIND_FIRST, 0, STORY_STG1_06_01_GOLD_FUZZY, 1},
    {"hei_11", "stn", NULL, "Shhwonk Fortress", KIND_FIRST, 0, STORY_STG1_06_01_GOLD_FUZZY, 1},
    {"hei_12", "stn", NULL, "Shhwonk Fortress", KIND_FIRST, 0, STORY_STG1_06_01_GOLD_FUZZY, 1},
    {"win_04", "hou", NULL, "Flurrie's House", KIND_FIRST, 1, STORY_STG2_05_02_FLURRIE_REQUEST, 1},
    {"win_05", "hou", NULL, "Flurrie's House", KIND_FIRST, 1, STORY_STG2_05_02_FLURRIE_REQUEST, 1},
    {"pik_02", "sin", NULL, "Poshley Sanctum", KIND_FIRST, 2, STORY_STG6_52_THE_HIDDEN_PIPE, 1},
    {"pik_03", "sin", NULL, "Poshley Sanctum", KIND_FIRST, 2, STORY_STG6_52_THE_HIDDEN_PIPE, 1},
    {"kpa_00", "kpa", NULL, "Bowser's Castle", KIND_FIRST, 3, STORY_STG1_19_02_BOWSER_CASTLE_INTERIOR, 1},
    {"kpa_01", "kpa", NULL, "Bowser's Castle", KIND_FIRST, 3, STORY_STG1_19_02_BOWSER_CASTLE_INTERIOR, 1},
    /* the areas */
    AREA("gor", "Rogueport", KIND_GAME, -1, 0, 0),
    AREA("tik", "Rogueport Sewers", KIND_FIRST, 4, STORY_STG0_13_FIRST_FLIGHT, 0),
    AREA("hei", "Petal Meadows", KIND_GAME, -1, 0, 0),
    AREA("nok", "Petalburg", KIND_GAME, -1, 0, 0),
    AREA("gon", "Hooktail Castle", KIND_GAME, -1, 0, 0),
    AREA("win", "Boggly Woods", KIND_GAME, -1, 0, 0),
    AREA("mri", "The Great Tree", KIND_GAME, -1, 0, 0),
    AREA("tou", "Glitzville", KIND_GAME, -1, 0, 0),
    AREA("usu", "Twilight Town", KIND_GAME, -1, 0, 0),
    AREA("gra", "Twilight Trail", KIND_FIRST, 5, STORY_STG4_07_TRICK_ROCK, 0),
    AREA("jin", "Creepy Steeple", KIND_GAME, -1, 0, 0),
    AREA("muj", "Keelhaul Key", KIND_GAME, -1, 0, 0),
    AREA("dou", "Pirate's Grotto", KIND_GAME, -1, 0, 0),
    AREA("hom", "Riverside Station", KIND_GAME, -1, 0, 0),
    AREA("eki", "Riverside Station", KIND_GAME, -1, 0, 0),
    AREA("rsh", "Excess Express", KIND_FIRST, 6, STORY_STG6_02_A_CASE_OF_LOST_STEW, 0),
    AREA("pik", "Poshley Heights", KIND_GAME, -1, 0, 0),
    AREA("bom", "Fahr Outpost", KIND_GAME, -1, 0, 0),
    AREA("moo", "The Moon", KIND_GAME, -1, 0, 0),
    AREA("aji", "X-Naut Fortress", KIND_GAME, -1, 0, 0),
    AREA("las", "Palace of Shadow", KIND_GAME, -1, 0, 0),
    {"jon", "jon", "#h8e6e9435cbe78c11", "Pit of 100 Trials", KIND_FIRST, 7, UNTIL_PIT, 1},
    AREA("aaa", "Mario's house", KIND_GAME, -1, 0, 1), /* (its first visit is the opening's scene) */
};
#define PLACES ((int)(sizeof(kPlaces) / sizeof(kPlaces[0])))
_Static_assert(PORT_GSWF_PLACE_BANNERS_LAST - PORT_GSWF_PLACE_BANNERS_FIRST + 1 >= 8, "a flag each first visit");

static char sShown[8];   /* the place the last banner (or the game's own) was for; "?xxx" an unnamed area's */
static char sPending[8]; /* an entry waiting for Mario to be free; "" none */
static const Place* sPendingPlace;
static int sGameShowed; /* the game's own banner came up since the entry */
static int sFree;       /* frames Mario has been free since the entry */
static char sText[96];  /* the banner's text (the game's encoding) */
static u32 sOursUntil;  /* the retrace our last banner is gone by (one up then is ours, not the game's) */

/* the game's own room: "abc_12" (and "rsh_06_a"); Paper Cut's modes' maps ("gon_m0", "jon_tw") are not */
static int gameRoom(const char* map) {
    return map[0] && map[1] && map[2] && map[3] == '_' && map[4] >= '0' && map[4] <= '9' && map[5] >= '0' &&
           map[5] <= '9';
}

static const Place* placeOf(const char* map, int more) {
    int i;
    for (i = 0; i < PLACES; i++) {
        const Place* p = &kPlaces[i];
        if (p->more && !more) {
            continue;
        }
        if (strlen(p->map) == 3 ? gameRoom(map) && strncmp(map, p->map, 3) == 0 : strcmp(map, p->map) == 0) {
            return p;
        }
    }
    return NULL;
}

static const Place* placeOfCode(const char* code) {
    int i;
    for (i = 0; i < PLACES; i++) {
        if (strcmp(kPlaces[i].code, code) == 0) {
            return &kPlaces[i];
        }
    }
    return NULL;
}

static const char* sNameFrom; /* the last name's own tag when it was the remake's, else NULL (the log) */

/* The place's name, in the game's encoding: the remake's rename, the remake's own text's, else as Paper Cut's own
 * text shows a place (portPlaceGameName): the game's name where its text is in another language than English, else
 * the menu language's (Paper Cut's translation: the official name). With German menus on the US release the Pit and
 * Shhwonk Fortress both read in German (0.7.1 review: the fortress stayed English). */
static const char* nameFor(const Place* p) {
    const char* remake;
    if (p == NULL) {
        return NULL;
    }
    sNameFrom = NULL;
    remake = portPlaceNameRemakeShown(p->code);
    if (remake != NULL) {
        return remake;
    }
    if (p->tag != NULL && portMsgHas(rtNameOf(p->tag))) {
        sNameFrom = rtNameOf(p->tag); /* (the remake's own: Text from the remake) */
        return msgSearch(sNameFrom);
    }
    return portPlaceGameName(p->code, p->name);
}

/* a first visit's banner still due: its flag not set, and the file not past where its first visit falls (a file
 * from before 0.7.1, or a story start, long past it gets none) */
static int firstDue(const Place* p) {
    if (p->kind != KIND_FIRST || swGet(PORT_GSWF_PLACE_BANNERS_FIRST + p->flag)) {
        return 0;
    }
    if (p->until == UNTIL_PIT) {
        return swByteGet(GSW_JON_DEEPEST_FLOOR) <= 1;
    }
    return swStoryPeek() <= p->until;
}

/* Our banner goes with the room it came up in, as the game's own does (its event ends with the map's): on a room
 * change, a battle or a load. It stayed up for its three seconds: walked on into Shhwonk Fortress within them, the
 * fortress showed "Petal Meadows" (the 0.7.1 review, with "Place name on every area entry" on), and the fortress's
 * own banner waited for it to go. */
static void cutOurs(const char* why) {
    if (sOursUntil != 0 && (s32)(sOursUntil - gp->retraceCount) > 0) {
        portTelopShow(NULL);
        sOursUntil = 0;
        printf("[place] banner for %s cut: %s\n", sShown, why);
        fflush(stdout);
    }
}

/* ---- the small sign ---------------------------------------------------------------------------------------------- */

#define SIGN_IN_FRAMES 20
#define SIGN_HOLD_FRAMES 180
#define SIGN_OUT_FRAMES 6
#define SIGN_FREE_FRAMES 10 /* (free this long first: a room's scene takes Mario on its first frames) */

enum { SIGN_NONE, SIGN_WAIT, SIGN_IN, SIGN_UP, SIGN_GOING };
static int sSign;
static int sSignAge;
static int sSignByBar;    /* up with the status bar: stays until the bar goes */
static int sSignFree;     /* frames free while waiting or with the bar out */
static int sSignHidden;   /* not drawn just now (a speech bubble, the settings page), the clock going on */
static char sSignMap[12]; /* the room last looked at, after its fade-in */
static char sSignLast[96]; /* the name last come to (the game's encoding): the same again says nothing */
static char sSignText[96];

static int signUp(void) {
    return sSign == SIGN_IN || sSign == SIGN_UP || sSign == SIGN_GOING;
}

int portPlaceSignUp(void) {
    return signUp();
}

/* the sign away: by its slide (now 0) or at once; a waiting one dropped */
static void signClose(int now, const char* why) {
    if (sSign == SIGN_NONE || (!now && sSign == SIGN_GOING)) {
        return;
    }
    printf("[place] sign %s: %s\n", sSign == SIGN_WAIT ? "dropped" : now ? "gone" : "closing", why);
    fflush(stdout);
    sSign = now || sSign == SIGN_WAIT ? SIGN_NONE : SIGN_GOING;
    sSignAge = 0;
    sSignByBar = 0;
}

/* a scene's black bars on the screen */
static int blackBars(void) {
    const CameraEntry* cam = camGetPtr(CAMERA_2D);
    return cam != NULL && cam->letterBoxAlpha > 0 && !(gp->flags & GLOBAL_FLAG_NO_LETTER_BOX);
}

static void signName(const char* map, char* out, size_t size) {
    const char* name = nameFor(placeOf(map, 1)); /* (every place has a name here, "More place banners" or not) */
    snprintf(out, size, "%s", name != NULL ? name : "");
}

/* the sign's own window where the remake's can't be drawn: the HUD's, the name in ink, in from the right edge */
static void signWindow(float show) {
    const float scale = 0.7f;
    const float w = portUiTextWidth(sSignText, scale) + 32.0f, h = 36.0f;
    const float halfW = gPortWideHud && portWidescreenWide() ? 240.0f * portWidescreenAspect() : 304.0f;
    const float below = portHudStatusRowsBottomOpen(), boxes = portModeHudBottom();
    const float x = halfW + 4.0f - (w + 16.0f) * show;
    const float top = 240.0f - 480.0f * (below > boxes ? below : boxes) - 10.0f;
    portUiWindowKind(PORT_UI_WIN_HUD, x, top, w, h, PORT_UI_WHITE, 1.0f);
    portUiText(x + 16.0f, top - (h - 24.0f * scale) * 0.5f, scale, 0x000000FFu, PORT_UI_LEFT, 0.0f, sSignText);
}

static void signDisp(CameraId cameraId, void* param) {
    const int going = sSign == SIGN_GOING;
    const float below = portHudStatusRowsBottomOpen(), boxes = portModeHudBottom();
    const float maxTop = 240.0f - 480.0f * (below > boxes ? below : boxes) - 6.0f;
    float show = 1.0f;
    (void)cameraId;
    (void)param;
    if (sSign == SIGN_IN) {
        show = (float)sSignAge / SIGN_IN_FRAMES;
        show = show * (2.0f - show); /* (quick in, settling) */
    } else if (going) {
        show = 1.0f - (float)sSignAge / SIGN_OUT_FRAMES;
    }
    if (portRemakeUiChosen() && !portRemakeLookHeld() &&
        portRemakeSignDisp(sSignText, going, (float)(sSign == SIGN_UP ? 1000 : sSignAge), maxTop)) {
        return;
    }
    signWindow(show);
}

static void signFrame(void) {
    const PortModeStatus* m = portModeStatus();
    const int seq = seqGetSeq();
    MarioWork* mario = marioGetPtr();
    float hintsRight, hintsTop, tx, ty, edge;
    int bar, isFree, notHere;
    if (portPlaceSignChoice() != PORT_PLACE_ENTRY_SIGN ||
        (seq != SEQ_GAME && seq != SEQ_MAP_CHANGE && seq != SEQ_BATTLE)) {
        signClose(1, "off, or the game left the field");
        sSignMap[0] = '\0';
        sSignLast[0] = '\0';
        return;
    }
    notHere = (m->mode != PORT_MODE_NONE && !m->finished) || portOnlineNoticeUp() || portOnlineEndUp() ||
              portHudSplitPlace(&tx, &ty, &edge) || portPhotoOn() || (mario != NULL && mario->characterId != 0);
    if (seq == SEQ_MAP_CHANGE) {
        signClose(sSign == SIGN_WAIT, "the room changes");
        sSignMap[0] = '\0';
    } else if (seq == SEQ_BATTLE || gp->inBattle) {
        signClose(0, "a battle");
    } else if (winCheck()) {
        signClose(0, "a menu");
    } else if (notHere) {
        signClose(1, "not here (a mode's run, an online notice, split screen, a photo, not Mario)");
    } else if (blackBars() && signUp()) {
        signClose(1, "a scene");
    }
    isFree = seq == SEQ_GAME && !seqCheckSeq() && !gp->inBattle && mario != NULL && marioChkKey() && marioChkCtrl() &&
           marioStGetSystemLevel() == 0 && !winCheck() && !blackBars() && !portSpeechWindowUp() &&
           !(mario->flags & (MARIO_FLAG_IS_JUMPING | MARIO_FLAG_IS_FALLING));
    if (seq == SEQ_GAME && !seqCheckSeq() && !gp->inBattle && strcmp(gp->currentMapName, sSignMap) != 0) {
        /* an entry, its fade-in done (a file loaded counts) */
        char name[96];
        snprintf(sSignMap, sizeof(sSignMap), "%s", gp->currentMapName);
        signName(sSignMap, name, sizeof(name));
        signClose(1, "a new room");
        if (name[0] != '\0' && strcmp(name, sSignLast) != 0) {
            snprintf(sSignLast, sizeof(sSignLast), "%s", name);
            snprintf(sSignText, sizeof(sSignText), "%s", name);
            sSign = SIGN_WAIT;
            sSignFree = 0;
        }
    }
    if (notHere) {
        return; /* (the room is noted as come to: no sign for it afterwards) */
    }
    sSignFree = isFree ? sSignFree + 1 : 0;
    bar = portHudMenuHints(&hintsRight, &hintsTop); /* (out by the button or by standing still: not for coins) */
    if (sSign == SIGN_WAIT && portTelopUp()) {
        signClose(1, "the area's banner");
    } else if (signUp() && portTelopUp()) {
        signClose(1, "the area's banner"); /* (the game's own, begun late) */
    }
    if (bar && isFree && (sSign == SIGN_NONE || sSign == SIGN_GOING) && sPending[0] == '\0') {
        cutOurs("the small sign");
        if (!portTelopUp()) {
            signName(gp->currentMapName, sSignText, sizeof(sSignText));
            if (sSignText[0] != '\0') {
                sSign = SIGN_WAIT;
                sSignFree = SIGN_FREE_FRAMES;
            }
        }
    }
    switch (sSign) {
    case SIGN_WAIT:
        /* (the banner still deciding, sPending: a first visit's wins) */
        if (sSignFree >= SIGN_FREE_FRAMES && sPending[0] == '\0') {
            sSign = SIGN_IN;
            sSignAge = 0;
            sSignByBar = bar;
            printf("[place] sign (map %s)%s\n", gp->currentMapName, bar ? " with the status bar" : "");
            fflush(stdout);
        }
        break;
    case SIGN_IN:
        sSignByBar |= bar;
        if (++sSignAge >= SIGN_IN_FRAMES) {
            sSign = SIGN_UP;
            sSignAge = 0;
        }
        break;
    case SIGN_UP:
        sSignByBar |= bar;
        sSignAge++;
        if (sSignByBar ? !bar : sSignAge >= SIGN_HOLD_FRAMES) {
            signClose(0, sSignByBar ? "the status bar goes" : "its time");
        }
        break;
    case SIGN_GOING:
        if (++sSignAge >= SIGN_OUT_FRAMES) {
            sSign = SIGN_NONE;
        }
        break;
    default:
        break;
    }
    sSignHidden = portSpeechWindowUp() || portSettingsIsOpen();
    if (signUp() && !sSignHidden) {
        dispEntry(CAMERA_2D, 300.0f, 0, signDisp, NULL);
    }
}

static void bannerFrame(void) {
    const PortModeStatus* m = portModeStatus();
    const Place* p;
    const char* map;
    char key[8];
    int every, more;
    if (seqGetSeq() == SEQ_MAP_CHANGE || seqGetSeq() == SEQ_BATTLE || gp->inBattle) {
        cutOurs(seqGetSeq() == SEQ_MAP_CHANGE ? "the room changes" : "a battle");
    } else if (seqGetSeq() != SEQ_GAME) {
        cutOurs("the game left the field");
    }
    portTelopFrame(); /* (a banner of ours already up steps on) */
    every = portAreaBannerEvery();
    more = portAreaBannerMore();
    if (seqGetSeq() != SEQ_GAME && seqGetSeq() != SEQ_MAP_CHANGE && seqGetSeq() != SEQ_BATTLE) {
        /* (the title, a load, a Game Over: the next place is where a file starts, not one walked into) */
        sShown[0] = '\0';
        sPending[0] = '\0';
        sPendingPlace = NULL;
        return;
    }
    if ((!every && !more) || seqGetSeq() != SEQ_GAME || seqCheckSeq() || gp->inBattle) {
        return;
    }
    map = gp->currentMapName;
    p = placeOf(map, more);
    if (p != NULL) {
        snprintf(key, sizeof(key), "%s", p->code);
    } else {
        snprintf(key, sizeof(key), "?%.3s", map);
    }
    if (strcmp(key, sShown) != 0 && strcmp(key, sPending) != 0) {
        /* a new place: waits for Mario to be free (a same-named neighbour, Riverside's two, says nothing) */
        int want = 0;
        if (p != NULL && p->kind != KIND_OWN) {
            if (every) {
                const char* was = nameFor(sShown[0] != '\0' ? placeOfCode(sShown) : NULL);
                const char* now = nameFor(p);
                want = !(was != NULL && now != NULL && strcmp(was, now) == 0);
            } else if (p->kind == KIND_ARRIVAL) {
                want = 1; /* (a trip of Paper Cut's: never where a file starts) */
            } else if (sShown[0] != '\0') { /* (walked in: not where a file was loaded or a test began) */
                want = firstDue(p);
                if (p->kind == KIND_FIRST && !want) {
                    printf("[place] %s: no banner (%s)\n", p->code,
                           swGet(PORT_GSWF_PLACE_BANNERS_FIRST + p->flag) ? "its first visit's was shown"
                                                                          : "past its first visit");
                    fflush(stdout);
                }
            }
        }
        if (want) {
            snprintf(sPending, sizeof(sPending), "%s", key);
            sPendingPlace = p;
            sGameShowed = 0;
            sFree = 0;
        } else {
            snprintf(sShown, sizeof(sShown), "%s", key);
            sPending[0] = '\0';
            sPendingPlace = NULL;
        }
    }
    if (sPending[0] == '\0') {
        return;
    }
    if (strcmp(key, sPending) != 0) {
        sPending[0] = '\0'; /* (left before it came up: the next place's entry takes over) */
        sPendingPlace = NULL;
        return;
    }
    if (portTelopUp()) {
        if ((s32)(sOursUntil - gp->retraceCount) > 0) {
            sFree = 0; /* (the last place's banner of ours still up: this one waits for it to go) */
            return;
        }
        sGameShowed = 1; /* the game's own (its first visit): that is this entry's */
    }
    if (marioChkKey() && marioChkCtrl() && marioStGetSystemLevel() == 0 && !winCheck()) {
        sFree++;
    } else {
        sFree = 0;
    }
    if (sFree < 20) {
        return;
    }
    p = sPendingPlace;
    snprintf(sShown, sizeof(sShown), "%s", sPending);
    sPending[0] = '\0';
    sPendingPlace = NULL;
    if (sGameShowed || portTelopUp() || (m->mode != PORT_MODE_NONE && !m->finished)) {
        printf("[place] banner for %s: not shown (%s)\n", sShown,
               sGameShowed || portTelopUp() ? "the game's own" : "a mode's run");
        fflush(stdout);
        return;
    }
    {
        const char* text = nameFor(p);
        if (text == NULL || text[0] == '\0') {
            return;
        }
        snprintf(sText, sizeof(sText), "%s", text);
        printf("[place] banner for %s (map %s)\n", sShown, map);
        if (sNameFrom != NULL) {
            char key[20];
            printf("[place] %s's name: the remake's %s\n", sShown, rtNameKey(sNameFrom, key));
        } else if (p->name != NULL) {
            /* (which name: the game's own text's, or Paper Cut's in the menu language; tests check it) */
            printf("[place] %s's name: %s\n", sShown,
                   portPlaceNameRemakeArea(p->code) != NULL ? "the remake's rename"
                   : strcmp(portPlaceNameEnglish(p->name), p->name) != 0 &&
                           strcmp(text, portPlaceNameGame(p->name)) == 0
                       ? "Paper Cut's own for the sewers"
                   : strcmp(text, p->name) == 0             ? "the English"
                   : strcmp(text, portTrGame(p->name)) == 0 ? "Paper Cut's, in the menu language"
                                                            : "the game's own text's");
        }
        if (p->kind == KIND_FIRST) {
            swSet(PORT_GSWF_PLACE_BANNERS_FIRST + p->flag);
            printf("[place] %s: its first visit's banner, once a file\n", sShown);
        }
        fflush(stdout);
        portTelopShow(sText);
        sOursUntil = gp->retraceCount + 216; /* (in 30, held 150, out 30: evt_telop.c's portTelopStep) */
    }
}

static void frameHook(void) {
    if (gp == NULL) {
        return;
    }
    bannerFrame();
    signFrame();
}

void portAreaBannerInit(void) {
    (void)portAreaBannerChoice(); /* (its settings declared) */
    (void)portAreaBannerMore();
    (void)portRemakePlaceNames();
    portModHostAddHook(1, kSlot_marioStMain, (void*)frameHook);
}
