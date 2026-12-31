/* Native test: what watches the file's story, partners, stars and coins for a change (legend_mode_pc.c's mark,
 * seals_aurora.c's seals, the Scrapbook, luigi_rank_pc.c's rank-ups, rando_finds_pc.c's row of the seed; the real code)
 * looks away while a visit, a level or a mode lends its own (port/mode_lending.h portGameLends). A Legend file that went
 * to see Peach's room lost its mark for good, a seal's rules held for chapters were gone after a visit or one raid, the
 * Scrapbook had pictures of a raid's partners joining and of bosses not met yet, and Blooey was "now Super rank!" at
 * home. What is ready to try (discover_pc.c) was said by a lent story too. The file's own story, partners, stars and
 * coins still do all of it. */
#include "port/discover.h"
#include "port/achievements.h"
#include "port/gameplus.h"
#include "port/haven_rivals.h"
#include "port/legend_mode.h"
#include "port/luigi_rank.h"
#include "port/members.h"
#include "port/mode_lending.h"
#include "port/rando_seeds.h"
#include "port/record_file.h"
#include "port/scrapbook.h"
#include "port/seals.h"
#include "port/stats.h"
#include "port/superluigi.h"
#include "battle/battle_monosiri.h"
#include "data/item_data.h"
#include "driver/dispdrv.h"
#include "driver/seqdrv.h"
#include "evt/evt_story.h"
#include "manager/evtmgr.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include <aurora/picture.h>
#include <SDL3/SDL_surface.h>
#include <stdio.h>
#include <string.h>

static GlobalWork sGp;
GlobalWork* gp = &sGp;
static PouchData sPouch;
PouchData* pouchGetPtr(void) { return &sPouch; }
SequenceType seqGetSeq(void) { return SEQ_GAME; }
static int sStory, sMode, sVisit, sDifficulty = PORT_LEGEND_DIFFICULTY;
int gPortStoryScriptWrites, gPortStoryScriptValue;
s32 swByteGet(s32 id) { return id == 0 ? sStory : 0; }
int portModeLending(void) { return sMode; }
int portSpecialLending(void) { return sVisit; }

/* the file: file 1, no new game begun but the first, no open world; its records are written nowhere */
int portFileInPlay(void) { return 1; }
int portFileNewGameOnce(int* seen) { const int first = *seen == 0; *seen = 1; return first; }
int portOpenOn(void) { return 0; }
int portReplayActive(void) { return 0; }
int portReplayApart(void) { return 0; }
int portStateSyncCopyHeld(void) { return 0; }
const char* portPracticeUserDir(void) { return "none"; }
int portMkdir(const char* path) { (void)path; return -1; }
void portRecordSetAside(const char* path, const char* what) { (void)path, (void)what; }
/* (but the Scrapbook's book, in the folder the test runs in) */
#define BOOK "lent_story_test_book.txt"
FILE* portRecordOpen(const char* path, const char* name, const char* what, char* other, size_t cap, PortRecordAgain again) {
    (void)name, (void)what, (void)other, (void)cap, (void)again;
    return strstr(path, "book.txt") != NULL ? fopen(BOOK, "r") : NULL;
}
int portRecordHeld(const char* path) { (void)path; return 0; }
FILE* portRecordWriteOpen(const char* path) { return strstr(path, "book.txt") != NULL ? fopen(BOOK, "w") : NULL; }
int portRecordWriteClose(FILE* f, const char* path, int quick) { (void)path, (void)quick; return fclose(f) == 0; }
void portRecordOwed(void (*again)(void)) { (void)again; }
FILE* portFopen(const char* path, const char* mode) { (void)path, (void)mode; return NULL; }
int portStoryMomentReached(int story) { return sStory >= story; }
int portOpenChapterBegun(int chapter) { (void)chapter; return 0; }
u32 VIGetRetraceCount(void) { return 0; }

