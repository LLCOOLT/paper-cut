/* Challenge seals (port/include/port/seals.h): the setting "challenge_seals", Experimental "challenge_seals".
 *
 * The rules a seal is for (kRules): One-hit KO, No items in battle, Superguards only or no guarding, harder
 * attack commands, a hardcore (one-life) file, and the Hard difficulty (or a custom one at least as hard); the run
 * rules (port/include/port/run_rules.h: no level-ups, one partner only, no badges, partner permadeath, Luigi's challenge). Held:
 * each frame of play the chapter's mask keeps only the rules still on (one turned off, even for a moment, is gone
 * for the rest of that chapter), and the run's mask the same since the new game.
 *
 * At a chapter's end, a boss down, and the story's end (the Shadow Queen beaten), each played (a script wrote the
 * story: a story jump, a warp or a chapter select's setup earns nothing), what is still held is the seal: kept in
 * the file's record (<user>/Seals/<game id>/file<n>.txt, beside the Scrapbook's own), shown with a notice that names
 * the rules, counted into the achievements' counters ("seal_chapters", "seal_bosses": bits; "seal_story"), so the
 * plaques (the trophy room's wall, the Journal's Progress, This file) hold them, and drawn as a chip on the file's
 * card in the file select ("Seals: N").
 *
 * A file loaded part way through a chapter the record didn't see begin (another save of it, a file from before this
 * feature) holds nothing for that chapter: a seal is only for a whole chapter seen played under the rules. A new
 * game (story 0, or another name in the slot) starts a new record. Not for an online guest, nor in a replay. Rule
 * sets shared as codes (the Challenges' editor) set these same rules, so a code shared shares the seals it earns.
 *
 * Tests: $TTYD_SEALS_HELD=<rules mask> takes the file loaded as seen from its chapter's start with those rules. */
#include "port/file_in_play.h"
#include "port/open_world.h"
#include "port/record_file.h"
#include "port/seals.h"
#include "port/achievements.h"
#include "port/discover.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/gameplus.h"
#include "port/hook_list.h"
#include "port/labs.h"
#include "port/mod_host.h"
#include "port/mode_lending.h"
#include "port/playmodes.h"
#include "port/practice.h"
#include "port/replay.h"
#include "port/run_rules.h"
#include "port/scrapbook.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/stats.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "battle/battle_monosiri.h"
#include "battle/battle_unit.h"
#include "data/item_data.h"
#include "driver/fadedrv.h"
#include "driver/msgdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "win/win_main.h"
#include <dolphin/vi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHAPTERS 9 /* the prologue and chapters 1 to 8 */
#define NOTICE_FRAMES 360
#define MAX_NOTICES 4

/* --- the rules --- */

enum {
    R_OHKO,
    R_NO_ITEMS,
    R_GUARD,
    R_COMMANDS,
    R_HARDCORE,
    R_HARD,
    R_NO_LEVELS,
    R_ONE_PARTNER,
    R_NO_BADGES,
    R_PERMADEATH,
    R_LUIGI,
    R_COUNT
};
static const char* const kRuleName[R_COUNT] = {
    "One-hit KO", "No items in battle", "Superguards only", "Harder attack commands", "Hardcore", "Hard",
    "No level-ups", "One partner only", "No badges", "Partner permadeath", "Luigi's challenge",
};

static int sealsOn(void) {
    static int* sKey;
    if (sKey == NULL) {
        sKey = portSettingsDeclare("challenge_seals", 1, 0, 1);
    }
    return portLabOn("challenge_seals") && sKey != NULL && *sKey != 0;
}

