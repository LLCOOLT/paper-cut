/* The Tattle Log's Super Paper Mario and Sticker Star logs (port/include/port/tattle_sisters.h): a book as the Paper
 * Mario 64 log's (pm64_journal_aurora.c), a spread an entry. On the left its model from the player's own linked game,
 * standing (a dark silhouette while not met), its name, number and Max HP and what it is here; on the right its Tattle.
 * Nothing of either game is kept or shipped: the models are made in memory from the linked files (spm_foes_pc.c,
 * spm_bosses_aurora.c, ss_bosses_aurora.c), Tippi's Tattles read from the disc's text as the page is drawn.
 *
 * Draw-only: the game's random numbers are put back after each draw (the font takes two a letter); one pose of the
 * pool held while a page shows its model, let go when the page turns or the book closes. */
#include "port/tattle_sisters.h"
#include "port/toggles.h" /* portDrawnLapsed: undrawn frames aren't a break */
#include "port/costume.h" /* portCosmeticPoolRoom */
#include "port/journal_notes.h"
#include "port/menu_tap.h"
#include "port/party.h"
#include "port/pause_settings.h"
#include "port/platform.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/spm_foes.h"
#include "port/sticker_star.h"
#include "port/tattles_plus.h"
#include "port/tlog_ledger.h" /* Defeat counts */
#include "port/text_fit.h"
#include "port/text_scale.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "driver/animdrv.h"
#include "evt/evt_story.h"
#include "port/haven_rivals.h"
#include "icon_ids.h"
#include "manager/fontmgr.h"
#include "mario/mariost.h"
#include "pmario_sound.h"
#include "win/win_main.h"
#include "win/win_root.h"
#include <demo/DEMOPad.h>
#include <dolphin/gx.h>
#include <dolphin/mtx.h>
#include <dolphin/pad.h>
#include <stdio.h>
#include <string.h>

#define BOOK_DX (-170.0f)
#define BOOK_DY 130.0f
static const float kPageX[2] = {20.0f, 250.0f};
#define PAGE_W 186.0f
#define PAGE_BOTTOM 240.0f
#define LINES 11
/* (Large text and a phone's floor, port/include/port/text_scale.h: as the Paper Mario 64 log's) */
#define GROW portUiPageGrow()
#define SHORT_GROW (GROW < 1.3f ? GROW : 1.3f)
/* the model's room on the left page: its feet at FEET under the book's top, no taller than ROOM_H, no wider than
   ROOM_W (the name above it, the short lines below) */
#define FEET 150.0f
#define ROOM_H 104.0f
#define ROOM_W 166.0f
#define FIT_MAX 4.0f /* (a Goomba, 18 tall, drawn about 70: as big on its page as the Paper Mario 64 log's sprites) */

#define LOG(...) (printf("[tattle-sisters] " __VA_ARGS__), putchar('\n'), fflush(stdout))

static const char* const kLogName[PORT_TATTLE_SISTER_LOGS] = {"Super Paper Mario", "Sticker Star"};

/* --- the entries --- */

enum { E_FOE, E_SPMB, E_SSB };
typedef struct {
    signed char kind;
    signed char i;
} Entry;
#define ENTRIES 96
/* each log's own (the strip asks for both each frame: neither may change the other's under its open book) */
static Entry sEntryOf[PORT_TATTLE_SISTER_LOGS][ENTRIES];
static int sCountOf[PORT_TATTLE_SISTER_LOGS];
static int sMaking; /* the log entriesMake fills */

static int settingOn(const char* key) {
    const int* v = portSettingsFind(key);
    return v == NULL || *v != 0;
}

static int bossInfo(const Entry* e, int make, PortSisterBoss* b) {
    return e->kind == E_SPMB ? portSpmBossLogInfo(e->i, make, b) : portSsBossLogInfo(e->i, make, b);
}

static int bossTattled(const PortSisterBoss* b) {
    return b->key != NULL && portTattlesPlusKeyTattled(b->key);
}

static int entryMet(const Entry* e) {
    PortSisterBoss b;
    if (e->kind == E_FOE) {
        return portSpmFoeSeen(e->i);
    }
    return bossInfo(e, 0, &b) && (b.beaten || bossTattled(&b));
}

static int entryTattled(const Entry* e) {
    PortSisterBoss b;
    if (e->kind == E_FOE) {
        return portSpmFoeSeen(e->i);
    }
    return bossInfo(e, 0, &b) && bossTattled(&b);
}

static void add(int kind, int i) {
    if (sCountOf[sMaking] < ENTRIES) {
        sEntryOf[sMaking][sCountOf[sMaking]].kind = (signed char)kind;
        sEntryOf[sMaking][sCountOf[sMaking]].i = (signed char)i;
        sCountOf[sMaking]++;
    }
}