/* the stats' (stats_pc.c, the real code): nothing kept, no opening, no Wrapped */
FILE* portKeptOpen(const char* path, const char* how, int* read) { (void)path, (void)how; *read = 1; return NULL; }
int portGameOpening(void) { return 0; }
void portWrappedFrame(void) {}
void portWrappedFileLoaded(void) {}
int portFileNewGame(void) { return 0; }

/* the Scrapbook's: the field free and steady, a picture taken as it is asked for */
static int sPictures;
static u32 sStars; /* (the pouch's Crystal Stars, by their place in the list of items) */
s32 pouchCheckItem(u32 item) { return item >= ITEM_DIAMOND_STAR && item <= ITEM_CRYSTAL_STAR && (sStars >> (item - ITEM_DIAMOND_STAR) & 1); }
s32 marioGetPartyId(void) { return -1; }
s32 marioChkCtrl(void) { return 1; }
s32 marioChkKey(void) { return 1; }
u32 marioStGetSystemLevel(void) { return 0; }
static MarioWork sMario;
MarioWork* marioGetPtr(void) { return &sMario; }
char* pouchGetYoshiName(void) { return "Yoshi"; }
int portPathKind(const char* path) { (void)path; return 0; }
int (*gPortFileElsewhere)(int op, const char* path, char* out, size_t size);
int aurora_capture_picture(AuroraPictureCallback callback, void* user) {
    static unsigned char sShown[64 * 48 * 4];
    memset(sShown, 0x80, sizeof(sShown));
    callback(user, sShown, 64, 48);
    return 1;
}
SDL_Surface* SDL_CreateSurfaceFrom(int w, int h, int format, void* pixels, int pitch) {
    static SDL_Surface sPic;
    (void)w, (void)h, (void)format, (void)pixels, (void)pitch;
    return &sPic;
}
bool SDL_SavePNG(SDL_Surface* s, const char* path) { (void)s, (void)path; sPictures++; return true; }
void SDL_DestroySurface(SDL_Surface* s) { (void)s; }
void portUiPostNoticeIcon(const char* id, int at, int flags, int icon, const char* text) {
    (void)id, (void)at, (void)flags, (void)icon, (void)text;
}
ItemData itemDataTable[ITEM_TYPE_MAX];
float portUiGameScaleK(float base, float most) { (void)most; return base; }
void dispEntry(CameraId camId, f32 order, s32 mode, DispCallback callback, void* param) {
    (void)camId, (void)order, (void)mode, (void)callback, (void)param; /* (a chapter's card: not drawn) */
}
int portAchievementToastsPending(void) { return 0; }
void portMenuTapZone(float x0, float y0, float x1, float y1) { (void)x0, (void)y0, (void)x1, (void)y1; }
int portMenuTapPeek(float* x, float* y) { *x = 0.0f, *y = 100.0f; return 1; } /* (and put away by a tap) */
void portMenuTapTake(void) {}

/* Luigi's Blooey with Mario; his rank is in the save's flags, which come home with the story */
static int sRank, sTold;
int portLuigiPartnersSetting(void) { return 1; }
int portStateSyncCoopGuest(void) { return 0; }
int portPm64JoinHeld(void) { return 0; }
int portMemberOfLuigi(int f) { return f == 1 ? 29 : PORT_MEMBER_NONE; }
int portMemberJoined(int m) { return m == 29; }
int portMemberRank(int m) { (void)m; return sRank; }
void portMemberSetRank(int m, int rank) { (void)m; sRank = rank; }
int portStoryReached(int story) { return sStory >= story; }
const char* portSlFriendName(int f) { (void)f; return "Blooey"; }
const char* portTrMessage(const char* english) { return english; }
const char* portGameLayout(const char* text, int wide, int lines) { (void)wide, (void)lines; return text; }
int portModsSetMessage(const char* tag, const char* text) { (void)tag, (void)text; return 1; }
EventEntry* evtEntry(void* code, u8 priority, u8 flags) { (void)code, (void)priority, (void)flags; sTold++; return NULL; }