static int rulesNow(void) {
    int m = 0, d;
    if (portChallenge("challenge_ohko")) {
        m |= 1 << R_OHKO;
    }
    if (portChallenge("challenge_no_battle_items")) {
        m |= 1 << R_NO_ITEMS;
    }
    if (portChallenge("challenge_guard") > 0) {
        m |= 1 << R_GUARD;
    }
    if (portChallenge("challenge_commands") > 0) {
        m |= 1 << R_COMMANDS;
    }
    if (portHardcoreActive()) {
        m |= 1 << R_HARDCORE;
    }
    if (portRunRulesNoLevels()) {
        m |= 1 << R_NO_LEVELS;
    }
    if (portRunRulesOnePartner()) {
        m |= 1 << R_ONE_PARTNER;
    }
    if (portRunRulesNoBadges()) {
        m |= 1 << R_NO_BADGES;
    }
    if (portRunRulesPermadeath()) {
        m |= 1 << R_PERMADEATH;
    }
    if (portRunRulesLuigi()) {
        m |= 1 << R_LUIGI;
    }
    d = portGameplus("difficulty");
    if (d == 2 || d == 4 /* (Legend) */ || (d == 3 && portGameplus("difficulty_enemy_hp") >= 150 && portGameplus("difficulty_enemy_attack") >= 150)) {
        m |= 1 << R_HARD;
    }
    return m;
}

/* --- the moments --- */

static const short kChapterEnd[CHAPTERS] = {
    STORY_STG0_END_TO_STAGE_1,      STORY_STG1_END_TO_STAGE_2,         STORY_STG2_END_TO_GLITZVILLE,
    STORY_STG3_END_TO_STAGE_4,      STORY_STG4_END_OFF_TO_THE_KEYS,    STORY_STG5_END_THE_TRAIN_LEAVES,
    STORY_STG6_END_ULTRA_HAMMER,    STORY_STG7_END_TO_THE_LAST_DUNGEON, STORY_STG8_END_AFTER_THE_BATTLE,
};

typedef struct Boss {
    short story;
    short unit;
} Boss;
static const Boss kBoss[] = {
    {STORY_STG0_END_TO_STAGE_1, UNIT_BLOOPER},
    {STORY_STG1_17_FATHER_AND_SON_REUNITED, UNIT_HOOKTAIL},
    {STORY_STG2_25_AFTER_THE_BOSS_BATTLE, UNIT_MAGNUS},
    {STORY_STG3_30_NEW_CHAMPION, UNIT_RAWK_HAWK},
    {STORY_STG3_33_PEACH_THE_SECRET_WEAPON, UNIT_MACHO_GRUBBA},
    {STORY_STG4_15_02_BACK_TO_NORMAL, UNIT_DOOPLISS_CHAPTER4_FIGHT2},
    {STORY_STG5_34_KICKED_OFF, UNIT_CORTEZ},
    {STORY_STG5_43_X_NAUTS_RETREAT, UNIT_LORD_CRUMP_CHAPTER5},
    {STORY_STG6_48_01_ARRIVING_AT_POSHLEY, UNIT_SMORG},
    {STORY_STG7_20_LORD_CRUMP_DEFEATED, UNIT_MAGNUS2_0},
    {STORY_STG8_05_STAR_KEY_SLOT, UNIT_GLOOMTAIL},
    {STORY_STG8_16_SHADOW_QUEEN, UNIT_GRODUS},
    {STORY_STG8_END_AFTER_THE_BATTLE, UNIT_SHADOW_QUEEN_DEMON},
};
#define BOSSES ((int)(sizeof(kBoss) / sizeof(kBoss[0])))

/* the chapter whose end comes next at this story (0 the prologue .. 9 past the last end): between one chapter's end
 * and the next one's first scene the next is the one being played toward (a save there keeps what it holds) */
static int endsBefore(int story) {
    int c = 0;
    while (c < CHAPTERS && story >= kChapterEnd[c]) {
        c++;
    }
    return c;
}

/* --- the record --- */

static struct {
    char key[8];   /* "file1".."file4"; "" none read */
    char name[20]; /* the file's player's name */
    int heldChapter, held; /* the chapter seen begun, and the rules held through it so far */
    int run;               /* the rules held since the new game (0: not seen from the start) */
    int open[CHAPTERS];    /* an open-world file: the rules held through each chapter so far, its own story's */
    int chapter[CHAPTERS]; /* each chapter's seal (its rules), 0 none */
    int boss[BOSSES];
    int story;
    int dirty;
} sRec;

static void recPath(const char* key, char* out, size_t size) {
    snprintf(out, size, "%s/Seals/%s/%s.txt", portPracticeUserDir(), PORT_GAME_ID, key);
}