/* log's entries now: Super Paper Mario's foes (one a name; while its foes' switch is on, or once one was met), its
   bosses (while theirs is on, or once one was met; Brobot L-type once its rematch is there or it was met); Sticker
   Star's bosses alike */
static void entriesMake(int log) {
    int i, n, any;
    PortSisterBoss b;
    sMaking = log;
    sCountOf[log] = 0;
    if (log == PORT_TATTLE_SISTER_SPM) {
        const int start = sCountOf[log];
        any = 0;
        for (i = 0; i < portSpmFoeCount(); i++) {
            if (portSpmFoeOfCard(PORT_CARDS_SPM + i) == i) {
                add(E_FOE, i);
                any |= portSpmFoeSeen(i);
            }
        }
        if (!any && !settingOn("spm_foes")) {
            sCountOf[log] = start;
        }
        n = portSpmBossLogCount();
        any = 0;
        for (i = 0; i < n; i++) {
            const Entry e = {E_SPMB, (signed char)i};
            any |= entryMet(&e);
        }
        for (i = 0; i < n && (any || settingOn("spm_bosses")); i++) {
            const Entry e = {E_SPMB, (signed char)i};
            if (i == n - 1 && (!portSpmBossLogInfo(i, 0, &b) || (!b.due && !entryMet(&e)))) {
                continue; /* (Brobot L-type: Mr. L's rematch, not before it's there) */
            }
            add(E_SPMB, i);
        }
    } else {
        n = portSsBossLogCount();
        any = 0;
        for (i = 0; i < n; i++) {
            const Entry e = {E_SSB, (signed char)i};
            any |= entryMet(&e);
        }
        for (i = 0; i < n && (any || settingOn("ss_bosses")); i++) {
            add(E_SSB, i);
        }
    }
}

static int linked(int log) {
    if (gp == NULL || portReplayActive()) {
        return 0;
    }
    return log == PORT_TATTLE_SISTER_SPM ? portSpmLinked() : log == PORT_TATTLE_SISTER_SS ? portSsOn() : 0;
}

int portTattleSisterShown(int log) {
    if (!linked(log)) {
        return 0;
    }
    entriesMake(log);
    return sCountOf[log] > 0;
}

/* --- the entry's words (the game's font) --- */

static const char* englishOf(const Entry* e) {
    PortSisterBoss b;
    if (e->kind == E_FOE) {
        return portSpmFoeEnglish(e->i);
    }
    return bossInfo(e, 0, &b) ? b.english : "";
}

static void nameOf(const Entry* e, char* out, int size) {
    PortSisterBoss b;
    if (e->kind == E_FOE) {
        portSpmFoeName(e->i, out, size); /* (the disc's, else the English) */
    } else if (bossInfo(e, 0, &b)) {
        snprintf(out, (size_t)size, "%s", portTrGame(b.english));
    } else {
        out[0] = '\0';
    }
}

/* a foe's numbers as it fights here: its host's, with its twist */
static void foeNumbers(int i, int* hp, int* atk, int* def) {
    const PortCardStats* s = portPartyStats(portSpmFoeHost(i));
    int ta, td;
    portSpmFoeTwist(i, &ta, &td);
    *hp = s != NULL ? s->hp : 0;
    *atk = (s != NULL ? s->atk : 0) + ta;
    *def = (s != NULL ? s->def : 0) + td;
}

static int hpOf(const Entry* e) {
    PortSisterBoss b;
    int hp, atk, def;
    if (e->kind == E_FOE) {
        foeNumbers(e->i, &hp, &atk, &def);
        return hp;
    }
    return bossInfo(e, 0, &b) ? b.hp : 0;
}

/* the chapter after which a story point comes (Star Haven's: one more boss after each, port/haven_rivals.h) */
static int chapterOf(int story) {
    return portHavenChapterOf(story);
}

