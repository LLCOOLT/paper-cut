/* GitHub #149's follow-ups (port/include/port/members.h): Merlon's ceremony shows the partner getting the rank, and a
 * file the shared-rank bug touched is mended once.
 *
 * Mending: a TTYD partner's rank was read from her place's pouch while a linked game's friend's record was still in
 * it, so ranks moved between partners at swaps and at Merlon's (members_pc.c portMemberRank). The Shine Sprites the
 * file paid Merlon are known: those found (the 42 places' flags), less those held and those paid for Legend rank,
 * 3 a rank. If the seven partners hold fewer ranks than that pays for, the difference is given back as Shine Sprites,
 * once, with a notice; ranks held beyond it (taken from a friend) are left, never taken away. A file whose Shine
 * Sprites come from elsewhere (the open world, Archipelago, a classic randomizer that shuffles them) or held beyond
 * those found is left alone: its payment can't be known. */
#include "port/members.h"
#include "port/ap_native.h"
#include "port/cardsave_pc.h"
#include "port/look_hp.h"
#include "port/open_world.h"
#include "port/rando_seeds.h"
#include "port/gameplus.h"
#include "port/legend_rank.h"
#include "port/save_words.h"
#include "port/share_count.h"
#include "port/statesync.h"
#include "port/ui_kit.h"

#include <stdio.h>
#include <string.h>

#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_cmd.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mario.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"

_Static_assert(PORT_GSWF_RANK_MEND_LAST - PORT_GSWF_RANK_MEND_FIRST + 1 == 1, "RANK_MEND: one flag");

enum { RANK_PRICE = PORT_SHARE_RANK_PRICE, NOTICE_FRAMES = 360 };

static int sNoticeLeft;
static int sNoticeShines;

static int shinesFound(void) {
    const char* map;
    int i, sprite, found, n = 0;
    for (i = 0; portCollectibleAt(i, &map, &sprite, &found); i++) {
        n += sprite && found;
    }
    return n;
}

/* the classic randomizer moves the Shine Sprites on this file, so their 42 places gave anything: by the run this start
   plays, or the file's own line (save_files.cpp's run.rando), which a start with the randomizer off doesn't play */
static int shinesShuffled(void) {
    static const char kLine[] = "\nrun.rando=";
    const char* run = strstr(portCardSlotExtra((int)gp->saveSlot), kLine);
    return portRandoLinkShines(portRandoPlayedLink(NULL)) ||
           (run != NULL && portRandoLinkShines(run + sizeof(kLine) - 1));
}

/* the ranks the file paid Merlon for and doesn't hold, -1 not knowable */
static int ranksOwed(void) {
    const PouchData* pouch = pouchGetPtr();
    int found, shines, legend = 0, held = 0, owed, p;
    if (pouch == NULL || portOpenOn() || portApNativeOn() || portApSessionOn() || shinesShuffled()) {
        return -1;
    }
    found = shinesFound();
    shines = pouchGetSuperCoin();
    for (p = 1; p <= 7; p++) {
        legend += swGet(PORT_GSWF_LEGEND_FIRST + p) != 0;
        held += portMemberRank(p);
    }
    owed = portShareRanksOwed(found, shines, held, legend);
    if (owed >= 0) {
        printf("[member] rank mend: %d Shine Sprites found, %d held, %d Legend, the seven hold %d ranks (%d paid)\n",
               found, shines, legend, held, (found - shines - legend * PORT_LEGEND_PRICE) / RANK_PRICE);
    }
    return owed;
}

/* the look itself, once a file. Also before another player's whole progress is joined with this file's, or this one's
   goes out (statesync_own_pc.inc): each file by its own counts */
void portMemberMendNow(void) {
    if (gp == NULL || seqGetSeq() != SEQ_GAME || pouchGetPtr() == NULL || ssWorldMirrorHeld() || gp->inBattle ||
        portMembersLent() || /* (a lent pouch's Shine Sprites and ranks aren't the file's) */
        swGet(PORT_GSWF_RANK_MEND_FIRST)) {
        return;
    }
    {
        const int owed = ranksOwed();
        swSet(PORT_GSWF_RANK_MEND_FIRST);
        if (owed < 0) {
            printf("[member] rank mend: not knowable on this file (its Shine Sprites come from elsewhere)\n");
        } else if (owed == 0) {
            printf("[member] rank mend: nothing owed\n");
        } else {
            int now = pouchGetSuperCoin() + owed * RANK_PRICE;
            sNoticeShines = owed * RANK_PRICE;
            pouchSetSuperCoin((s16)(now > 99 ? 99 : now));
            sNoticeLeft = NOTICE_FRAMES;
            printf("[member] rank mend: %d ranks owed, %d Shine Sprites given back\n", owed, sNoticeShines);
        }
        fflush(stdout);
    }
}

void portMemberMendFrame(void) {
    if (gp == NULL || seqGetSeq() != SEQ_GAME || pouchGetPtr() == NULL ||
        portMembersLent()) { /* (a lent pouch's Shine Sprites and ranks aren't the file's) */
        sNoticeLeft = 0;
        return;
    }
    if (ssWorldMirrorHeld()) {
        /* (a co-op guest: its world is the host's file, the host's game's to mend. With a 0.7.0 host, which knows no
           such flag, the mirror took the guest's back each frame, and the guest mended again each frame, its notice
           with it. Its copy of the adventure is mended when it's played alone) */
        sNoticeLeft = 0;
        return;
    }
    if (marioChkCtrl()) {
        portMemberMendNow();
    }
    if (sNoticeLeft > 0) {
        char text[160];
        sNoticeLeft--;
        snprintf(text, sizeof(text), portUiGameText("Merlon gives back %d Shine Sprites for partner ranks lost."),
                 sNoticeShines);
        portUiPostNotice("rank-mend", PORT_UI_AT_TOP, PORT_UI_SOUND, text);
    }
}

/* CALL(portEvtMerlonPartner, party, LW(n)): Merlon's ceremony shows the partner it ranks, not a linked game's friend
   worn on her place: her own look held there until the next room; LW(n) 1 when a friend was worn (call her out
   again, so the one going up to the stone is her) */
int portEvtMerlonPartner(struct EventEntry* event, int isFirstCall) {
    const int party = evtGetValue(event, event->args[0]);
    const int friendWorn = party >= 1 && party <= 7 && portMemberWorn(party) != party;
    (void)isFirstCall;
    if (friendWorn) {
        portMemberSceneHold(party);
        portLookHpSync(0);
        printf("[member] Merlon: %s comes out for the ceremony (a friend was worn in her place)\n",
               portMemberName(party));
        fflush(stdout);
    }
    evtSetValue(event, event->args[1], friendWorn);
    return EVT_RETURN_DONE;
}