static void recSave(void) {
    char dir[700], path[760];
    FILE* f;
    int i;
    if (sRec.key[0] == '\0' || !sRec.dirty) {
        return;
    }
    snprintf(dir, sizeof(dir), "%s/Seals", portPracticeUserDir());
    portMkdir(dir);
    snprintf(dir, sizeof(dir), "%s/Seals/%s", portPracticeUserDir(), PORT_GAME_ID);
    portMkdir(dir);
    recPath(sRec.key, path, sizeof(path));
    if ((f = portRecordWriteOpen(path)) == NULL) {
        portRecordOwed(recSave);
        return;
    }
    fprintf(f, "# Paper Cut's challenge seals (port/include/port/seals.h)\n");
    fprintf(f, "name=%s\nheld %d %d\nrun %d\nstory %d\n", sRec.name, sRec.heldChapter, sRec.held, sRec.run, sRec.story);
    for (i = 0; i < CHAPTERS && portOpenOn(); i++) {
        fprintf(f, "open %d %d\n", i, sRec.open[i]);
    }
    for (i = 0; i < CHAPTERS; i++) {
        if (sRec.chapter[i] != 0) {
            fprintf(f, "chapter %d %d\n", i, sRec.chapter[i]);
        }
    }
    for (i = 0; i < BOSSES; i++) {
        if (sRec.boss[i] != 0) {
            fprintf(f, "boss %d %d\n", i, sRec.boss[i]);
        }
    }
    if (portRecordWriteClose(f, path, 1)) { /* (with its backup) */
        sRec.dirty = 0;
    } else {
        portRecordOwed(recSave);
    }
}

/* the record of key, for the name, the story where it is now */
static void recLoad(const char* key, const char* name, int story) {
    char path[760], line[160];
    static int sNewSeen;
    int kept = 0;
    FILE* f;
    recSave();
    memset(&sRec, 0, sizeof(sRec));
    sRec.heldChapter = -1;
    snprintf(sRec.key, sizeof(sRec.key), "%s", key);
    snprintf(sRec.name, sizeof(sRec.name), "%s", name);
    recPath(key, path, sizeof(path));
    if (portFileNewGameOnce(&sNewSeen)) {
        portRecordSetAside(path, "seals"); /* (the old one kept as .old) */
    } else if ((f = portRecordOpen(path, name, "seals", NULL, 0, NULL)) == NULL && portRecordHeld(path)) {
        memset(&sRec, 0, sizeof(sRec)); /* (there, and it can't be read now: none yet, asked for again) */
        return;
    } else if (f != NULL) {
        kept = 1;
        while (fgets(line, sizeof(line), f) != NULL) {
            int a, b;
            line[strcspn(line, "\r\n")] = '\0';
            if (sscanf(line, "held %d %d", &a, &b) == 2) {
                sRec.heldChapter = a;
                sRec.held = b;
            } else if (sscanf(line, "run %d", &a) == 1) {
                sRec.run = a;
            } else if (sscanf(line, "story %d", &a) == 1) {
                sRec.story = a;
            } else if (sscanf(line, "open %d %d", &a, &b) == 2 && a >= 0 && a < CHAPTERS) {
                sRec.open[a] = b;
            } else if (sscanf(line, "chapter %d %d", &a, &b) == 2 && a >= 0 && a < CHAPTERS) {
                sRec.chapter[a] = b;
            } else if (sscanf(line, "boss %d %d", &a, &b) == 2 && a >= 0 && a < BOSSES) {
                sRec.boss[a] = b;
            }
        }
        fclose(f);
    }
    if (!kept) {
        /* a new game in the slot, or a file with no record yet: a new record; from its very start, the rules on now */
        const int now = story == 0 ? rulesNow() : 0;
        memset(sRec.chapter, 0, sizeof(sRec.chapter));
        memset(sRec.boss, 0, sizeof(sRec.boss));
        sRec.story = 0;
        sRec.run = now;
        sRec.heldChapter = 0;
        sRec.held = now;
        sRec.open[0] = now;
        printf("[seals] new record for %s (rules %d)\n", key, now);
    }
    if (!portOpenOn() && sRec.heldChapter != endsBefore(story)) {
        /* (a chapter the record didn't see begin: nothing held for it) */
        sRec.heldChapter = endsBefore(story);
        sRec.held = 0;
        sRec.run = 0;
    }
    if (getenv("TTYD_SEALS_HELD") != NULL) {
        /* (tests: a file started part way, taken as seen from its chapter's start with these rules) */
        sRec.held = atoi(getenv("TTYD_SEALS_HELD")) & rulesNow();
        sRec.run = sRec.held;
        for (int c = 0; c < CHAPTERS; c++) {
            sRec.open[c] = sRec.held;
        }
        printf("[seals] tests: held %d from the chapter's start\n", sRec.held);
    }
    sRec.dirty = 1;
    recSave();
    fflush(stdout);
}