/* its Tattle (plain, line breaks between its pages), or what it says while it has none to show */
static void tattleOf(const Entry* e, char* out, int size) {
    PortSisterBoss b;
    out[0] = '\0';
    if (e->kind == E_FOE) {
        int hp, atk, def;
        if (!portSpmFoeSeen(e->i)) {
            snprintf(out, (size_t)size, "%s",
                     portTrGame("Not met yet. Super Paper Mario's enemies turn up in about half the fights of the "
                                "Pits, Master Quest, the boss rush, the Paper Tower, the raid and the roguelike."));
            return;
        }
        foeNumbers(e->i, &hp, &atk, &def);
        portSpmFoeTattle(e->i, hp, atk, out, size); /* (Tippi's, from the disc, in the game's language) */
        if (out[0] == '\0') {
            /* (none in this language on the player's disc: Paper Cut's own words) */
            char host[64];
            snprintf(host, sizeof(host), "%s", portPartyEnemyName(portSpmFoeHost(e->i)));
            snprintf(out, (size_t)size,
                     portSpmFoeCousin(e->i)
                         ? portTrGame("The same enemy as this game's %s, as Super Paper Mario draws it. Max HP is %d, "
                                      "Attack is %d, and Defense is %d.")
                         : portTrGame("One of Super Paper Mario's own enemies. Here it fights with the moves of a %s. "
                                      "Max HP is %d, Attack is %d, and Defense is %d."),
                     host, hp, atk, def);
        }
        return;
    }
    if (!bossInfo(e, 0, &b)) {
        return;
    }
    if (bossTattled(&b)) {
        char* p;
        snprintf(out, (size_t)size, "%s", portTrGame(b.tattle));
        while ((p = strstr(out, "<p>")) != NULL) { /* (a page: a line of its own) */
            p[0] = '\n';
            memmove(p + 1, p + 3, strlen(p + 3) + 1);
        }
        if ((p = strstr(out, "<k>")) != NULL) {
            *p = '\0';
        }
    } else if (b.beaten) {
        snprintf(out, (size_t)size, "%s",
                 portTrGame("Not tattled yet. Have Goombella tattle it in its fight in Star Haven."));
    } else if (e->kind == E_SPMB && e->i == portSpmBossLogCount() - 1) {
        snprintf(out, (size_t)size, "%s", portTrGame("Not met yet. Ask Mr. L in Star Haven for his rematch."));
    } else if (b.due) {
        snprintf(out, (size_t)size, "%s",
                 portTrGame("Not met yet. It waits in Star Haven, above the clouds, reached from Rogueport's plaza."));
    } else {
        snprintf(out, (size_t)size, portTrGame("Not met yet. It comes to Star Haven after chapter %d."),
                 chapterOf(b.story));
    }
}

/* its Defeat counts key (port/include/port/tlog_ledger.h): "s:" a foe's English name, "sb:"/"xb:" a boss's key */
static const char* entryKey(const Entry* e, char* out, int size) {
    PortSisterBoss b;
    if (e->kind == E_FOE) {
        snprintf(out, (size_t)size, "s:%s", portSpmFoeEnglish(e->i));
    } else if (bossInfo(e, 0, &b) && b.key != NULL) {
        snprintf(out, (size_t)size, "%s%s", e->kind == E_SPMB ? "sb:" : "xb:", b.key);
    } else {
        return NULL;
    }
    return out;
}

/* the short line under its model: what it is here */
static void whatOf(const Entry* e, char* out, int size) {
    if (e->kind == E_FOE) {
        snprintf(out, (size_t)size, portTrGame("Fights as: %s"), portPartyEnemyName(portSpmFoeHost(e->i)));
    } else {
        snprintf(out, (size_t)size, "%s",
                 portTrGame(e->kind == E_SPMB ? "A Super Paper Mario boss" : "A Sticker Star boss"));
    }
}

/* its model, made if need be (main thread, not while drawing): its name, stand and box; 0 none */
/* Bosses whose box holds much more than the pose the page shows, so they were drawn small on it: how much larger, and
   how far right of its middle they stand then (page units) */
static const struct {
    const char* model;
    f32 grow, right;
} kLoose[] = {
    {"spm_e_zun_all", 1.36f, 22.0f}, /* Fracktail: the box of him flying at full length, far past his tail */
    {"spm_e_kamere", 1.6f, 0.0f},    /* Francis: his box is 2.5 times his file's */
};

/* the page's clips in turn (PortSisterBoss.show; none: its stand, looped) */
static const char* sShow[PORT_SISTER_SHOW];
static short sShowFrames[PORT_SISTER_SHOW];
static int sShowAt, sShowCount;
static unsigned sShowStart;

static int lookOf(const Entry* e, const char** model, const char** anim, float bb[6]) {
    PortSisterBoss b;
    sShowCount = 0;
    if (e->kind == E_FOE) {
        float tall, wide;
        if (!portSpmFoeLogModel(e->i, model, anim, &tall, &wide)) {
            return 0;
        }
        bb[0] = -wide / 2.0f, bb[1] = 0.0f, bb[2] = 0.0f;
        bb[3] = wide / 2.0f, bb[4] = tall, bb[5] = 0.0f;
        return (*model)[0] != '\0';
    }
    if (!bossInfo(e, 1, &b) || b.model == NULL || b.model[0] == '\0') {
        return 0;
    }
    *model = b.model;
    *anim = b.anim;
    memcpy(bb, b.bb, sizeof(b.bb));
    while (sShowCount < PORT_SISTER_SHOW && b.show[sShowCount] != NULL) {
        sShow[sShowCount] = b.show[sShowCount];
        sShowFrames[sShowCount] = b.showFrames[sShowCount];
        sShowCount++;
    }
    if (sShowCount > 0) {
        *anim = sShow[0];
    }
    return 1;
}

/* --- the book --- */

static int sOpen, sLog, sAt[PORT_TATTLE_SISTER_LOGS], sLogged = -1;
#define sEntries (sCountOf[sLog])
#define sEntry (sEntryOf[sLog])
static float sBookX, sBookY;
static unsigned sBookDrawn;

