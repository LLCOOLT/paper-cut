/* A Special Move's minigame in a shared battle (port/include/port/sac_sync.h; included by statesync_battle_pc.c).
 *
 * Before, every game ran the minigame alone: the player's own with their controller, the others' with nobody at it.
 * They saw a Mario who shot no star and scored nothing, healed or hurt by that score, and the next snapshot jumped
 * everything to the real numbers. Now:
 * - the player's game never waits. Each frame of the minigame it notes what its controller read as (the presses, the
 *   stick, the directions, as the minigame reads them) and sends them six at a time: a B_PADS with sub 1, k the
 *   minigame's first outcome (R_SAC). Its first record is the start: the random numbers and a word of the set-up;
 * - another game's copy starts once SAC_AHEAD frames are here and plays one for each of its own, holding still when it
 *   runs dry. Each frame draws from numbers made of the start's and the frame's, so the same things fall, and a draw
 *   more or less in one frame (the audience is each screen's own) changes nothing after it;
 * - the outcome (B_RES, R_SAC) is the player's game's. A copy that has no presses to follow (a game before 0.7.1, one
 *   that came in under way, a lost link) runs with none and takes the outcome all the same, or without one goes on
 *   as before (takeRes: player 1's snapshot puts it right). */

#define SAC_AHEAD 12        /* a copy starts, and starts again after running dry, with this many frames here */
#define SAC_KEEP 4096       /* frames of one minigame kept (the longest is some 1500) */
#define SAC_DRY_MS 3000     /* no presses for this long (plus netSlack): the copy runs on without them */
#define SAC_CUT_FRAMES 1800 /* the outcome asked for this long, and still running here: never a wait for ever */

#define SAC_LAST 11         /* Res.v's place that says the minigame is over with this outcome */

enum { SAC_OFF, SAC_OWN, SAC_COPY };

static struct {
    int on;
    uint32_t id, step, k; /* the battle, its step, and the minigame's first R_SAC index */
    int place;
    int over;             /* its last outcome taken or sent */
    int dry;              /* a copy without presses from here on */
    int mute;             /* (tests: sacSend) */
    int held;
    unsigned long long heldSince;
    uint32_t seed;
    int seeded, word;
    uint32_t frame;       /* the minigame's frames run here */
    uint32_t cut;
    /* between portSacBegin and portSacEnd */
    int inside;
    uint32_t keepRand;
    u32 keepButton, keepDir;
    s8 keepX, keepY;
    PadRun run;           /* sending */
    /* what came: record 0 the start, then a frame each */
    uint32_t inId, inStep, inK, inHave;
    int inPlace;
    WirePadFrame in[SAC_KEEP];
} sSac;

static void sacForget(void) {
    memset(&sSac, 0, sizeof(sSac));
}

/* (tests, $TTYD_SYNC_CORRUPT sac_dry@<step>: this minigame's presses never go out, as a lost link's; sac_old@<step>:
   nor does its outcome, as from a game before 0.7.1) */
static void sacSend(void) {
    if (sSac.run.n > 0) {
        if (!sSac.mute) {
            sendTo(othersMask(), &sSac.run, sizeof(sSac.run));
        }
        sSac.run.first += sSac.run.n;
        sSac.run.n = 0;
    }
}

static void sacPut(const WirePadFrame* f) {
    if (sSac.run.n == 0) {
        const uint32_t first = sSac.run.first;
        memset(&sSac.run, 0, sizeof(sSac.run));
        hdr(&sSac.run.h, B_PADS, 1, sSac.step, sSac.k);
        sSac.run.first = first;
    }
    sSac.run.f[sSac.run.n++] = *f;
    if (sSac.run.n >= PADS_PER) {
        sacSend();
    }
}

/* the minigame running here is still this battle's step's */
static int sacLive(void) {
    if (sSac.on != SAC_OFF && (B.state != ST_SHARED || sSac.id != B.id || sSac.step != B.step)) {
        sSac.on = SAC_OFF; /* (this battle alone now, or past it: the minigame is this game's own) */
    }
    return sSac.on != SAC_OFF;
}