/* --- the notice --- */

static char sNotice[MAX_NOTICES][400];
static int sNotices, sNoticeAge;

/* the rules of mask, in the game's encoding, ", " between them */
static void rulesText(int mask, char* out, size_t size) {
    int i;
    out[0] = '\0';
    for (i = 0; i < R_COUNT; i++) {
        if (mask & (1 << i)) {
            const size_t n = strlen(out);
            snprintf(out + n, size - n, "%s%s", n > 0 ? ", " : "", portTrGame(kRuleName[i]));
        }
    }
}

static void notice(const char* what, int mask) {
    char rules[260];
    if (sNotices >= MAX_NOTICES) {
        return;
    }
    rulesText(mask, rules, sizeof(rules));
    snprintf(sNotice[sNotices], sizeof(sNotice[0]), "%s\n%s\n%s", portTrGame("Challenge seal"), what, rules);
    sNotices++;
}

static void noticeFrame(void) {
    if (sNotices == 0) {
        return;
    }
    if (gp == NULL || seqGetSeq() != SEQ_GAME || gp->inBattle || winCheck() || !fadeIsFinish()) {
        if (sNoticeAge > 0) {
            sNoticeAge = NOTICE_FRAMES; /* (a menu or a scene over it: on to the next) */
        } else {
            return;
        }
    }
    if (++sNoticeAge > NOTICE_FRAMES) {
        memmove(&sNotice[0], &sNotice[1], (size_t)(sNotices - 1) * sizeof(sNotice[0]));
        sNotices--;
        sNoticeAge = 0;
        return;
    }
    if (sNoticeAge == 1) {
        printf("[seals] notice: %s\n", sNotice[0]);
        fflush(stdout);
    }
    portUiPostNotice("challenge-seal", PORT_UI_AT_TOP, PORT_UI_TITLED | PORT_UI_SOUND, sNotice[0]);
}

/* --- the frame --- */

static int sKnown, sPrevStory, sWrites;
static unsigned sTick;

static void bossName(int unit, char* out, size_t size) {
    const TattleEntry* t = battleGetUnitMonosiriPtr(unit);
    const char* s = t != NULL && t->enemyTag != NULL ? msgSearch(t->enemyTag) : NULL;
    size_t n = 0;
    while (s != NULL && *s != '\0' && n + 1 < size) { /* (its tags taken out) */
        if (*s == '<') {
            const char* e = strchr(s, '>');
            if (e != NULL) {
                s = e + 1;
                continue;
            }
        }
        out[n++] = *s == '\n' ? ' ' : *s;
        s++;
    }
    out[n] = '\0';
}

static void bossSealed(int i, int held) {
    char what[160], name[64];
    if (held == 0) {
        return;
    }
    sRec.boss[i] = held;
    portAchievementCounterBit("seal_bosses", i);
    bossName(kBoss[i].unit, name, sizeof(name));
    snprintf(what, sizeof(what), portTrGame("%s beaten under the rules"), name);
    notice(what, held);
    printf("[seals] boss %d (unit %d) sealed: rules %d\n", i, kBoss[i].unit, held);
}