/* the page's model: one pose of the pool */
static int sPose = -1, sPoseOf = -1, sPoseLog = -1;
static float sPoseBb[6];
static int sPoseLoose = -1; /* its row of kLoose */
static unsigned sPoseSeen;
static unsigned sPoseSeenN; /* portDrawnCount() then (port/toggles.h) */

static void poseLetGo(void) {
    if (sPose >= 0) {
        animPoseRelease(sPose);
    }
    sPose = -1;
    sPoseOf = -1;
    sPoseLog = -1;
}

/* (a pose not seen for a few frames: the menu went another way than through here, a map change may have freed it
   and given its slot to another; forgotten, never released, as the Gallery's) */
static void poseStillOurs(void) {
    if (sPose >= 0 && gp != NULL && portDrawnLapsed((unsigned)gp->retraceCount, sPoseSeen, sPoseSeenN, 2u)) {
        sPose = -1;
        sPoseOf = -1;
        sPoseLog = -1;
    }
    if (gp != NULL) {
        sPoseSeen = (unsigned)gp->retraceCount;
        sPoseSeenN = portDrawnCount();
    }
}

static void poseTake(void) {
    const Entry* e;
    const char* model = NULL;
    const char* anim = NULL;
    float bb[6];
    int met, k;
    poseStillOurs();
    if (sAt[sLog] < 0 || sAt[sLog] >= sEntries) {
        poseLetGo();
        return;
    }
    e = &sEntry[sAt[sLog]];
    met = entryMet(e);
    if (sPose >= 0 && sPoseOf == sAt[sLog] && sPoseLog == sLog) {
        return;
    }
    poseLetGo();
    /* (not met: no picture, as the game's own log's unknown entries; a tint made a silhouette of some models only,
       Count Bleck's cape stayed red) */
    if (!met || !lookOf(e, &model, &anim, bb) || !portCosmeticPoolRoom()) {
        return;
    }
    sPoseLoose = -1;
    for (k = 0; k < (int)(sizeof(kLoose) / sizeof(kLoose[0])); k++) {
        if (strcmp(model, kLoose[k].model) == 0) {
            sPoseLoose = k;
        }
    }
    sPose = animPoseEntry(model, 0);
    if (sPose < 0) {
        return;
    }
    if (anim != NULL && anim[0] != '\0') {
        animPoseSetAnim(sPose, anim, 1);
    }
    animPoseSetMaterialFlagOn(sPose, ANIM_MATERIAL_FLAG_NO_BLEND | ANIM_MATERIAL_FLAG_NO_BLEND2);
    sShowAt = 0;
    sShowStart = gp != NULL ? (unsigned)gp->retraceCount : 0;
    memcpy(sPoseBb, bb, sizeof(bb));
    sPoseOf = sAt[sLog];
    sPoseLog = sLog;
}

static void pageLog(void) {
    const Entry* e;
    if (sAt[sLog] < 0 || sAt[sLog] >= sEntries || (sLogged == sLog * 1000 + sAt[sLog])) {
        return;
    }
    sLogged = sLog * 1000 + sAt[sLog];
    e = &sEntry[sAt[sLog]];
    LOG("%s page %d/%d: %s, met %d, tattled %d, model %s", kLogName[sLog], sAt[sLog] + 1, sEntries, englishOf(e),
        entryMet(e), entryTattled(e), sPose >= 0 ? animPoseGetAnimBaseDataPtr(sPose)->fileName : "none");
}

int portTattleSisterCurrent(void) {
    return sLog;
}

void portTattleSisterOpen(struct WindowWork* wp, int log) {
    int i, met = 0;
    (void)wp;
    sLog = log >= 0 && log < PORT_TATTLE_SISTER_LOGS ? log : PORT_TATTLE_SISTER_SPM;
    sOpen = 1;
    sLogged = -1;
    entriesMake(sLog);
    if (sAt[sLog] >= sEntries) {
        sAt[sLog] = 0;
    }
    for (i = 0; i < sEntries; i++) {
        met += entryMet(&sEntry[i]);
    }
    LOG("%s log: %d entries, %d met", kLogName[sLog], sEntries, met);
}

void portTattleSisterClose(void) {
    if (sOpen || sPose >= 0) {
        poseStillOurs();
        poseLetGo();
    }
    sOpen = 0;
}

static void help(WindowWork* wp) {
    winMsgEntry(wp, 0, "pc_menu_tsister", NULL);
}