/* a randomizer's file: its row in the list of the seeds played, as last written */
static PortRandoPlayed sRow;
const char* portRandoPlayedLink(int* open) { *open = 0; return "seed"; }
void portRandoPlayedNote(const PortRandoPlayed* now) { sRow = *now; }
int portRandoNewFinds(long long* items, int* kinds, int max) { (void)items, (void)kinds, (void)max; return 0; }
void portRandoFindsForget(void) {}
int portOpenShineGoalCheck(void) { return 0; }
void portRandoFindsFrame(void);

/* lent_story_book.c */
struct WindowWork;
void portScrapbookJournalOpen(struct WindowWork* wp);
int bookLeaves(void);
int bookReached(void);
int bookSpent(void);
long long bookFrames(int c);

/* the settings: Legend, and No badges, which rests while a pouch is lent (run_rules_pc.c rule) */
int portLabOn(const char* lab) { (void)lab; return 1; }
int* portSettingsDeclare(const char* key, int value, int min, int max) {
    static int sOn = 1;
    (void)key, (void)value, (void)min, (void)max;
    return &sOn;
}
int portDifficultyOverridden(void) { return 0; }
int portGameplus(const char* key) { return strcmp(key, "difficulty") == 0 ? sDifficulty : 0; }
int portChallenge(const char* key) { (void)key; return 0; }
int portHardcoreActive(void) { return 0; }
int portRunRulesNoLevels(void) { return 0; }
int portRunRulesOnePartner(void) { return 0; }
int portRunRulesNoBadges(void) { return !((sMode | sVisit) & PORT_LEND_POUCH); }
int portRunRulesPermadeath(void) { return 0; }
int portRunRulesLuigi(void) { return 0; }

/* the notices, their words, and what is earned */
int winCheck(void) { return 0; }
s32 fadeIsFinish(void) { return 1; }
const char* msgSearch(const char* tag) { return tag; }
const char* portTrGame(const char* english) { return english; }
static int sLess; /* a seal's notice without No badges */
void portUiPostNotice(const char* id, int at, unsigned flags, const char* text) {
    (void)at, (void)flags;
    sLess |= strcmp(id, "challenge-seal") == 0 && strstr(text, "No badges") == NULL;
}
TattleEntry* battleGetUnitMonosiriPtr(s32 kind) { (void)kind; return NULL; }
void portAchievementCounterMax(const char* key, int value) { (void)key, (void)value; }
static int sSealed;
void portAchievementCounterBit(const char* key, int bit) {
    if (strcmp(key, "seal_chapters") == 0) {
        sSealed |= 1 << bit;
    }
}
static void (*sFrame[3])(void); /* the seals', the Scrapbook's, the ranks' */
static int sFrames;
void portModHostAddHook(int post, int slot, void* fn) { (void)post, (void)slot; sFrame[sFrames++] = (void (*)(void))fn; }

/* the things to try (discover_pc.c): no other game linked, no friend here, a menu up (no notice is shown) */
int portLuigiPartnersAlias(void) { return 0; }
void portLuigiTraceVariant(void) {}
int portLabStashed(const char* lab) { (void)lab; return 0; }
int portBrothersOn(void) { return 0; }
int portCoopPlayers(void) { return 1; }
int portStateSyncOn(void) { return 0; }
int portPm64Linked(void) { return 0; }
int portSpmLinked(void) { return 0; }
int portSsOn(void) { return 0; }
int portRemakeLookAvailable(void) { return 0; }
int portMoreMusicAnyFiles(void) { return 0; }
int portTravelOn(void) { return 0; }
int* portSettingsFind(const char* key) { (void)key; return NULL; }
void portDiscoverPoll(void) {}
int portMenuLayerOn(int layer) { (void)layer; return 1; }
void portBgReplace(const char* path, const char* data, size_t size) { (void)path, (void)data, (void)size; }