/* chapter i's end, held through it by held (0: nothing for it) */
static void chapterSealed(int i, int held) {
    char what[160];
    if (held != 0) {
        sRec.chapter[i] = held;
        portAchievementCounterBit("seal_chapters", i);
        if (i == 0) {
            snprintf(what, sizeof(what), "%s", portTrGame("The prologue sealed"));
        } else {
            snprintf(what, sizeof(what), portTrGame("Chapter %d sealed"), i);
        }
        notice(what, held);
        printf("[seals] chapter %d sealed: rules %d\n", i, held);
        portDiscoverUsed("challenge_seals");
    }
    if (i == CHAPTERS - 1 && sRec.run != 0) {
        sRec.story = sRec.run;
        portAchievementCounterMax("seal_story", 1);
        notice(portTrGame("The whole story sealed"), sRec.run);
        printf("[seals] the story sealed: rules %d\n", sRec.run);
    }
}

static void crossed(int from, int to) {
    int i;
    for (i = 0; i < BOSSES; i++) {
        if (from < kBoss[i].story && to >= kBoss[i].story) {
            bossSealed(i, sRec.held);
        }
    }
    for (i = 0; i < CHAPTERS; i++) {
        if (from < kChapterEnd[i] && to >= kChapterEnd[i]) {
            chapterSealed(i, sRec.heldChapter == i ? sRec.held : 0);
            /* the next chapter begins: held from here, with the rules on now */
            sRec.heldChapter = i + 1;
            sRec.held = rulesNow();
        }
    }
    sRec.dirty = 1;
    recSave();
    fflush(stdout);
}

/* An open-world file (port/open_world.h): each chapter has a story of its own, and GSW 0 reads the room's, so it
 * jumps as Mario walks from one area to another. Here each moment is watched for by its own chapter's story, and the
 * rules are held for every chapter apart: from its first step, wherever Mario goes meanwhile, to its end. */
static void openFrame(int fresh, int played) {
    static unsigned char sBossDone[BOSSES], sEndDone[CHAPTERS];
    const int rules = rulesNow();
    int i;
    for (i = 0; i < CHAPTERS; i++) {
        const int done = portStoryMomentReached(kChapterEnd[i]);
        /* (a chapter not begun yet holds the rules on now, whatever they were before) */
        const int held = done && sEndDone[i] ? 0 : i > 0 && !portOpenChapterBegun(i) ? rules : sRec.open[i] & rules;
        if (!done && held != sRec.open[i]) {
            sRec.open[i] = held;
            sRec.dirty = 1;
        }
    }
    if ((sRec.run & ~rules) != 0) {
        sRec.run &= rules;
        sRec.dirty = 1;
    }
    for (i = 0; i < BOSSES; i++) {
        const int done = portStoryMomentReached(kBoss[i].story);
        if (done && !fresh && !sBossDone[i] && played) {
            bossSealed(i, sRec.open[endsBefore(kBoss[i].story - 1)]);
            sRec.dirty = 1;
        }
        sBossDone[i] = (unsigned char)(done || (!fresh && sBossDone[i]));
    }
    for (i = 0; i < CHAPTERS; i++) {
        const int done = portStoryMomentReached(kChapterEnd[i]);
        if (done && !fresh && !sEndDone[i] && played) {
            chapterSealed(i, sRec.open[i]);
            sRec.dirty = 1;
        }
        sEndDone[i] = (unsigned char)(done || (!fresh && sEndDone[i]));
    }
    fflush(stdout);
}

void portSealsFlush(void) {
    recSave();
    sRec.key[0] = '\0';
    sRec.dirty = 0;
    sKnown = 0;
}