int portTattleSisterMain(struct WindowWork* wp) {
    int n;
    if (!sOpen) {
        portTattleSisterOpen(wp, sLog);
    }
    entriesMake(sLog);
    n = sEntries;
    if (wp->buttonTrg & PAD_BUTTON_START) {
        portTattleSisterClose();
        return -2;
    }
    if (wp->buttonTrg & PAD_BUTTON_B) {
        psndSFXOn(SFX_NAME_WORD(0x20013));
        portTattleSisterClose();
        return -1;
    }
    {
        /* a click or tap on one of the book's pages: that way (as the Card players book) */
        f32 gx, gy;
        if (sBookDrawn != 0 && gp != NULL && (unsigned)gp->retraceCount - sBookDrawn < 4u &&
            portMenuPoint(&gx, &gy) == 1 && gy <= sBookY + 10.0f && gy >= sBookY - PAGE_BOTTOM) {
            LOG("a tap at (%.0f, %.0f): the %s page", gx, gy, gx >= sBookX + kPageX[1] - 10.0f ? "right" : "left");
            if (gx >= sBookX + kPageX[0] - 10.0f && gx <= sBookX + kPageX[0] + PAGE_W + 10.0f) {
                wp->dirRep |= DEMO_STICK_LEFT;
            } else if (gx >= sBookX + kPageX[1] - 10.0f && gx <= sBookX + kPageX[1] + PAGE_W + 10.0f) {
                wp->dirRep |= DEMO_STICK_RIGHT;
            }
        }
    }
    if ((wp->buttonRep & PAD_TRIGGER_R) || (wp->dirRep & (DEMO_STICK_RIGHT | DEMO_STICK_DOWN))) {
        if (sAt[sLog] + 1 < n) {
            sAt[sLog]++;
            psndSFXOn(SFX_NAME_WORD(0x20035));
        }
    } else if ((wp->buttonRep & PAD_TRIGGER_L) || (wp->dirRep & (DEMO_STICK_LEFT | DEMO_STICK_UP))) {
        if (sAt[sLog] > 0) {
            sAt[sLog]--;
            psndSFXOn(SFX_NAME_WORD(0x20035));
        }
    }
    poseTake();
    pageLog();
    wp->helpTgtX = BOOK_DX - 112.0f;
    wp->helpTgtY = BOOK_DY - 208.0f;
    help(wp);
    return 0;
}

int portTattleSisterPageAt(int side, float* gx, float* gy) {
    if (!sOpen || sBookDrawn == 0 || side < 0 || side > 1) {
        return 0;
    }
    *gx = sBookX + kPageX[side] + PAGE_W / 2.0f;
    *gy = sBookY - PAGE_BOTTOM / 2.0f;
    return 1;
}

/* --- drawing -------------------------------------------------------------------- */

static void textAt(f32 x, f32 y, f32 scale, f32 room, GXColor c, const char* text) {
    const f32 full = (f32)FontGetMessageWidth(text);
    const f32 sx = full * scale > room ? room / full : scale;
    winFontInit();
    winFontSet((Vec){x, y, 0.0f}, (Vec){sx, portTextFitHeight(sx, scale), portTextFitHeight(sx, scale)}, c, "%s",
               text);
}

static void centredText(f32 cx, f32 y, f32 scale, f32 room, GXColor c, const char* text) {
    const f32 full = (f32)FontGetMessageWidth(text);
    const f32 sx = full * scale > room ? room / full : scale;
    textAt(cx - full * sx / 2.0f, y, scale, room, c, text);
}

/* a letter's bytes in the game's text: the JP release's Shift-JIS (two for a lead byte), else UTF-8 (the languages
 * the bundled fonts draw) where its bytes make a letter, else one (the US and EU releases' Latin-1) */
static int letterLen(const char* p) {
    const unsigned char c = (unsigned char)p[0];
    if (c < 0x80) {
        return 1;
    }
    if (PORT_GAME_ID[3] == 'J') {
        return ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) && p[1] != '\0' ? 2 : 1;
    }
    if (c >= 0xC2 && c < 0xE0 && ((unsigned char)p[1] & 0xC0) == 0x80) {
        return 2;
    }
    if (c >= 0xE0 && c < 0xF0 && ((unsigned char)p[1] & 0xC0) == 0x80 && ((unsigned char)p[2] & 0xC0) == 0x80) {
        return 3;
    }
    if (c >= 0xF0 && c < 0xF5 && ((unsigned char)p[1] & 0xC0) == 0x80 && ((unsigned char)p[2] & 0xC0) == 0x80 &&
        ((unsigned char)p[3] & 0xC0) == 0x80) {
        return 4;
    }
    return 1;
}

/* a letter a line may break after on its own (kana, kanji, hangul, a full-width space: no spaces between words) */
static int letterBreaks(const char* p, int len) {
    return PORT_GAME_ID[3] == 'J' ? len == 2 : len >= 3;
}

/* a name on two lines (tattle_sisters.h): broken where its longer line is shortest (at a space, or between letters
 * of a language written without spaces); 0 if it has nowhere to break */
