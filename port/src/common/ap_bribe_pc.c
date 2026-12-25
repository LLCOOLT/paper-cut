/* Archipelago: Grubba's bribe (port/include/port/ap_bribe.h). Both backends: the talk is the game's own windows,
 * choice lists and coin window; the board's move is tou.c's (portTouRankSet, while the Glitz Pit's REL is linked).
 * The game's scripts stay as they are (the AP mod patches tou_05's talks by their word offsets): in tou_05 the two
 * NPCs' talks are ours for an Archipelago play, each going on to the game's own where the bribe isn't played.
 *
 * Tests: "[ap] Grubba's bribe: ..." lines. */
#include "port/ap_bribe.h"
#include "port/ap_native.h"
#include "port/hook_list.h"
#include "port/mod_host.h"
#include "port/open_world.h"
#include "port/postgame_extra.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/superluigi_lang.h" /* portSlSetMessage */
#include "port/tr.h"
#include "driver/npcdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "driver/casedrv.h"
#include "evt/evt_case.h"
#include "evt/evt_cmd.h"
#include "evt/evt_mario.h"
#include "evt/evt_msg.h"
#include "evt/evt_npc.h"
#include "evt/evt_story.h"
#include "evt/evt_window.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PORT_HOOK(index, name) static const int kSlot_##name = index;
PORT_HOOK_LIST
#undef PORT_HOOK

#define GRUBBA "\x83\x4B\x83\x93\x83\x58"                 /* ガンス */
#define JOLENE "\x83\x4C\x83\x6D\x83\x56\x83\x52\x83\x8F" /* キノシコワ */
#define MOST 20 /* the lowest place offered: the minors' last, as the mod's */

/* --- the board --- */

static PortTouRankSetFn sRankSet;

void portTouRankSetRegister(PortTouRankSetFn fn) {
    sRankSet = fn;
}

/* an Archipelago play: a session's game side built in, or an Archipelago file's open world (as Grubba's office's
   gate: ap_story_gates_pc.c) */
static int apPlay(void) {
    return portApNativeOn() || portOpenApFile();
}

/* --- where the deal stands --- */

typedef struct Deal {
    int who;   /* 0 Grubba, 1 Jolene */
    int dir;   /* the seed's Grubba Bribe Direction: 0 up costs, 1 down costs, 2 both */
    int cost;  /* coins a place */
    int rank;  /* Mario's place now */
    int least; /* the highest place offered (1, or 11 in the minors) */
    int most;  /* the lowest */
} Deal;

static Deal sDeal;
static int sBlocks[4], sBlockCount;  /* the groups of five places offered (their first place) */
static int sTargets[5], sTargetCount; /* the places of the group picked */
static int sTarget, sPrice;

static int price(const Deal* d, int target) {
    const int moved = abs(d->rank - target);
    if ((d->dir == 0 && target > d->rank) || (d->dir == 1 && target < d->rank)) {
        return 0; /* (the free way) */
    }
    return moved * d->cost;
}

/* what talking to them is now: 0 the game's own talk, 1 the bribe, 2 Grubba's wave-on (no bribe now); *d set for 1 */
static int dealNow(int who, Deal* d) {
    const int story = gp != NULL ? swByteGet(0) : 0; /* (an open-world file: Glitzville's own chapter's story) */
    const int dir = portApNativeOption(PORT_AP_OPT_BRIBE_DIRECTION);
    int places = 0;
    if (gp == NULL || !apPlay()) {
        return 0;
    }
    if (who == 0) {
        /* past the first fight (the office open: ap_story_gates.h) to the new champion's scenes, the story's own */
        if (story <= STORY_STG3_06_1ST_MATCH || story >= STORY_STG3_30_NEW_CHAMPION) {
            return 0;
        }
        if (story >= STORY_STG3_21_1ST_MATCH_WITH_RAWK_HAWK) {
            return 2; /* (the title match set) */
        }
    } else {
        /* after chapter 3, signed up with her again; her jobs (the Battle Trunks, the Wrestling Mag) are hers */
        if (story < STORY_STG3_34_RETURN_TO_ROGUEPORT || !swGet(GSWF_TOU_REENTERED_LEAGUE) ||
            swByteGet(GSW_TROUBLE_ACTIVE) == 13 || swByteGet(GSW_TROUBLE_ACTIVE) == 23) {
            return 0;
        }
    }
    if (dir < 0 || portStateSyncOn() || portReplayActive() || sRankSet == NULL) {
        return who == 0 ? 2 : 0; /* (no session's options: an Archipelago file played offline) */
    }
    d->who = who;
    d->dir = dir;
    d->cost = portApNativeOption(PORT_AP_OPT_BRIBE_COST);
    d->rank = sRankSet(-1, &places);
    /* the minors' places until the major league is reached (the mod's: its Yoshi-egg flag), then the whole board */
    d->least = (who == 0 ? story >= STORY_STG3_20_MAJORS_10TH : swGet(GSWF_TOU_REMATCH_PROMOTED)) ? 1 : 11;
    d->most = places - 1 < MOST ? places - 1 : MOST;
    if (d->rank <= 0 || d->most <= d->least) {
        return who == 0 ? 2 : 0; /* (the champion: the game's own) */
    }
    return 1;
}