void portSacStart(int word) {
    BattleWork* wp = _battleWorkPointer;
    WirePadFrame f;
    sSac.on = SAC_OFF;
    if (B.state != ST_SHARED || wp == NULL) {
        return;
    }
    sSac.place = unitPlace(BattleGetUnitPtr(wp, wp->activeUnitId));
    sSac.id = B.id;
    sSac.step = B.step;
    sSac.k = B.kCount[R_SAC];
    sSac.on = mine(sSac.place) ? SAC_OWN : SAC_COPY;
    sSac.over = sSac.dry = sSac.held = 0;
    sSac.heldSince = 0;
    sSac.frame = sSac.cut = 0;
    sSac.word = word;
    sSac.mute = ssCorruptDue("sac_dry", B.step, NULL, 0) ? 1 : ssCorruptDue("sac_old", B.step, NULL, 0) ? 2 : 0;
    sSac.seed = portRandState();
    sSac.seeded = sSac.on == SAC_OWN;
    sSac.run.n = 0;
    sSac.run.first = 0;
    if (sSac.on == SAC_OWN) {
        memset(&f, 0, sizeof(f));
        f.button = (uint16_t)word;
        f.cx = (int8_t)(sSac.seed & 0xFF);
        f.cy = (int8_t)(sSac.seed >> 8 & 0xFF);
        f.tl = (uint8_t)(sSac.seed >> 16);
        f.tr = (uint8_t)(sSac.seed >> 24);
        sacPut(&f);
    }
    ssLog("battle %u: step %u: a Special Move's minigame begins: %s", B.id, B.step,
          sSac.on == SAC_OWN ? "played here" : "a copy of the player's");
}

/* the records here for this copy */
static uint32_t sacHere(void) {
    return sSac.inId == sSac.id && sSac.inStep == sSac.step && sSac.inK == sSac.k &&
                   sSac.inPlace == deciderOf(sSac.place)
               ? sSac.inHave
               : 0;
}

/* the player's last outcome is the next one here: every press of theirs before it is here too (sent in order) */
static int sacTold(void) {
    const Got* g = decisionOf(B_RES, R_SAC, B.kCount[R_SAC], sSac.place);
    return g != NULL && g->n >= sizeof(Res) && ((const Res*)g->p)->v[SAC_LAST] != 0;
}

/* one draw's worth of numbers for a frame, of the start's and its own (never 0) */
static uint32_t sacMix(uint32_t seed, uint32_t frame) {
    uint32_t h = seed ^ (frame * 0x9E3779B9u);
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    h ^= h >> 16;
    return h != 0 ? h : 1;
}

int portSacBegin(int* word) {
    WirePadFrame f;
    sSac.inside = 0;
    if (!sacLive() || gp == NULL) {
        return 0;
    }
    memset(&f, 0, sizeof(f));
    if (sSac.on == SAC_COPY && mine(sSac.place)) {
        ssLog("battle %u: step %u: the Special Move's minigame is this game's to play from frame %u", B.id, B.step,
              sSac.frame);
        sSac.on = SAC_OWN; /* (taken over: this game's controller, and its outcome) */
        sSac.run.n = 0;
        sSac.run.first = SAC_KEEP; /* (no copy follows from the middle: they run on without presses) */
    } else if (sSac.on == SAC_OWN && !mine(sSac.place)) {
        sSac.on = SAC_COPY;
        sSac.dry = 1;
    }
    if (sSac.on == SAC_OWN) {
        if (!sSac.over) {
            const u32 dir = gp->dirsNew[0];
            f.button = (uint16_t)gp->buttonNew[0];
            f.sx = gp->stickX[0];
            f.sy = gp->stickY[0];
            f.cx = (int8_t)(dir & 0xFF);
            f.cy = (int8_t)(dir >> 8 & 0xFF);
            f.tl = (uint8_t)(dir >> 16);
            f.tr = (uint8_t)(dir >> 24);
            if (sSac.run.first < SAC_KEEP) {
                sacPut(&f);
            }
        }
    } else {
        if (!sSac.over && !sSac.dry) {
            const uint32_t here = sacHere();
            const int told = sacTold();
            const uint32_t need = sSac.frame + 2 + (!told && (sSac.held || !sSac.seeded) ? SAC_AHEAD : 0);
            if (here < need) {
                const unsigned long long now = ssNetMs();
                if (sSac.heldSince == 0) {
                    sSac.heldSince = now;
                }
                if (!told && now - sSac.heldSince < SAC_DRY_MS + netSlack(B.slotPlayer[deciderOf(sSac.place)])) {
                    sSac.held = 1;
                    return 1;
                }
                sSac.dry = 1;
                if (!told) {
                    ssLog("battle %u: step %u: no more of player %d's presses in the minigame after frame %u: it runs "
                          "on without",
                          B.id, B.step, deciderOf(sSac.place) + 1, sSac.frame);
                }
            }
            sSac.held = 0;
            sSac.heldSince = 0;
        }
        sSac.held = 0;
        if (!sSac.seeded && sacHere() > 0) {
            const WirePadFrame* z = &sSac.in[0];
            sSac.seeded = 1;
            sSac.seed = (uint32_t)(uint8_t)z->cx | (uint32_t)(uint8_t)z->cy << 8 | (uint32_t)z->tl << 16 |
                        (uint32_t)z->tr << 24;
            sSac.word = z->button;
            if (word != NULL) {
                *word = sSac.word;
            }
            ssLog("battle %u: step %u: player %d's minigame shown here", B.id, B.step, deciderOf(sSac.place) + 1);
        }
        if (!sSac.over && !sSac.dry) {
            f = sSac.in[sSac.frame + 1];
        }
        sSac.keepButton = gp->buttonNew[0];
        sSac.keepDir = gp->dirsNew[0];
        sSac.keepX = gp->stickX[0];
        sSac.keepY = gp->stickY[0];
        gp->buttonNew[0] = f.button;
        gp->stickX[0] = f.sx;
        gp->stickY[0] = f.sy;
        gp->dirsNew[0] = (u32)(uint8_t)f.cx | (u32)(uint8_t)f.cy << 8 | (u32)f.tl << 16 | (u32)f.tr << 24;
    }
    sSac.keepRand = portRandState();
    portRandSetState(sacMix(sSac.seed, sSac.frame));
    sSac.frame++;
    sSac.inside = sSac.on;
    return 0;
}