static int sChecks, sFailed;
static void want(const char* when, const char* what, int got, int wanted) {
    sChecks++;
    if (got != wanted) {
        printf("lent_story_test: FAILED: %s: %s: %d, not %d\n", when, what, got, wanted);
        sFailed++;
    }
}
static void frames(int n) {
    int i;
    while (n-- > 0) {
        portStatsFrame();
        gp->retraceLocalTime += 1000000;
        portLegendModeFrame();
        portRandoFindsFrame();
        for (i = 0; i < sFrames; i++) {
            sFrame[i]();
        }
    }
}
static void script(int story) { /* a script of the game's writes the story */
    sStory = story;
    gPortStoryScriptWrites++;
    gPortStoryScriptValue = story;
    frames(2);
}
/* the things to try the story or a partner makes ready, told as such by now */
static int things(void) {
    static const char* const kIds[] = {"after_story", "champ_pass", "directors_cut", "chapters2", "curtain_call",
                                       "stick_spin", "partner_wheel", "parlor_league", "chapter_boards",
                                       "wheel_abilities"};
    int i, n = 0;
    for (i = 0; i < 300; i++) {
        portDiscoverFrame(); /* (its poll: about every second) */
    }
    if (sStory >= STORY_STG2_44_FINDING_DON_PIANTA) {
        portDiscoverReady("parlor_league"); /* (parlor_league_aurora.c says it itself) */
    }
    if (sStory >= STORY_STG9_02_RETURN_TO_ROGUEPORT) {
        portDiscoverReady("chapter_boards"); /* (side_jobs_aurora.c) */
    }
    if (sPouch.partyData[1].flags & sPouch.partyData[2].flags & POUCH_PARTY_FLAG_JOINED) {
        portDiscoverReady("wheel_abilities"); /* (explore_aids_pc.c) */
    }
    for (i = 0; i < (int)(sizeof(kIds) / sizeof(kIds[0])); i++) {
        n += portDiscoverIsReady(portDiscoverFind(kIds[i]));
    }
    return n;
}

/* the story and the pouch lent for a while, then the file's own again */
static void lent(int* who, int what, int story) {
    const int own = sStory, rank = sRank, row = sRow.chapters * 10 + sRow.stars;
    const PouchData pouch = sPouch;
    const u32 stars = sStars;
    int i;
    *who = what;
    sStory = story;
    sPouch.coins = 0; /* (a run's purse) */
    sPouch.hammerLevel = 3;
    sStars = 0x7F;
    sPouch.starPowersObtained = 0xFE;
    for (i = 1; i < 8; i++) {
        sPouch.partyData[i].flags |= POUCH_PARTY_FLAG_JOINED;
    }
    frames(700);
    if (what & PORT_LEND_WORDS) {
        script(story + 1); /* (its room's own script goes on in it) */
    }
    want("lent", "things to try by the lent story, hammer and partners", things(), 0);
    want("lent", "chapters and stars in the seed's row", sRow.chapters * 10 + sRow.stars, row);
    portScrapbookJournalOpen(NULL);
    i = bookLeaves();
    portScrapbookFlush(); /* (the records written out: the settings' work on the save files does) */
    portScrapbookJournalOpen(NULL);
    want("lent", "the file's own pages in the Journal", bookLeaves(), i);
    sStory = own;
    sRank = rank;
    sStars = stars;
    frames(1); /* (the words are back before the mode is over, the pouch with them or after) */
    sPouch = pouch;
    *who = 0;
    frames(700);
}