int portTattleSisterSplit(const char* text, char* first, char* second, int size) {
    const char* p = text;
    int best = -1, skip = 0;
    f32 bestW = 0.0f;
    if (text == NULL || size <= 1) {
        return 0;
    }
    while (*p != '\0') {
        const int len = letterLen(p);
        const int at = (int)(p - text);
        int cut = -1, gap = 0;
        if (*p == ' ' && at > 0) {
            cut = at;
            gap = 1;
        } else if (letterBreaks(p, len) && p[len] != '\0') {
            cut = at + len;
        }
        if (cut > 0 && cut < size && (int)strlen(text + cut + gap) < size && text[cut + gap] != '\0') {
            f32 w1, w2;
            snprintf(first, (size_t)size, "%.*s", cut, text);
            snprintf(second, (size_t)size, "%s", text + cut + gap);
            w1 = (f32)FontGetMessageWidth(first);
            w2 = (f32)FontGetMessageWidth(second);
            if (w2 > w1) {
                w1 = w2;
            }
            if (best < 0 || w1 < bestW) {
                best = cut;
                bestW = w1;
                skip = gap;
            }
        }
        p += len;
    }
    if (best < 0) {
        return 0;
    }
    snprintf(first, (size_t)size, "%.*s", best, text);
    snprintf(second, (size_t)size, "%s", text + best + skip);
    return 1;
}

/* text broken to fit width at scale (between words, or between letters of a language written without spaces), a new
 * line at each line break (its pages), a row 19 units at 0.62; drawn when draw is set; the rows it takes */
static int layout(f32 x, f32 y, f32 scale, f32 width, GXColor c, const char* text, int draw) {
    char line[320], word[160];
    int n = 0, rows = 0;
    const char* s = text;
    const f32 rowH = 19.0f * scale / 0.62f;
    line[0] = '\0';
    while (*s != '\0') {
        int w = 0, brk = 0, space = 0, len;
        while (*s == ' ' || *s == '\n') {
            brk |= *s == '\n';
            space |= *s == ' ';
            s++;
        }
        if (brk && n > 0) {
            if (draw && rows < LINES * 2) {
                textAt(x, y - rowH * (f32)rows, scale, width, c, line);
            }
            rows++;
            line[0] = '\0';
            n = 0;
        }
        if (*s == '\0') {
            break;
        }
        len = letterLen(s);
        if (letterBreaks(s, len)) {
            memcpy(word, s, (size_t)len);
            w = len;
            s += len;
        } else {
            while (*s != '\0' && *s != ' ' && *s != '\n') {
                len = letterLen(s);
                if (letterBreaks(s, len) || w + len + 1 >= (int)sizeof(word)) {
                    break;
                }
                memcpy(word + w, s, (size_t)len);
                w += len;
                s += len;
            }
            if (w == 0) { /* (a word longer than the buffer: on from where it stopped) */
                memcpy(word, s, (size_t)len);
                w = len;
                s += len;
            }
        }
        word[w] = '\0';
        {
            char test[sizeof(line) + sizeof(word) + 2];
            snprintf(test, sizeof(test), n > 0 && space ? "%s %s" : "%s%s", line, word);
            if (n > 0 && ((f32)FontGetMessageWidth(test) * scale > width || strlen(test) >= sizeof(line))) {
                if (draw && rows < LINES * 2) {
                    textAt(x, y - rowH * (f32)rows, scale, width, c, line);
                }
                rows++;
                snprintf(line, sizeof(line), "%s", word);
            } else {
                snprintf(line, sizeof(line), "%s", test);
            }
            n = (int)strlen(line);
        }
    }
    if (n > 0) {
        if (draw && rows < LINES * 2) {
            textAt(x, y - rowH * (f32)rows, scale, width, c, line);
        }
        rows++;
    }
    return rows;
}

/* at scale, or smaller until it all fits the page (a long Tattle whole rather than cut off) */
static void wrapped(f32 x, f32 y, f32 scale, f32 width, GXColor c, const char* text) {
    const f32 height = 19.0f * (f32)LINES;
    f32 s = scale;
    while (s > 0.42f && (f32)layout(x, y, s, width, c, text, 0) * 19.0f * s / 0.62f > height) {
        s -= 0.02f;
    }
    layout(x, y, s, width, c, text, 1);
}

