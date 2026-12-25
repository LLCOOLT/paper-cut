/* Online co-op's test steps (tests only: an input script's "wait_peer WHAT [MAX]", input_pc.c). Included by
 * statesync_pc.c.
 *
 *   wait_peer act:talk   a guest: its own character walks to the nearest person and presses B, till the host's game
 *                        says it was done there (a refused one is tried again); act:block the same at the nearest
 *                        block or switch; act:x its partner's move, act:r and act:l a swap. Never done in MAX
 *                        frames: the row fails
 *   wait_peer acts:N     the host: N more of the guests' field actions done in this game since the last such step
 *                        (the host's script stands still meanwhile, so the guests have their turn)
 *   wait_peer drop       this game's connection goes down now, for as long as $TTYD_NET_FAULTS's
 *                        "offline_battle:<a step never reached>-<ms>" says
 *   wait_peer kill       the system ends this game now (no Leave; the row's "relaunch" opens it again)
 *   wait_peer world      an "[online-world]" line: the story, room, HP, FP, coins, items and badges as this game has
 *                        them, and the progress's digests (testpass's check "same_world": tools/port/online_world.py)
 */
#include "port/coop_mobj_hit.h"
#include "port/online_faults.h"

static void lifecycleGo(int ms, const char* mode); /* statesync_pc.c */

static struct {
    char want[8]; /* the act under way ("": none) */
    unsigned done, doneAtStart; /* the host's "done" answers this guest had */
    unsigned pressed;           /* the frame of the last B */
    unsigned stuck;
    float x, z;
    unsigned hostDone, hostTaken; /* the host: the guests' actions done here, and those a step already counted */
} sTest;

/* the guest: the host's answer to an action (actAnswered); the host: its own (actReplyWhy) */
static void testActDone(int host) {
    if (host) {
        sTest.hostDone++;
    } else {
        sTest.done++;
    }
}

/* the nearest person or block to character `party` on its own floor: 1 found */
static int testActTarget(const PartyEntry* party, int block, float* bx, float* bz, float* best) {
    const NpcWork* wp = npcGetWorkPtr();
    const MapObjectWork* mw = portMobjGetWork();
    int i;
    *best = 1e30f;
    for (i = 0; !block && wp != NULL && i < wp->total; i++) {
        const NpcEntry* n = &wp->entries[i];
        const float d = hypotf(n->position.x - party->position.x, n->position.z - party->position.z);
        if ((n->flags & NPC_FLAG_USED) && !(n->flags & (NPC_FLAG_ENEMY | NPC_FLAG_HIDDEN)) && n->talkEvt != NULL &&
            n->deadEvent == NULL && fabsf(n->position.y - party->position.y) < 60.0f && d < *best) {
            *best = d, *bx = n->position.x, *bz = n->position.z;
        }
    }
    for (i = 0; block && mw != NULL && i < mw->count; i++) {
        const MapObjectEntry* m = &mw->entries[i];
        const float dy = m->position.y - party->position.y;
        const float d = hypotf(m->position.x - party->position.x, m->position.z - party->position.z);
        if (portCoopMobjHitKind(m, PORT_COOP_HIT_ANY) != 0 && dy < 80.0f && dy > -20.0f && d < *best) {
            *best = d, *bx = m->position.x, *bz = m->position.z;
        }
    }
    return *best < 1e29f;
}

