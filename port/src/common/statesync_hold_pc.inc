/* No throw-backs and calm short drops (onl-hold; docs/STATE_SYNC.md "Taken and given back", "A short drop"). Included
 * by statesync_pc.c after the co-op's part. One switch, portOnl(PORT_ONL_HOLD): each game's own, nothing new crosses
 * but a guest's goodbye (C_BYE), which 0.7.0's host passes by.
 *
 * - A guest's own character taken by the host (a talk, a menu, its move) or given back is drawn from where it was: it
 *   stands there until the host's word of it has walked up to it, then the two are one; what is left between them is
 *   eased (under HOLD_FOLD units) or folds like paper. The host walks the guest's last reports to their end meanwhile,
 *   unless a scene of its own moves the character. Nothing of the host's waits for any of it.
 * - A link that drops for less than HOLD_GRACE_MS costs nothing: the seat is kept, the others are still drawn, the
 *   guest walks its own character on, and no exit opens. Mario's seat goes back to the host after HOLD_MARIO_MS when a
 *   text, a scene or a battle waits for him. Not for one who left, was removed or stepped away. */

#define HOLD_GRACE_MS 10000
#define HOLD_MARIO_MS 3000
#define HOLD_BACK_MS 2500  /* the link back: its first reports may take this long */
#define HOLD_FOLD 120.0f   /* a gap this big folds (net_smooth_pc.c's EASE_MOST) */
#define HOLD_FOLD_MS 140
#define HOLD_MEET 5.0f     /* the host's word this near: the two are one */
#define HOLD_OUT_MS 1000   /* the host: a held seat's last reports walked out this long at most */
#define HOLD_STAND_MS 400  /* the guest: its character stands this long and the way there and back at most */
#define HOLD_BLEND 8       /* frames of the way from the host's word to the guest's own */

static struct {
    /* the host, by player */
    unsigned long long dropAt[SS_PLAYERS + 1], backAt[SS_PLAYERS + 1];
    int left[SS_PLAYERS + 1]; /* they said goodbye */
    /* a guest: its own character standing where it was taken */
    int was;                  /* its own was drawn last frame: the seat, 0 not */
    int stands;               /* the seat, 0 not */
    unsigned long long since;
    float at[3];
    float wasAt[3];
    unsigned long long foldAt[OTHER_EASES]; /* player 1's bodies folding in */
} HD;

static int holdOn(void) {
    return portOnl(PORT_ONL_HOLD);
}

static int holdMarioWaits(void) {
    return gp != NULL && (gp->inBattle || ssBattleBusy() || winCheck() || marioStGetSystemLevel() != 0 ||
                          (G.seq == SEQ_GAME && (!marioChkKey() || !marioChkCtrl())));
}

/* the host: player p's link is down a moment, its seat kept */
static int seatGrace(int p) {
    unsigned long long most = HOLD_GRACE_MS;
    if (p < 2 || p > SS_PLAYERS || !holdOn() || !G.on || !ssNetIsHost() || ssNetLinked(p) || HD.left[p] ||
        K.kickAt[p] != 0 || ssPlayerAway(p) || (seatOf(p) == 0 && subSeatOf(p) == 0)) {
        return 0;
    }
    if (HD.dropAt[p] == 0) {
        HD.dropAt[p] = ssNetMs();
        ssLog("hold: player %d's link is down: the seat kept %d s", p, HOLD_GRACE_MS / 1000);
    }
    if (holder(1) == p && holdMarioWaits()) {
        most = HOLD_MARIO_MS;
    }
    return ssNetMs() - HD.dropAt[p] < most;
}

static int seatGraceAny(void) {
    int p;
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (seatGrace(p)) {
            return 1;
        }
    }
    return 0;
}

/* the host: player p's link was back a moment ago, its words still on their way */
static int seatJustBack(int p) {
    return holdOn() && p >= 2 && p <= SS_PLAYERS && HD.backAt[p] != 0 && ssNetMs() - HD.backAt[p] < HOLD_BACK_MS;
}

/* the host each frame, before the seats are looked at */
static void holdHostFrame(void) {
    int p;
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (ssNetLinked(p) && HD.dropAt[p] != 0) {
            const unsigned long long away = ssNetMs() - HD.dropAt[p];
            HD.dropAt[p] = 0;
            HD.backAt[p] = ssNetMs();
            ssLog("hold: player %d's link is back after %llu ms%s", p, away, seatOf(p) != 0 ? ": the same seat" : "");
        }
    }
}