/* --- texts (Paper Cut's own; translated by the lang tables, port/assets/lang/<code>/archipelago-bribe.txt) --- */

static void setMessage(const char* tag, const char* text) {
#ifdef PORT_MODS
    portModsSetMessage(tag, text);
#else
    portSlSetMessage(tag, text);
#endif
}

/* a speech, laid out as the game's (Aurora) */
static void setSpeech(const char* tag, const char* utf8) {
#ifdef PORT_MODS
    setMessage(tag, portGameLayout(utf8, 30, 3));
#else
    setMessage(tag, utf8);
#endif
}

static const char* tr(const char* english) {
    return portTrMessage(english);
}

/* each speaker's own lines: Grubba's, Jolene's */
enum { L_HELLO, L_ASK, L_PAID, L_SHORT, L_NO, L_COUNT };
static const char* const kLines[2][L_COUNT] = {
    {
        "Gonzales! Looking for a little shortcut, huh? I like it!<p>You're No. %d right now. Grease my palm, and "
        "I'll put you wherever you want on the board.",
        "So, where do you wanna be?<o>",
        "Pleasure doing business! You're No. %d now. And hey... this never happened, got it?<k>",
        "Heh, your pockets are a little light, Gonzales. Come back with more coins!<k>",
        "Suit yourself! My door's always open... for the right price.<k>",
    },
    {
        "Mr. Grubba's old arrangement? The office still honors it, I'm afraid.<p>You're No. %d at the moment.",
        "Which place would you like?<o>",
        "Done. You're No. %d now. Please don't make a habit of this.<k>",
        "You don't have enough coins, I'm afraid.<k>",
        "Very well.<k>",
    },
};
#define PLAIN_EN "Busy, busy! Go out there and win me some matches, Gonzales!<k>"

static const char* priceLine(const Deal* d) {
    if (d->cost == 0) {
        return tr("Moving up or down is free.");
    }
    return d->dir == 0   ? tr("Moving up costs %d coins a place. Moving down is free.")
           : d->dir == 1 ? tr("Moving down costs %d coins a place. Moving up is free.")
                         : tr("Moving up or down costs %d coins a place.");
}

/* a choice list: rows[0..n-1], the last one B's */
static void setRows(const char* tag, const char* const* rows, int n) {
    char text[600];
    int at = snprintf(text, sizeof(text), "<select 0 %d 260 999>", n - 1);
    int i;
    for (i = 0; i < n && at < (int)sizeof(text); i++) {
        at += snprintf(text + at, sizeof(text) - at, "\n%s", rows[i]);
    }
    setMessage(tag, text);
}

static void log1(const char* what) {
    printf("[ap] Grubba's bribe: %s\n", what);
    fflush(stdout);
}

/* --- the talk --- */

/* in: who; out args[1]: 0 the game's own talk, 1 the bribe, 2 the wave-on; args[2] the game's own talk */
static EvtWord* sOwn[2];

static USER_FUNC(evt_apb_decide) {
    const int who = evtGetValue(event, event->args[0]);
    const int kind = dealNow(who, &sDeal);
    (void)isFirstCall;
    if (kind == 2) {
        setSpeech("pc_apb_plain", tr(PLAIN_EN));
        log1("not now: Grubba waves Mario on");
    }
    if (kind == 0 && sOwn[who & 1] == NULL) {
        evtSetValue(event, event->args[1], 2); /* (nothing of the game's to go on to: never) */
        setSpeech("pc_apb_plain", "<k>");
    } else {
        evtSetValue(event, event->args[1], kind);
    }
    evtSetValue(event, event->args[2], (EvtWord)sOwn[who & 1]);
    return EVT_RETURN_DONE;
}