void portSacEnd(void) {
    if (sSac.inside == SAC_OFF) {
        return;
    }
    portRandSetState(sSac.keepRand);
    if (sSac.inside == SAC_COPY) {
        gp->buttonNew[0] = sSac.keepButton;
        gp->dirsNew[0] = sSac.keepDir;
        gp->stickX[0] = sSac.keepX;
        gp->stickY[0] = sSac.keepY;
    }
    sSac.inside = SAC_OFF;
}

unsigned portSacFrame(unsigned other) {
    return sacLive() ? sSac.frame : other;
}

int portSacHeld(void) {
    return sacLive() && sSac.on == SAC_COPY && sSac.held;
}

int portSacCut(void) {
    if (!sacLive() || sSac.on != SAC_COPY || sSac.over || !sSac.dry) {
        return 0;
    }
    if (sSac.cut <= SAC_CUT_FRAMES && (sacTold() || giveUp(deciderOf(sSac.place)))) {
        sSac.cut = SAC_CUT_FRAMES; /* (player 1 past this step with no outcome of it here: none comes) */
    }
    if (sSac.cut <= SAC_CUT_FRAMES) {
        sSac.cut++;
    }
    return sSac.cut > SAC_CUT_FRAMES;
}

int portSacResult(int last, int* v, int n) {
    int32_t got[12];
    int i, r;
    n = n < 0 ? 0 : n > SAC_LAST ? SAC_LAST : n;
    if (!sacLive() || sSac.over) {
        return 1;
    }
    memset(got, 0, sizeof(got));
    for (i = 0; i < n; i++) {
        got[i] = v[i];
    }
    got[SAC_LAST] = last != 0;
    if (mine(sSac.place)) {
        sacSend();
        if (sSac.mute == 2) {
            B.kCount[R_SAC]++;
        } else {
            putRes(R_SAC, got, 12);
        }
        sSac.over = last;
        ssLog("battle %u: step %u: the minigame's outcome sent: %d %d %d %d (frame %u)", B.id, B.step,
              n > 0 ? (int)got[0] : 0, n > 1 ? (int)got[1] : 0, n > 2 ? (int)got[2] : 0, n > 3 ? (int)got[3] : 0,
              sSac.frame);
        return 1;
    }
    r = takeRes(R_SAC, B.kCount[R_SAC], sSac.place, got, 1);
    if (r == 0) {
        B.waitChoice = B.frame; /* (their player is still at it: choiceStalled) */
        B.waitPick = 1;
        return 0;
    }
    B.kCount[R_SAC]++;
    sSac.over = last;
    if (r > 0) {
        int same = 1;
        for (i = 0; i < n; i++) {
            same &= v[i] == (int)got[i];
            v[i] = (int)got[i];
        }
        ssLog("battle %u: step %u: the minigame's outcome is player %d's: %d %d %d %d (%s here, frame %u)", B.id,
              B.step, deciderOf(sSac.place) + 1, n > 0 ? v[0] : 0, n > 1 ? v[1] : 0, n > 2 ? v[2] : 0,
              n > 3 ? v[3] : 0, same ? "the same" : sSac.dry ? "not followed" : "another", sSac.frame);
    } else {
        ssLog("battle %u: step %u: the minigame's outcome never came: this game's own", B.id, B.step);
    }
    return 1;
}