static void holdSession(int player, int fresh) {
    if (player >= 1 && player <= SS_PLAYERS) {
        HD.left[player] = 0;
        if (fresh) {
            HD.backAt[player] = 0;
            sSaveOut.sent[player] = 0; /* (its game may be another by now: the save at once) */
        }
    }
}

/* the host: that guest leaves for good (C_BYE): its seat isn't kept */
static void holdLeft(int player) {
    if (player >= 2 && player <= SS_PLAYERS) {
        HD.left[player] = 1;
        ssLog("hold: player %d leaves the room: the seat isn't kept", player);
    }
}

/* a guest: the host's link is down a moment, everything goes on here as if it were slow */
static int guestGrace(void) {
    if (!holdOn() || !coopGuestRole() || !C.was || K.bye || K.kicked || K.lostAway || ssPlayerAway(1) ||
        ssNetLinked(1) || portOnlineEndUp()) {
        return 0;
    }
    return K.lostAt == 0 || ssNetMs() - K.lostAt < HOLD_GRACE_MS;
}

/* linked, or as good as (a short drop on either side) */
static int coopLinkKept(void) {
    return ssNetConnected() || (ssNetIsHost() ? seatGraceAny() : guestGrace());
}

/* a guest: how long the host may be gone before the window says so */
static unsigned long long holdWaitMs(void) {
    return holdOn() && !K.lostAway && !ssPlayerAway(1) && handoffWaitName() == NULL ? HOLD_GRACE_MS : 3000;
}

/* player p is drawn here: hereIn, or their word is late or their link down for a short while. Their silence is judged
   by what they promised (Other.sameMs): one who stands still is quiet on purpose */
static int hereDrawn(int p) {
    const Other* o;
    if (hereIn(p)) {
        return 1;
    }
    if (!holdOn() || p < 1 || p > SS_PLAYERS || p == ssNetMe() || !G.pl[p].info.valid || G.pl[p].count == 0 ||
        ssPlayerAway(p) || (p == 1 && (K.bye || K.kicked)) || (ssNetIsHost() && HD.left[p]) ||
        (!ssNetIsHost() && p >= 2 && ssNetLinked(1) && !G.pl[p].rosterIn)) {
        return 0;
    }
    o = &G.pl[p];
    return ssNetMs() - o->lastAt < (unsigned long long)o->sameMs + HOLD_GRACE_MS && o->info.seq == SEQ_GAME &&
           G.seq == SEQ_GAME && !strcmp(o->info.map, gp->currentMapName) && floorSame(o->info.modeFloor, myModeFloor());
}

/* one who has gone quiet past what they promised stands, instead of walking on the spot */
static void holdQuietPose(int p, SsGhostPose* pose) {
    const Other* o = &G.pl[p];
    const size_t n = strlen(pose->anim);
    if (holdOn() && ssNetMs() - o->lastAt > (unsigned long long)o->sameMs + DR_CARRY_MS + PLAYER_SAME_COOP_MAX_MS &&
        n >= 3 && (n == 3 || pose->anim[n - 4] == '_') &&
        (!strcmp(pose->anim + n - 3, "W_1") || !strcmp(pose->anim + n - 3, "R_1"))) {
        pose->anim[n - 3] = 'S';
    }
}

/* ---- the guest's own character, taken and given back ---- */

/* the ghost body (bodiesAt) the host's word of seat s's character is drawn as, -1 none of its own */
static int holdBody(int s) {
    if (s == 1) {
        return 0;
    }
    if (s < 2 || s > 4 || batonMapped(s, NULL)) {
        return -1;
    }
    return s == 2 ? (portBrothersOn() ? 2 : 1) : s;
}

static float holdFar(const float a[3], const Vec* b) {
    const float v[3] = {b->x, b->y, b->z};
    return ndDist(a, v);
}

/* the host's word of it as it would be drawn now, its corrections left out */
static int holdWordAt(int body, float out[3]) {
    SsGhostPose at[OTHER_EASES];
    if (body < 0 || !(bodiesAt(1, at) >> body & 1)) {
        return 0;
    }
    out[0] = at[body].x, out[1] = at[body].y, out[2] = at[body].z;
    return 1;
}