/* the offer: the line, the groups of places to pick from */
static USER_FUNC(evt_apb_offer) {
    const Deal* d = &sDeal;
    char text[900], one[300], price1[160];
    const char* rows[5];
    char rowText[4][48];
    int b, t, n = 0;
    (void)isFirstCall;
    snprintf(one, sizeof(one), tr(kLines[d->who][L_HELLO]), d->rank);
    snprintf(price1, sizeof(price1), priceLine(d), d->cost);
    snprintf(text, sizeof(text), "%s<p>%s<p>%s", one, price1, tr(kLines[d->who][L_ASK]));
    setSpeech("pc_apb_hello", text);
    for (b = 0; b < 4; b++) {
        const int lo = b * 5 + 1 < d->least ? d->least : b * 5 + 1;
        const int hi = b * 5 + 5 > d->most ? d->most : b * 5 + 5;
        int any = 0;
        for (t = lo; t <= hi; t++) {
            any |= t != d->rank;
        }
        if (lo > hi || !any) {
            continue;
        }
        sBlocks[n] = lo;
        if (lo == hi) {
            snprintf(rowText[n], sizeof(rowText[n]), tr("No. %d"), lo);
        } else {
            snprintf(rowText[n], sizeof(rowText[n]), tr("No. %d to %d"), lo, hi);
        }
        rows[n] = rowText[n];
        n++;
    }
    sBlockCount = n;
    rows[n] = tr("Never mind");
    setRows("pc_apb_blocks", rows, n + 1);
    printf("[ap] Grubba's bribe: offered by %s: Mario No. %d, places %d to %d, %d coins a place (%s)\n",
           d->who == 0 ? "Grubba" : "Jolene", d->rank, d->least, d->most, d->cost,
           d->dir == 0 ? "up costs" : d->dir == 1 ? "down costs" : "both cost");
    fflush(stdout);
    return EVT_RETURN_DONE;
}

/* in: the group's row; out args[1]: 1 a group picked (its places' rows set), 0 never mind */
static USER_FUNC(evt_apb_block) {
    const Deal* d = &sDeal;
    const int row = evtGetValue(event, event->args[0]);
    const char* rows[6];
    char rowText[5][64];
    int t, lo, hi, n = 0;
    (void)isFirstCall;
    evtSetValue(event, event->args[1], 0);
    if (row < 0 || row >= sBlockCount) {
        log1("declined (the places)");
        setSpeech("pc_apb_no", tr(kLines[d->who][L_NO]));
        return EVT_RETURN_DONE;
    }
    lo = sBlocks[row];
    hi = (lo - 1) / 5 * 5 + 5 > d->most ? d->most : (lo - 1) / 5 * 5 + 5;
    for (t = lo; t <= hi && n < 5; t++) {
        const int p = price(d, t);
        if (t == d->rank) {
            continue;
        }
        sTargets[n] = t;
        if (p > 0) {
            snprintf(rowText[n], sizeof(rowText[n]), tr("No. %d: %d coins"), t, p);
        } else {
            snprintf(rowText[n], sizeof(rowText[n]), tr("No. %d: free"), t);
        }
        rows[n] = rowText[n];
        n++;
    }
    sTargetCount = n;
    rows[n] = tr("Never mind");
    setRows("pc_apb_ranks", rows, n + 1);
    setSpeech("pc_apb_which", tr(kLines[d->who][L_ASK]));
    evtSetValue(event, event->args[1], 1);
    return EVT_RETURN_DONE;
}

/* in: the place's row; out args[1]: 1 a place picked (the price's line and the yes/no set), 0 never mind */
static USER_FUNC(evt_apb_rank) {
    const Deal* d = &sDeal;
    const int row = evtGetValue(event, event->args[0]);
    char text[300];
    const char* rows[2];
    (void)isFirstCall;
    evtSetValue(event, event->args[1], 0);
    if (row < 0 || row >= sTargetCount) {
        log1("declined (the place)");
        setSpeech("pc_apb_no", tr(kLines[d->who][L_NO]));
        return EVT_RETURN_DONE;
    }
    sTarget = sTargets[row];
    sPrice = price(d, sTarget);
    if (sPrice > 0) {
        snprintf(text, sizeof(text), tr("No. %d, then. That's %d coins.<o>"), sTarget, sPrice);
        rows[0] = tr("Pay");
        rows[1] = tr("Don't pay");
    } else {
        snprintf(text, sizeof(text), tr("No. %d, then. That one's free.<o>"), sTarget);
        rows[0] = tr("Go ahead");
        rows[1] = tr("Never mind");
    }
    setSpeech("pc_apb_confirm", text);
    setRows("pc_apb_yn", rows, 2);
    setSpeech("pc_apb_no", tr(kLines[d->who][L_NO]));
    evtSetValue(event, event->args[1], 1);
    return EVT_RETURN_DONE;
}