static void modelDraw(WindowWork* wp, f32 cx, f32 feetY) {
    AnimData* anim;
    const AnimationPoseData* base;
    float lo[3], hi[3], h, w, fit, shift = 0.0f;
    Mtx m, sc;
    int k;
    poseStillOurs();
    if (sPose < 0) {
        return;
    }
    anim = animPoseGetAnimDataPtr(sPose);
    base = animPoseGetAnimBaseDataPtr(sPose);
    if (sShowCount > 0 && gp != NULL) {
        /* its clips in turn: each for its frames (looped), or once through; then the next */
        const s32 len = anim != NULL && anim->loopInfo != NULL && anim->loopInfo[2] > 0 ? (s32)anim->loopInfo[2] : 1;
        s32 t = (s32)((unsigned)gp->retraceCount - sShowStart);
        if (t >= (sShowFrames[sShowAt] > 0 ? sShowFrames[sShowAt] : len)) {
            sShowAt = (sShowAt + 1) % sShowCount;
            sShowStart = (unsigned)gp->retraceCount;
            t = 0;
            animPoseSetAnim(sPose, sShow[sShowAt], 1);
            anim = animPoseGetAnimDataPtr(sPose);
            LOG("%s plays %s", englishOf(&sEntry[sAt[sLog]]), sShow[sShowAt]);
        } else if (anim != NULL && anim->loopInfo != NULL && anim->loopInfo[2] > 0) {
            animPoseSetLocalTime(sPose, (float)(sShowFrames[sShowAt] > 0 ? t % len : (t < len ? t : len - 1)));
        }
    } else if (anim != NULL && anim->loopInfo != NULL && anim->loopInfo[2] > 0) {
        animPoseSetLocalTime(sPose, (float)(gp->retraceCount % (s32)anim->loopInfo[2]));
    }
    animPoseMain(sPose);
    /* its box: the one its feature measured (a boss whose file's box isn't what's drawn: its own), else its file's */
    for (k = 0; k < 3; k++) {
        lo[k] = sPoseBb[k];
        hi[k] = sPoseBb[3 + k];
    }
    if (hi[1] - lo[1] < 1.0f && base != NULL) {
        lo[0] = base->bboxMin.x, lo[1] = base->bboxMin.y, lo[2] = base->bboxMin.z;
        hi[0] = base->bboxMax.x, hi[1] = base->bboxMax.y, hi[2] = base->bboxMax.z;
    }
    h = hi[1] - lo[1];
    w = hi[0] - lo[0];
    fit = FIT_MAX;
    if (h > 1.0f && ROOM_H / h < fit) {
        fit = ROOM_H / h;
    }
    if (w > 1.0f && ROOM_W / w < fit) {
        fit = ROOM_W / w;
    }
    if (sPoseLoose >= 0) {
        fit *= kLoose[sPoseLoose].grow;
        w /= kLoose[sPoseLoose].grow;
        shift = kLoose[sPoseLoose].right;
    }
    {
        /* (its shadow as wide as it is drawn: at the fit alone a Goomba stood on a shadow three times its width) */
        float k = w > 1.0f ? fit * w / 40.0f : 1.0f;
        k = k < 0.5f ? 0.5f : k > 3.0f ? 3.0f : k;
        winKageGX(wp, (GXColor){0x00, 0x00, 0x00, 0x60}, cx, feetY, 0.0f, k);
    }
    PSMTXTrans(m, cx - shift - (lo[0] + hi[0]) / 2.0f * fit, feetY - lo[1] * fit, 0.0f);
    PSMTXScale(sc, fit, fit, fit);
    PSMTXConcat(m, sc, m);
    winZClear();
    animPosePeraOff(sPose);
    animPoseDrawMtx(sPose, m, 1, 0.0f, 1.0f);
    animPoseDrawMtx(sPose, m, 2, 0.0f, 1.0f);
    animPoseDrawMtx(sPose, m, 3, 0.0f, 1.0f);
    animPosePeraOn(sPose);
}