/* the ghost drawn from from[] on: eased onto the host's word of it, or folding in there */
static float holdToGhost(int body, const float from[3]) {
    float w[3], d;
    if (!holdWordAt(body, w)) {
        return 0.0f;
    }
    d = ndDist(from, w);
    memset(&G.pl[1].ease[body], 0, sizeof(G.pl[1].ease[body]));
    if (d < HOLD_FOLD) {
        portNetEaseAdd(&G.pl[1].ease[body], (uint32_t)ssNetMs(), from[0] - w[0], from[1] - w[1], from[2] - w[2]);
    } else {
        HD.foldAt[body] = ssNetMs();
    }
    return d;
}

/* player 1's body, as it is about to be drawn: its fold, the paper turning in from its edge */
static void holdFold(int body, SsGhostPose* pose) {
    if (body >= 0 && body < OTHER_EASES && HD.foldAt[body] != 0) {
        const unsigned long long t = ssNetMs() - HD.foldAt[body];
        if (t >= HOLD_FOLD_MS) {
            HD.foldAt[body] = 0;
        } else {
            pose->dir += 90.0f * (1.0f - (float)t / (float)HOLD_FOLD_MS);
        }
    }
}

/* its character put back where it stands (the frame's own update may have moved it since) */
static void holdStand(void) {
    PartyEntry* party = HD.stands != 0 ? seatParty(HD.stands) : NULL;
    if (party == NULL) {
        return;
    }
    party->position.x = HD.at[0];
    party->position.y = HD.at[1];
    party->position.z = HD.at[2];
    party->velY = party->accelY = party->moveSpeed = 0.0f;
    party->flags2 &= ~PARTY_DISP_FLAG_HIDDEN;
    if (party->animName != NULL) {
        const size_t n = strlen(party->animName);
        if (n > 4 && (!strcmp(party->animName + n - 4, "_W_1") || !strcmp(party->animName + n - 4, "_R_1"))) {
            char still[32];
            const char* name;
            snprintf(still, sizeof(still), "%.*sS_1", (int)(n - 3), party->animName);
            name = ownPoseName(still);
            if (name != NULL) {
                partyChgPose(party, name);
            }
        }
    }
}

/* its way from from[] to where it is, a few frames long, its player's walk on top of it */
static void holdBlend(PartyEntry* party, const float from[3]) {
    OG.blend = HOLD_BLEND;
    OG.blendStep[0] = (party->position.x - from[0]) / HOLD_BLEND;
    OG.blendStep[1] = (party->position.y - from[1]) / HOLD_BLEND;
    OG.blendStep[2] = (party->position.z - from[2]) / HOLD_BLEND;
    party->position.x = from[0];
    party->position.y = from[1];
    party->position.z = from[2];
}

/* the guest each frame, after coopOwnGuestFrame said whose the character is now */
static void holdGuestFrame(void) {
    const int s = seatOf(ssNetMe()), body = holdBody(s), drawn = OG.drawn && OG.seat == s && s >= 2;
    PartyEntry* party = s >= 2 && s <= 4 ? seatParty(s) : NULL;
    const Other* h = &G.pl[1];
    const int field = portStateSyncCoopGuest() && gp != NULL && G.seq == SEQ_GAME && !seqCheckSeq() && !gp->inBattle &&
                      party != NULL && body >= 0 && h->count > 0 && !strcmp(h->info.map, gp->currentMapName) &&
                      h->info.seq == SEQ_GAME;
    float w[3];
    if (!field || (HD.stands != 0 && HD.stands != s) || (HD.was != 0 && HD.was != s)) {
        HD.was = field && drawn ? s : 0;
        HD.stands = 0;
        if (HD.was != 0) {
            HD.wasAt[0] = party->position.x, HD.wasAt[1] = party->position.y, HD.wasAt[2] = party->position.z;
        }
        return;
    }
    if (drawn) {
        if (HD.stands != 0) {
            /* (given back before it was handed over: on from where it stands) */
            HD.stands = 0;
            if (holdFar(HD.at, &party->position) < HOLD_FOLD) {
                holdBlend(party, HD.at);
            }
        } else if (HD.was == 0 && holdWordAt(body, w)) {
            const float d = holdFar(w, &party->position);
            ssLog("hold: own character given back: %.1f units%s", d, holdOn() ? "" : " (at once)");
            if (holdOn() && d > 0.5f && d < HOLD_FOLD && OG.blend == 0) {
                holdBlend(party, w);
            }
        }
        HD.was = s;
        HD.wasAt[0] = party->position.x, HD.wasAt[1] = party->position.y, HD.wasAt[2] = party->position.z;
        return;
    }
    if (HD.was != 0) {
        HD.was = 0;
        if (holdWordAt(body, w)) {
            if (holdOn()) {
                HD.stands = s;
                HD.since = ssNetMs();
                memcpy(HD.at, HD.wasAt, sizeof(HD.at));
            } else {
                ssLog("hold: own character taken: %.1f units (at once)", ndDist(HD.wasAt, w));
            }
        }
    }
    if (HD.stands != 0) {
        const int rtt = ssNetRttMs(1);
        const unsigned long long most = HOLD_STAND_MS + (rtt > 0 ? (rtt < 400 ? rtt : 400) : 100);
        const int have = holdWordAt(body, w);
        if (!have || ndDist(HD.at, w) <= HOLD_MEET || ssNetMs() - HD.since > most) {
            const float d = have ? holdToGhost(body, HD.at) : 0.0f;
            HD.stands = 0;
            ssLog("hold: own character taken: %.1f units after %llu ms", d, ssNetMs() - HD.since);
        } else {
            OG.drawn = 1; /* (its own, not the host's word of it; OG.seat stays 0: nobody walks it) */
            holdStand();
        }
    }
}