void portSacOver(void) {
    if (sacLive()) {
        if (mine(sSac.place) && !sSac.over) {
            int32_t end[12];
            memset(end, 0, sizeof(end));
            end[SAC_LAST] = 1;
            sacSend();
            putRes(R_SAC, end, 12); /* (nothing more to follow: a copy still behind doesn't wait for it) */
        }
        sSac.over = 1;
    }
}

/* a B_PADS of a minigame (mirrorGot: the sender checked, n >= sizeof(PadRun)) */
static void sacGot(const PadRun* r) {
    uint32_t i;
    if (r->n > PADS_PER) {
        return;
    }
    if (sSac.inId != r->h.id || sSac.inStep != r->h.step || sSac.inK != r->h.k || sSac.inPlace != r->h.place) {
        if (r->first != 0 || (sSac.inId == r->h.id && sSac.inPlace == r->h.place && sSac.inStep > r->h.step)) {
            return; /* (an older one's, or one whose start never came) */
        }
        sSac.inId = r->h.id;
        sSac.inStep = r->h.step;
        sSac.inK = r->h.k;
        sSac.inPlace = r->h.place;
        sSac.inHave = 0;
    }
    if (r->first != sSac.inHave) {
        return; /* (in order or not at all) */
    }
    for (i = 0; i < r->n && sSac.inHave < SAC_KEEP; i++) {
        sSac.in[sSac.inHave++] = r->f[i];
    }
}

#ifndef TTYD_BACKEND_AURORA
/* the fuzzer's (statesync_fuzz_pc.inc): a player's menu or presses as their game would show them now, by r, to out:
   its length, 0 no shared battle with that player */
size_t ssBattleMirrorNext(int from, unsigned r, uint8_t* out) {
    static const int16_t kLayers[8] = {2, 7, 11, 13, 16, 21, 26, 28};
    static uint32_t sSeq;
    const int s = B.state == ST_SHARED ? slotOf(from) : -1;
    const int place = s == 0 ? (int)(r >> 4) % SLOTS : s;
    int i;
    if (s < 0) {
        return 0;
    }
    if (r & 1) {
        MenuView v;
        memset(&v, 0, sizeof(v));
        hdr(&v.h, B_VIEW, 0, B.step, B.kCount[R_CMD]);
        v.h.place = (uint8_t)place;
        v.state = kLayers[(r >> 8) & 7];
        v.unitId = (int16_t)(_battleWorkPointer != NULL ? _battleWorkPointer->activeUnitId : 0);
        v.actType = (int16_t)((r >> 12) % 14);
        for (i = 0; i < 14; i++) {
            v.abs[i] = (int16_t)((r >> i) & 31);
            v.rel[i] = (int16_t)((r >> (i + 5)) & 31);
        }
        v.targetUnit = (int16_t)((r >> 16) & 15);
        v.targetPart = 1;
        v.seq = 0x40000000u + ++sSeq; /* (never taken as older than the player's own) */
        memcpy(out, &v, sizeof(v));
        return sizeof(v);
    } else {
        PadRun p;
        const int sac = (r >> 1) & 1;
        memset(&p, 0, sizeof(p));
        hdr(&p.h, B_PADS, sac, B.step, B.kCount[R_AC]);
        p.h.place = (uint8_t)place;
        p.first = (r >> 2) & 1 ? 0 : sac ? sSac.inHave : sPads.inHave;
        p.n = (uint8_t)((r >> 8) % (PADS_PER + 2));
        for (i = 0; i < PADS_PER; i++) {
            p.f[i].button = (uint16_t)(r >> i);
            p.f[i].sx = (int8_t)(r >> (i + 8));
        }
        memcpy(out, &p, sizeof(p));
        return sizeof(p);
    }
}
#endif