/* in: the yes/no row; the coins taken and the board moved (its line set) */
static USER_FUNC(evt_apb_pay) {
    const Deal* d = &sDeal;
    const int row = evtGetValue(event, event->args[0]);
    char text[300];
    int places = 0, now;
    (void)isFirstCall;
    if (row != 0) {
        log1("declined (the price)");
        setSpeech("pc_apb_done", tr(kLines[d->who][L_NO]));
        return EVT_RETURN_DONE;
    }
    if (pouchGetCoin() < sPrice) {
        printf("[ap] Grubba's bribe: No. %d for %d coins: short (%d held)\n", sTarget, sPrice, (int)pouchGetCoin());
        fflush(stdout);
        setSpeech("pc_apb_done", tr(kLines[d->who][L_SHORT]));
        return EVT_RETURN_DONE;
    }
    if (sPrice > 0) {
        pouchAddCoin(-sPrice);
    }
    now = sRankSet != NULL ? sRankSet(sTarget, &places) : -1;
    printf("[ap] Grubba's bribe: No. %d -> No. %d for %d coins: now No. %d (%d coins left)\n", d->rank, sTarget,
           sPrice, now, (int)pouchGetCoin());
    fflush(stdout);
    snprintf(text, sizeof(text), tr(kLines[d->who][L_PAID]), now);
    setSpeech("pc_apb_done", text);
    return EVT_RETURN_DONE;
}

/* LW(13) who, LW(10) the speaker, LW(12) 1 from his desk (no talk of the game's to go on to there) */
static EVT_BEGIN(apb_talk)
    CALL(evt_apb_decide, LW(13), LW(0), LW(1))
    IF_INT_EQUAL(LW(0), 0)
        IF_INT_EQUAL(LW(12), 0)
            CALL_CHILD(LW(1))
        END_IF
        RETURN
    END_IF
    CALL(evt_mario_key_onoff, 0)
    CALL(evt_set_dir_to_target, LW(10), STRING("mario"))
    IF_INT_EQUAL(LW(0), 2)
        CALL(evt_msg_print, 0, STRING("pc_apb_plain"), 0, LW(10))
        CALL(evt_mario_key_onoff, 1)
        RETURN
    END_IF
    CALL(evt_apb_offer)
    CALL(evt_msg_print, 0, STRING("pc_apb_hello"), 0, LW(10))
    CALL(evt_msg_select, 0, STRING("pc_apb_blocks"))
    CALL(evt_msg_continue)
    CALL(evt_apb_block, LW(0), LW(1))
    IF_INT_EQUAL(LW(1), 0)
        CALL(evt_msg_print, 0, STRING("pc_apb_no"), 0, LW(10))
        CALL(evt_mario_key_onoff, 1)
        RETURN
    END_IF
    CALL(evt_msg_print, 0, STRING("pc_apb_which"), 0, LW(10))
    CALL(evt_msg_select, 0, STRING("pc_apb_ranks"))
    CALL(evt_msg_continue)
    CALL(evt_apb_rank, LW(0), LW(1))
    IF_INT_EQUAL(LW(1), 0)
        CALL(evt_msg_print, 0, STRING("pc_apb_no"), 0, LW(10))
        CALL(evt_mario_key_onoff, 1)
        RETURN
    END_IF
    CALL(evt_win_coin_on, 0, LW(8))
    CALL(evt_msg_print, 0, STRING("pc_apb_confirm"), 0, LW(10))
    CALL(evt_msg_select, 0, STRING("pc_apb_yn"))
    CALL(evt_msg_continue)
    CALL(evt_apb_pay, LW(0))
    CALL(evt_msg_print, 0, STRING("pc_apb_done"), 0, LW(10))
    CALL(evt_win_coin_off, LW(8))
    CALL(evt_mario_key_onoff, 1)
    RETURN
EVT_END()

static EVT_BEGIN(apb_talk_grubba)
    SET_VALUE(LW(12), 0)
    SET_VALUE(LW(13), 0)
    SET_VALUE(LW(10), STRING(GRUBBA))
    CALL_CHILD(apb_talk)
    RETURN