/* the host: a seat just held for a talk, a menu or a text: its guest's last reports, still coming, walked to their end
   (portStateSyncCoopPlace), as long as nothing else moves the character. The Start menu and most scenes hold the partners
   (partyCtrlOff), whose own step then never comes to that: coopOwnHostFrame walks them. Before, the character stood in this
   game where the menu caught it, 10 to 25 units short, and its guest's went back there */
static void holdOutBegin(int s, const PartyEntry* party) {
    if (holdOn() && party != NULL && O[s].placed && gp != NULL && G.seq == SEQ_GAME && !seqCheckSeq() &&
        !gp->inBattle && !ssBattleBusy() && !seatBusy(s)) {
        O[s].outUntil = ssNetMs() + HOLD_OUT_MS;
        O[s].outEpoch = O[s].rep.epoch;
        O[s].outAt[0] = party->position.x, O[s].outAt[1] = party->position.y, O[s].outAt[2] = party->position.z;
    }
}

/* the newest from before the guest saw the hold. Those after it, held or of the new epoch, came before it was played
   back and ended the walk 15 to 30 units short */
static const OwnMsg* holdOutLast(int s) {
    int i;
    for (i = O[s].histN - 1; i >= 0; i--) {
        if (O[s].hist[i].epoch == O[s].outEpoch && O[s].hist[i].owned) {
            return &O[s].hist[i];
        }
    }
    return NULL;
}

/* ... and it is there: it stands, not walks on the spot till the menu shuts */
static int holdOutEnded(int s) {
    const OwnMsg* last = holdOutLast(s);
    return last != NULL && (O[s].rep.epoch != O[s].outEpoch || !O[s].rep.owned) && ownTarget(s) >= (long long)last->ms;
}

static int holdOutNow(int s, const PartyEntry* party) {
    const OwnMsg* last;
    int over;
    if (O[s].outUntil == 0) {
        return 0;
    }
    last = holdOutLast(s);
    over = holdOutEnded(s) && ownTarget(s) > (long long)last->ms + 250;
    if (over) {
        const float at[3] = {last->x, last->y, last->z};
        ssLog("hold: seat %d's last steps walked: %.1f units from where its guest left it", s, holdFar(at, &party->position));
    }
    if (last == NULL || over || ssNetMs() > O[s].outUntil || seatBusy(s) ||
        holdFar(O[s].outAt, &party->position) > 0.5f) {
        O[s].outUntil = 0;
        return 0;
    }
    return 1;
}

/* the host: an action's place fits its guest's newest report (its game drew it there), when the host's own drawing of
   the character, a moment behind, isn't near enough */
static int holdActFits(int s, const ActMsg* m, float apart) {
    const float at[3] = {m->x, m->y, m->z}, rep[3] = {O[s].rep.x, O[s].rep.y, O[s].rep.z};
    return holdOn() && apart <= 250.0f && O[s].any && m->epoch == O[s].epoch && O[s].rep.epoch == O[s].epoch &&
           ndDist(at, rep) <= ACT_NEAR;
}

static void holdReset(void) {
    memset(&HD, 0, sizeof(HD));
}