/* the guest's own controller while it walks its character (coopApplyPad, beside ownSeekTest) */
static void testActPad(PADStatus* pad) {
    PartyEntry* party;
    float bx = 0.0f, bz = 0.0f, best;
    if (sTest.want[0] == '\0' || (party = seatParty(OG.seat)) == NULL) {
        return;
    }
    if (sTest.want[1] == '\0') { /* (a button alone: X, R, L) */
        if (sTest.pressed == 0 || G.frame - sTest.pressed > 180u) {
            sTest.pressed = G.frame;
            pad->button |= sTest.want[0] == 'x' ? PAD_BUTTON_X : sTest.want[0] == 'r' ? PAD_TRIGGER_R : PAD_TRIGGER_L;
            FA.pressPad = C.padFrame;
        }
        return;
    }
    if (!testActTarget(party, strcmp(sTest.want, "block") == 0, &bx, &bz, &best)) {
        if (G.frame % 120 == 0) {
            ssLog("test: act %s: nothing of the kind here (%s)", sTest.want, gp->currentMapName);
        }
        return;
    }
    if (best < 34.0f) {
        /* (there: still, facing it, B; and again if the host's game refused it) */
        pad->stickX = pad->stickY = 0;
        if (sTest.pressed == 0 || G.frame - sTest.pressed > 120u) {
            sTest.pressed = G.frame;
            party->targetDir = party->moveDir = angleABf(party->position.x, party->position.z, bx, bz);
            pad->button |= PAD_BUTTON_B;
            FA.pressPad = C.padFrame;
            ssLog("test: act %s: B, %.0f from (%.0f, %.0f)", sTest.want, best, bx, bz);
        }
        return;
    }
    seekStick(pad, party, bx, bz);
    if (hypotf(party->position.x - sTest.x, party->position.z - sTest.z) > 4.0f) {
        sTest.x = party->position.x, sTest.z = party->position.z;
        sTest.stuck = G.frame;
    } else if (G.frame - sTest.stuck > 60u) {
        pad->button |= PAD_BUTTON_A; /* (held by a step: a hop over it) */
        sTest.stuck = G.frame;
    }
}

static void testWorld(void) {
    const PouchData* p = pouchGetPtr();
    DigestMsg d;
    int items[MAX_HELD_ITEMS], n = 0, i, k, badges = 0, worn = 0;
    char list[200] = "";
    readProgress(&G.scratch);
    digestAll(&G.scratch, &d, 0);
    for (i = 0; i < MAX_HELD_ITEMS; i++) {
        if (p->heldItems[i] != 0) { /* (sorted: the bag's order is each player's own) */
            for (k = n++; k > 0 && items[k - 1] > p->heldItems[i]; k--) {
                items[k] = items[k - 1];
            }
            items[k] = p->heldItems[i];
        }
    }
    for (i = 0, k = 0; i < n; i++) {
        k += snprintf(list + k, sizeof(list) - (size_t)k, "%s%d", i ? "," : "", items[i]);
    }
    for (i = 0; i < MAX_BADGES; i++) {
        badges += p->badges[i] != 0;
        worn += p->equippedBadges[i] != 0;
    }
    printf("[online-world] p=%d map=%s story=%d hp=%d/%d fp=%d/%d sp=%d/%d coins=%d level=%d points=%d pieces=%d "
           "shines=%d items=%s badges=%d worn=%d digest=%016llx/%016llx/%016llx/%016llx\n",
           ssNetMe(), gp->currentMapName, (int)gp->gsw0, p->currentHP, p->maximumHP, p->currentFP, p->maximumFP,
           p->currentSP, p->maximumSP, p->coins, p->level, p->starPoints, p->starPieceCount, p->shineSpriteCount,
           list[0] ? list : "-", badges, worn, (unsigned long long)d.story, (unsigned long long)d.pouch,
           (unsigned long long)d.area, (unsigned long long)d.stats);
    fflush(stdout);
}

/* portStateSyncPeerShows' test steps: 1 met, 0 not yet, -1 not one of these */
static int testStep(const char* what) {
    if (strncmp(what, "act:", 4) == 0) {
        if (sTest.want[0] == '\0') {
            snprintf(sTest.want, sizeof(sTest.want), "%s", what + 4);
            sTest.doneAtStart = sTest.done;
            sTest.pressed = 0;
            sTest.stuck = G.frame;
        }
        if (sTest.done == sTest.doneAtStart) {
            return 0;
        }
        ssLog("test: act %s: done in the host's game", sTest.want);
        sTest.want[0] = '\0';
        return 1;
    }
    if (strncmp(what, "acts:", 5) == 0) {
        const unsigned n = (unsigned)atoi(what + 5);
        if (sTest.hostDone - sTest.hostTaken < n) {
            return 0;
        }
        sTest.hostTaken += n;
        ssLog("test: the guests did %u actions here (%u in all)", n, sTest.hostDone);
        return 1;
    }
    if (strcmp(what, "drop") == 0) {
        ssLog("test: this game's connection goes down here");
        portNetFaultsBattleStep(0xFFFFFFFFu);
        return 1;
    }
    if (strcmp(what, "kill") == 0) {
        lifecycleGo(0, "kill"); /* (never comes back) */
        return 1;
    }
    if (strcmp(what, "world") == 0) {
        if (gp == NULL) {
            return 0;
        }
        testWorld();
        return 1;
    }
    return -1;
}