void portTattleSisterDisp(struct WindowWork* wp, float x, float y) {
    const GXColor black = {0x00, 0x00, 0x00, 0xFF};
    const GXColor white = {0xFF, 0xFF, 0xFF, 0xFF};
    const GXColor ink = {0x20, 0x18, 0x10, 0xFF};
    const GXColor head = {0x90, 0x28, 0x20, 0xFF};
    const f32 bx = x + BOOK_DX, by = y + BOOK_DY;
    const u32 seed = portRandState();
    const int n = sEntries;
    const int at = sAt[sLog];
    char buf[1600], name[64], key[96];
    int i, met = 0;
    winBookGX(wp, 1, bx, by);
    sBookX = bx;
    sBookY = by;
    sBookDrawn = gp != NULL ? (unsigned)gp->retraceCount : 0;
    for (i = 0; i < n; i++) {
        met += entryMet(&sEntry[i]);
    }
    winKirinukiGX(wp, 0, bx - 110.0f, by - 160.0f, 100.0f, 70.0f * SHORT_GROW);
    {
        /* its name over the count: one line while it reads at its size or a little narrowed; a longer one on two
           lines, the count closer under them (review F11: "Super Paper Mario" narrowed to under half at 0.7, too
           small to read) */
        const char* title = portTrGame(kLogName[sLog]);
        char one[64], two[64];
        if ((f32)FontGetMessageWidth(title) * 0.7f * SHORT_GROW * 0.8f > 88.0f &&
            portTattleSisterSplit(title, one, two, (int)sizeof(one))) {
            centredText(bx - 60.0f, by - 164.0f, 0.58f * SHORT_GROW, 88.0f, black, one);
            centredText(bx - 60.0f, by - 164.0f - 13.0f * SHORT_GROW, 0.58f * SHORT_GROW, 88.0f, black, two);
            snprintf(buf, sizeof(buf), portTrGame("%d met"), met);
            centredText(bx - 60.0f, by - 164.0f - 28.0f * SHORT_GROW, 0.55f * SHORT_GROW, 88.0f, black, buf);
            snprintf(buf, sizeof(buf), "%d/%d", n > 0 ? at + 1 : 0, n);
            centredText(bx - 60.0f, by - 164.0f - 43.0f * SHORT_GROW, 0.6f * SHORT_GROW, 88.0f, black, buf);
        } else {
            centredText(bx - 60.0f, by - 166.0f, 0.7f * SHORT_GROW, 88.0f, black, title);
            snprintf(buf, sizeof(buf), portTrGame("%d met"), met);
            centredText(bx - 60.0f, by - 166.0f - 18.0f * SHORT_GROW, 0.6f * SHORT_GROW, 88.0f, black, buf);
            snprintf(buf, sizeof(buf), "%d/%d", n > 0 ? at + 1 : 0, n);
            centredText(bx - 60.0f, by - 166.0f - 36.0f * SHORT_GROW, 0.65f * SHORT_GROW, 88.0f, black, buf);
        }
    }
    if (at >= 0 && at < n) {
        const Entry* e = &sEntry[at];
        const f32 lx = bx + kPageX[0], rx = bx + kPageX[1];
        const int seen = entryMet(e), tattled = entryTattled(e);
        if (seen) {
            nameOf(e, name, (int)sizeof(name));
        } else {
            snprintf(name, sizeof(name), "?");
        }
        centredText(lx + PAGE_W / 2.0f, by - 16.0f, 0.8f * GROW, PAGE_W, head, name);
        if (seen) {
            /* Defeat counts (port/include/port/tlog_ledger.h): at 100, the model's room in a gold frame */
            portTlogPageFrame(wp, entryKey(e, key, (int)sizeof(key)), lx + 6.0f, by - 26.0f, PAGE_W - 12.0f, 138.0f);
            modelDraw(wp, lx + PAGE_W / 2.0f, by - FEET);
        } else {
            centredText(lx + PAGE_W / 2.0f, by - 70.0f, 2.4f, PAGE_W, (GXColor){0x90, 0x80, 0x70, 0xFF}, "?");
        }
        snprintf(buf, sizeof(buf), portTrGame("No. %d"), at + 1);
        textAt(lx, by - 166.0f, 0.62f * SHORT_GROW, PAGE_W, ink, buf);
        if (tattled) {
            snprintf(buf, sizeof(buf), portTrGame("Max HP %d"), hpOf(e));
            textAt(lx, by - 166.0f - 19.0f * SHORT_GROW, 0.62f * SHORT_GROW, PAGE_W, ink, buf);
        }
        if (seen) {
            whatOf(e, buf, (int)sizeof(buf));
            textAt(lx, by - 166.0f - 38.0f * SHORT_GROW, 0.62f * SHORT_GROW, PAGE_W, ink, buf);
            if (portTlogPageLine(entryKey(e, key, (int)sizeof(key)), buf, (int)sizeof(buf)) != NULL) {
                textAt(lx, by - 166.0f - 57.0f * SHORT_GROW, 0.62f * SHORT_GROW, PAGE_W, ink, buf); /* (Defeat counts) */
            }
        }
        tattleOf(e, buf, (int)sizeof(buf));
        wrapped(rx + 4.0f, by - 22.0f, 0.62f * GROW, PAGE_W - 14.0f, ink, buf);
    }
    if (at > 0) {
        winTexInit(*wp->res->data);
        winTexSet(0x17, (Vec){portUiBookArrowsX(bx, by), 18.0f + by, 0.0f}, (Vec){-1.0f, -1.0f, -1.0f}, white);
        winIconInit();
        winIconSet(ICON_07E, (Vec){portUiBookArrowsX(bx, by), by, 0.0f}, (Vec){0.6f, 0.6f, 0.6f}, white);
    }
    if (at < n - 1) {
        winTexInit(*wp->res->data);
        winTexSet(0x17, (Vec){portUiBookArrowsX(bx, by), (by - 15.0f) - 240.0f, 0.0f}, (Vec){1.0f, 1.0f, 1.0f},
                  white);
        winIconInit();
        winIconSet(ICON_080, (Vec){portUiBookArrowsX(bx, by), by - 240.0f, 0.0f}, (Vec){0.6f, 0.6f, 0.6f}, white);
    }
    portRandSetState(seed);
}

const char* portTattleSisterMsg(const char* tag) {
    static char sHelp[320];
    if (strncmp(tag, "pc_menu_tsister", 15) != 0) {
        return NULL;
    }
    portPauseWrap(portTrGame("{L}{R}: turn the page."), sHelp, sizeof(sHelp));
    return sHelp;
}