static void frameHook(void) {
    const SequenceType seq = seqGetSeq();
    int story, rules;
    if (!sealsOn() || seq == SEQ_TITLE || seq == SEQ_LOAD || seq == SEQ_LOGO || seq == SEQ_GAME_OVER || !portFileInPlay() ||
        pouchGetPtr() == NULL || portReplayActive() || portReplayApart() || portStateSyncCopyHeld()) {
        if (sKnown) {
            recSave();
        }
        sKnown = 0;
        if (!sealsOn()) {
            sNotices = 0;
        }
        return;
    }
    if (seq != SEQ_GAME && seq != SEQ_BATTLE && seq != SEQ_MAP_CHANGE) {
        return;
    }
    if (portGameLends(PORT_LEND_POUCH | PORT_LEND_WORDS)) {
        return; /* (a visit's or a level's step of the story is no jump of the file's, and the rules about partners,
                   levels and badges rest with a lent pouch, they weren't turned off: what is held stays held) */
    }
    story = swByteGet(GSW_STORY_PROGRESS);
    if (!sKnown) {
        char key[8], name[20];
        snprintf(key, sizeof(key), "file%d", gp->lastSlot >= 0 && gp->lastSlot <= 3 ? (int)gp->lastSlot + 1 : 0);
        snprintf(name, sizeof(name), "%.16s", (const char*)gp->playerName);
        if (strcmp(key, sRec.key) != 0 || strcmp(name, sRec.name) != 0 || sRec.key[0] == '\0') {
            recLoad(key, name, story);
            if (sRec.key[0] == '\0') {
                return;
            }
        } else if (!portOpenOn() && sRec.heldChapter != endsBefore(story)) {
            sRec.heldChapter = endsBefore(story); /* (the file loaded again, another chapter: not seen begun) */
            sRec.held = 0;
            sRec.run = 0;
            sRec.dirty = 1;
        }
        sPrevStory = story;
        sWrites = gPortStoryScriptWrites;
        sKnown = 1;
        if (portOpenOn()) {
            openFrame(1, 0);
        }
        return;
    }
    if (portOpenOn()) {
        const int writes = gPortStoryScriptWrites;
        openFrame(0, writes != sWrites);
        sWrites = writes;
        sPrevStory = story;
        if (sRec.dirty && seq == SEQ_GAME && ++sTick % 60 == 0) {
            recSave();
        }
        noticeFrame();
        return;
    }
    if (story != sPrevStory) {
        const int played = gPortStoryScriptWrites != sWrites && gPortStoryScriptValue == story;
        if (played && story > sPrevStory) {
            crossed(sPrevStory, story);
        } else if (endsBefore(story) != sRec.heldChapter) {
            sRec.heldChapter = endsBefore(story); /* (a jump into another chapter: nothing held for it) */
            sRec.held = 0;
            sRec.run = 0;
            sRec.dirty = 1;
        }
        sPrevStory = story;
    }
    sWrites = gPortStoryScriptWrites;
    rules = rulesNow();
    if ((sRec.held & ~rules) != 0 || (sRec.run & ~rules) != 0) {
        sRec.held &= rules; /* (a rule turned off: gone for the rest of the chapter, and of the run) */
        sRec.run &= rules;
        sRec.dirty = 1;
        printf("[seals] rules held now %d (run %d)\n", sRec.held, sRec.run);
        fflush(stdout);
        recSave();
    }
    if (sRec.dirty && seq == SEQ_GAME && ++sTick % 600 == 0) {
        recSave();
    }
    noticeFrame();
}

#define PORT_HOOK(index, name) static const int kSlot_##name = index;
PORT_HOOK_LIST
#undef PORT_HOOK

void portSealsInit(void) {
    static int sDone;
    if (sDone) {
        return;
    }
    sDone = 1;
    portModHostAddHook(1, kSlot_marioStMain, (void*)frameHook);
}

/* --- the file select's card --- */

int portSealsCount(int slot) {
    static int sCount[4];
    static u32 sReadAt[4];
    static int sRead[4];
    const u32 now = VIGetRetraceCount();
    if (slot < 0 || slot > 3 || !sealsOn()) {
        return 0;
    }
    if (!sRead[slot] || now - sReadAt[slot] > 120) {
        char key[8], path[760], line[160];
        FILE* f;
        int n = 0;
        snprintf(key, sizeof(key), "file%d", slot + 1);
        recPath(key, path, sizeof(path));
        if ((f = portFopen(path, "r")) != NULL) {
            while (fgets(line, sizeof(line), f) != NULL) {
                int a, b;
                if ((sscanf(line, "chapter %d %d", &a, &b) == 2 || sscanf(line, "boss %d %d", &a, &b) == 2) && b != 0) {
                    n++;
                } else if (sscanf(line, "story %d", &a) == 1 && a != 0) {
                    n++;
                }
            }
            fclose(f);
        }
        sCount[slot] = n;
        sReadAt[slot] = now;
        sRead[slot] = 1;
    }
    return sCount[slot];
}