EVT_END()

static EVT_BEGIN(apb_talk_jolene)
    SET_VALUE(LW(12), 0)
    SET_VALUE(LW(13), 1)
    SET_VALUE(LW(10), STRING(JOLENE))
    CALL_CHILD(apb_talk)
    RETURN
EVT_END()

/* Grubba talked to across his desk (A in front of it, as the game's own sign-up there: tou_05's a_p_tukue) */
/* who is at the desk: args[0] who (0 Grubba, 1 Jolene, after chapter 3), args[1] the speaker */
static int sDeskWho;

static USER_FUNC(evt_apb_desk_who) {
    (void)isFirstCall;
    evtSetValue(event, event->args[0], sDeskWho);
    evtSetValue(event, event->args[1], (EvtWord)(sDeskWho == 0 ? GRUBBA : JOLENE));
    return EVT_RETURN_DONE;
}

/* the one at the desk talked to across it (A in front of it, as the game's own sign-up there: tou_05's a_p_tukue;
   from Mario's side of the desk the NPC's own talk is out of reach). Jolene's own talk goes on where the bribe isn't
   played; Grubba's (the sign-up's) never does */
static EVT_BEGIN(apb_talk_desk)
    CALL(evt_apb_desk_who, LW(13), LW(10))
    SET_VALUE(LW(12), 1)
    IF_INT_EQUAL(LW(13), 1)
        SET_VALUE(LW(12), 0)
    END_IF
    CALL_CHILD(apb_talk)
    RETURN
EVT_END()

static EVT_BEGIN(apb_desk_bind)
    CALL(evt_run_case_evt, CASE_COND_FRONT_A, 1, STRING("a_p_tukue"), 0, PTR(apb_talk_desk), 0)
    RETURN
EVT_END()

/* --- the office's two NPCs: their talks ours in an Archipelago play, the game's kept to go on to --- */

static void frameHook(void) {
    static const char* const kNpc[2] = {GRUBBA, JOLENE};
    static int sDeskBound; /* this visit's desk bound to the talk */
    EvtWord* const ours[2] = {apb_talk_grubba, apb_talk_jolene};
    int k;
    if (gp == NULL || strcmp(gp->currentMapName, "tou_05") != 0) {
        sDeskBound = 0;
        return;
    }
    if (seqGetSeq() != SEQ_GAME || gp->inBattle || !apPlay()) {
        return;
    }
    for (k = 0; k < 2; k++) {
        NpcEntry* npc = npcNameToPtr_NoAssert(kNpc[k]);
        if (npc != NULL && npc->talkEvt != NULL && npc->talkEvt != ours[k]) {
            Deal d;
            sOwn[k] = npc->talkEvt;
            npc->talkEvt = ours[k];
            printf("[ap] Grubba's bribe: %s's talk in tou_05 is the Archipelago play's\n", k == 0 ? "Grubba" : "Jolene");
            /* Grubba at his desk (as the mod stands him there through the chapter, where it has him found): the game
               keeps him out of sight (under the floor) between his own scenes, which the office's guard kept Mario
               from; not while the promotion's scene is to play here (it places him itself) */
            if (k == 0 && npc->position.y < -500.0f && !swGet(GSWF_TOU_PROMOTION_PENDING) && dealNow(0, &d) != 0) {
                npc->position = (Vec){120.0f, 0.0f, 0.0f};
                npc->prevPosition = npc->position;
                npc->direction = 270.0f;
                printf("[ap] Grubba's bribe: Grubba at his desk (story %d)\n", swByteGet(0));
            }
            fflush(stdout);
        }
        /* (each frame till then: the session's options come a few frames after the room) */
        if (npc != NULL && !sDeskBound && npc->talkEvt == ours[k]) {
            Deal d;
            if ((k == 0 && npc->position.y > -500.0f && dealNow(0, &d) != 0) || (k == 1 && dealNow(1, &d) == 1)) {
                sDeskBound = 1;
                sDeskWho = k;
                evtEntry(apb_desk_bind, 0, 0);
                printf("[ap] Grubba's bribe: the desk talks to %s\n", k == 0 ? "Grubba" : "Jolene");
                fflush(stdout);
            }
        }
    }
}

void portApBribeRegister(void) {
    static int sDone;
    if (sDone) {
        return;
    }
    sDone = 1;
    portModHostAddHook(1, kSlot_marioStMain, (void*)frameHook);
}