int main(void) {
    static const struct { const char* name; int* who; int what, story; } kLent[] = {
        {"a visit to Peach's room", &sVisit, PORT_LEND_MAP | PORT_LEND_WORDS | PORT_LEND_POUCH, STORY_STG5_00_LOGBOOK},
        {"a level of the epilogue", &sMode, PORT_LEND_MAP | PORT_LEND_WORDS | PORT_LEND_POUCH, STORY_STG9_02_RETURN_TO_ROGUEPORT},
        {"a raid", &sMode, PORT_LEND_MAP | PORT_LEND_POUCH, -1},
    };
    static const int kEnd[] = {STORY_STG0_END_TO_STAGE_1, STORY_STG1_END_TO_STAGE_2, STORY_STG2_END_TO_GLITZVILLE,
                               STORY_STG3_END_TO_STAGE_4};
    static const int kBegin[] = {STORY_STG1_00_PETAL_MEADOWS, STORY_STG2_00_BOGGLY_WOODS, STORY_STG3_00_WELCOME_TO_GLITZVILLE};
    int i;
    gp->lastSlot = 0;
    sPouch.coins = 500;
    remove(BOOK);
    portStatsFileLoaded();
    portSealsInit();
    portScrapbookInit();
    portLuigiRankRegister();
    frames(2); /* a new game: Legend and No badges from its start */
    want("a new game", "the Legend mark", portLegendModeMark(0, 0), 1);
    for (i = 0; i < 3; i++) {
        const int spent = bookSpent(), pics = sPictures, reached = bookReached();
        const long long here = bookFrames(portStatsChapter(sStory));
        const long long earned = portStatsFile()->v[PORT_STAT_COINS];
        const long long time = portStatsFile()->chapterFrames[portStatsChapter(sStory)];
        lent(kLent[i].who, kLent[i].what, kLent[i].story < 0 ? sStory : kLent[i].story);
        want(kLent[i].name, "the Legend mark after it", portLegendModeMark(0, 1), 1);
        want(kLent[i].name, "a chapter sealed by it", sSealed & ~((1 << i) - 1), 0);
        want(kLent[i].name, "pictures of a lent partner, star or boss", sPictures - pics, 0);
        want(kLent[i].name, "the story the Scrapbook has seen", bookReached(), reached);
        want(kLent[i].name, "coins the chapter spent", bookSpent() - spent, 0);
        want(kLent[i].name, "its time in the file's own chapter", bookFrames(portStatsChapter(sStory)) - here > 1300, 1);
        want(kLent[i].name, "coins earned by it", (int)(portStatsFile()->v[PORT_STAT_COINS] - earned), 0);
        want(kLent[i].name, "its time in the file's stats", portStatsFile()->chapterFrames[portStatsChapter(sStory)] - time > 1300, 1);
        want(kLent[i].name, "Blooey's rank-ups told", sTold, 0);
        sPouch.coins -= 10;
        frames(2);
        script(kEnd[i]);
        want(kLent[i].name, "the seal of the chapter it was in", (sSealed >> i) & 1, 1);
        frames(700);
        want(kLent[i].name, "the chapter's own end in the Scrapbook", sPictures > pics && bookReached() == kEnd[i], 1);
        want(kLent[i].name, "its own coins spent", bookSpent() - spent, 10);
        script(kBegin[i]);
    }
    sPouch.partyData[1].flags |= POUCH_PARTY_FLAG_JOINED;
    i = sPictures;
    frames(100);
    want("a partner of his own", "his picture", sPictures - i, 1);
    script(PORT_HAVEN_AFTER_CH4);
    frames(100);
    want("chapter 4's boss beaten", "Blooey's rank-ups told", sTold, 1);
    frames(3000); /* (every seal's notice shown) */
    want("the seals", "one without the rule that only rested", sLess, 0);
    /* as ever: the story jumped without anyone lending it */
    sStory = STORY_STG5_00_LOGBOOK;
    frames(2);
    want("a story jump", "the Legend mark", portLegendModeMark(0, 1), 0);
    script(STORY_STG5_END_THE_TRAIN_LEAVES);
    want("chapter 5's end", "things to try by his own story and partner", things(), 3);
    want("a story jump", "the seal of the chapter jumped into", (sSealed >> 5) & 1, 0);
    sPouch.partyData[2].flags |= POUCH_PARTY_FLAG_JOINED;
    script(STORY_STG9_02_RETURN_TO_ROGUEPORT);
    want("the epilogue", "things to try by his own story and partners", things(), 9);
    remove(BOOK);
    printf("lent_story_test: %s (%d checks, %d failed)\n", sFailed ? "FAILED" : "ok", sChecks, sFailed);
    return sFailed != 0;
}
