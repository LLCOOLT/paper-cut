/* What the recorder of how online play feels is told (port/net_feel.h; port/net_feel_core.h says what feeds what), and
 * the same looked at by the tests ($TTYD_LOOK_CHECK=3: a "look: FEEL:" line for a pop, a correction, a throw-back).
 * Included by statesync_pc.c after the parts it looks into. It only looks: nothing of the game's or of what is sent
 * changes here. */

#define FEEL_GONE_MS 15000   /* a link down this long: that player left (sooner: a stall, its place kept) */
#define FEEL_SEEN_MS 250     /* two looks at a character further apart than this say nothing about its way between */
#define FEEL_PUT_UNITS 60.0f /* two places in its own game's words this far apart (and more than a run covers): put there */
#define FEEL_PUT_MS 600
#define FEEL_RUN 8.0f /* the most a character covers in a frame by itself */
#define FEEL_STEP_MS 500
#define FEEL_GONE_SEEN_MS 500 /* a player who is there not drawn for this long: vanished */

static struct {
    int on;
    unsigned long long now, was;
    unsigned long long upAt[SS_PLAYERS + 1]; /* the link last up, 0 never */
    unsigned long long pongAt[SS_PLAYERS + 1], rxAt[SS_PLAYERS + 1], ownMovedAt[SS_PLAYERS + 1];
    unsigned long long drawnAt[SS_PLAYERS + 1]; /* their character last drawn here */
    int vanished[SS_PLAYERS + 1];               /* 1 told; 2 gone while the link was down: told if it comes back */
    int down[SS_PLAYERS + 1], seat[SS_PLAYERS + 1], seatLost[SS_PLAYERS + 1];
    unsigned long long putUntil[PORT_FEEL_CHARS];
    struct {
        float at[3];
        int has;
    } npc[PORT_FEEL_NPCS];
    /* this game's own character at the last look, drawn from this game's walk (ownBy 1) or the host's word (0) */
    int ownHas, ownBy;
    float ownAt[3], ownV[3];
    char ownMap[16];
    unsigned long long ownMs, stepUntil;
    float step, stepAt[3];
    int stepHas;
    /* its presses waited for */
    struct {
        int on;
        float at[3];
        unsigned long long since;
    } press[2];
    float endAt[3];
    int endHas;
    uint16_t raw;
} FL;

static int feelLook(void) {
    static int sOn = -1;
    if (sOn < 0) {
        const char* e = getenv("TTYD_LOOK_CHECK");
        sOn = e != NULL && e[0] == '3';
    }
    return sOn;
}

/* $TTYD_FEEL_PLANT=pop|correction|hold:<seconds> (tests): one such fault every so often, and a line saying so: the
   recorder and the table must find each of them */
static int feelPlant(const char* kind) {
    static unsigned long long sNext;
    static int sEvery = -1;
    static const char* sKind;
    const unsigned long long now = ssNetMs();
    if (sEvery < 0) {
        const char* colon = (sKind = getenv("TTYD_FEEL_PLANT")) != NULL ? strchr(sKind, ':') : NULL;
        sEvery = colon != NULL ? atoi(colon + 1) : 0;
        sNext = now + (unsigned long long)sEvery * 1000u;
    }
    if (sEvery <= 0 || now < sNext || strncmp(sKind, kind, strlen(kind)) != 0) {
        return 0;
    }
    sNext = now + (unsigned long long)sEvery * 1000u;
    ssLog("feel: planted a %s", kind);
    return 1;
}

/* a pose's name ends in a walk or a run */
static int feelWalks(const char* anim) {
    const size_t n = anim != NULL ? strlen(anim) : 0;
    return n >= 3 && (!strcmp(anim + n - 3, "W_1") || !strcmp(anim + n - 3, "R_1")) && (n == 3 || anim[n - 4] == '_');
}

static float feelDist(const float a[3], const float b[3]) {
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

/* whose character that body of player p's word is (0 the player, 1 the partner, 2 Luigi, 3 the follower, 4 the
   companion): the recorder's number of it, -1 none (nobody's, or this game's own) */
static int feelId(int p, int body) {
    int h = 0;
    if (body == 0) {
        return p == 1 && holder(1) == ssNetMe() ? -1 : PORT_FEEL_PLAYER(p);
    }
    if (p == 1 && coopTogether()) {
        const int s = body == 1 ? (portBrothersOn() ? 0 : 2) : body;
        h = s >= 2 && s <= 4 && !seatSub(s) ? holder(s) : 0;
        if (h == ssNetMe()) {
            return -1;
        }
    }
    return h >= 1 && h <= SS_PLAYERS ? PORT_FEEL_PLAYER(h) : body == 1 ? PORT_FEEL_PARTNER(p) : -1;
}

/* that body's place in a word (as its own game had it): 0 it has none */
static int feelBody(const PlayerMsg* m, int body, float out[3]) {
    if (body == 0) {
        out[0] = m->x, out[1] = m->y, out[2] = m->z;
        return 1;
    }
    if (body == 1 ? !m->hasPartner : body == 2 ? !m->hasLuigi : !m->hasHelper[body - 3]) {
        return 0;
    }
    if (body == 1) {
        out[0] = m->px, out[1] = m->py, out[2] = m->pz;
    } else if (body == 2) {
        out[0] = m->lx, out[1] = m->ly, out[2] = m->lz;
    } else {
        out[0] = m->hx[body - 3], out[1] = m->hy[body - 3], out[2] = m->hz[body - 3];
    }
    return 1;
}

/* two of its own game's places further apart than any run: put there (a door's other side, a pipe, a scene) */
static int feelPut(const float a[3], const float b[3], uint32_t ms) {
    return feelDist(a, b) > FEEL_PUT_UNITS + FEEL_RUN * 1.8f * (float)(ms < 5000u ? ms : 5000u) / 16.667f;
}

/* gotPlayer: a place of theirs taken (the newest now) */
static void feelPlayerIn(int from, const PlayerMsg* m) {
    PortNetFeel* f = portNetFeel();
    const Other* o = &G.pl[from];
    const unsigned long long now = ssNetMs();
    unsigned quiet = 0;
    int k;
    if (f == NULL) {
        return;
    }
    if (o->count > 1) {
        const PlayerMsg* b = &o->s[(o->head + SAMPLES - 2) % SAMPLES];
        if (drSame(b, m) && now - FL.ownMovedAt[from] > 200) {
            quiet = sameMsCapped(m->sameMs);
            quiet = quiet > PLAYER_SAME_COOP_MAX_MS ? quiet : PLAYER_SAME_COOP_MAX_MS;
        }
        for (k = 0; k < OTHER_EASES; k++) {
            float a[3], c[3];
            const int id = feelId(from, k);
            if (id >= 0 && feelBody(b, k, a) && feelBody(m, k, c) && feelPut(a, c, m->ms - b->ms)) {
                FL.putUntil[id] = now + FEEL_PUT_MS;
            }
        }
    }
    portNetFeelHeard(f, now, from, 1, m->ms, quiet);
}

/* where a character is drawn held against a newer place of it: how far off it was, 0 too */
static void feelCorrect(int id, float units) {
    if (id < 0) {
        return;
    }
    portNetFeelCorrect(portNetFeel(), ssNetMs(), id, units);
    if (feelLook() && units > 6.0f && ssNetMs() > FL.putUntil[id]) {
        portLookFeel(id, "correction", units);
    }
}

static void feelPlayerFit(int from, int body, float dx, float dy, float dz) {
    feelCorrect(feelId(from, body), sqrtf(dx * dx + dy * dy + dz * dz) + (body == 0 && feelPlant("correction") ? 20.0f : 0.0f));
}

/* the host, gotOwn: a guest's report of its own character taken (the newest in its list now) */
static void feelOwnIn(int from, int s) {
    const OwnMsg* m = &O[s].rep;
    const OwnMsg* b = O[s].histN > 1 ? &O[s].hist[O[s].histN - 2] : NULL;
    const unsigned long long now = ssNetMs();
    unsigned quiet = 0;
    if (portNetFeel() == NULL) {
        return;
    }
    if (b != NULL) {
        const float a[3] = {b->x, b->y, b->z}, c[3] = {m->x, m->y, m->z};
        if (feelDist(a, c) < 0.1f && ownLook(b, m)) {
            quiet = OWN_SAME_MAX_MS;
        } else {
            FL.ownMovedAt[from] = now;
        }
        if (feelPut(a, c, m->ms - b->ms)) {
            FL.putUntil[PORT_FEEL_PLAYER(from)] = now + FEEL_PUT_MS;
        }
    }
    portNetFeelHeard(portNetFeel(), now, from, 1, m->ms, quiet);
}

/* the guest, actAnswered: the host refused one of its actions */
static void feelRefused(const ActMsg* m) {
    portNetFeelCount(portNetFeel(), ssNetMs(), !strncmp(m->name, "too far", 7) ? PORT_FEEL_REFUSED_FAR : PORT_FEEL_REFUSED,
                     ssNetMe(), 1);
}

/* the session is over and this player didn't ask for it */
static void feelSessionLost(void) {
    portNetFeelCount(portNetFeel(), ssNetMs(), PORT_FEEL_LOST_SESSION, 0, 1);
}

/* ---- each frame, after the ghosts ---- */

static int feelLinked(int p) {
    return ssNetIsHost() || p == 1 ? ssNetLinked(p) : ssNetLinked(1) && G.pl[p].info.valid && present(p);
}

static int feelRoute(int p) {
    const int via = ssNetIsHost() ? p : 1;
    if (!ssNetRoom()) {
        return PORT_FEEL_ADDRESS;
    }
    if (!ssNetDirect(via)) {
        return PORT_FEEL_RELAY;
    }
    return portOnl(PORT_ONL_ROUTE) && portTurnReady() ? PORT_FEEL_TURN : PORT_FEEL_DIRECT;
}

/* the line to each player, and what was lost while it was down */
static void feelLinks(PortNetFeel* f) {
    const unsigned long long now = FL.now;
    int p;
    for (p = 1; p <= SS_PLAYERS; p++) {
        const int who = !ssNetIsHost() && p == 1 ? ssNetMe() : p; /* (the host gone: it is this game's own seat) */
        int up;
        if (p == ssNetMe()) {
            continue;
        }
        up = feelLinked(p);
        if (up) {
            if (FL.down[p] && FL.upAt[p] != 0) {
                /* back: in the seat it had, a few seconds from now? */
                FL.seatLost[p] = FL.seat[who] != 0 ? 180 : 0;
                if (FL.vanished[p] == 2) {
                    FL.vanished[p] = 1;
                    portNetFeelCount(f, now, PORT_FEEL_LOST_CHARACTER, p, 1);
                }
            }
            FL.down[p] = 0;
            FL.upAt[p] = now;
            portNetFeelRoute(f, now, p, feelRoute(p));
        } else if (FL.upAt[p] != 0) {
            FL.down[p] = 1;
            if (now - FL.upAt[p] > FEEL_GONE_MS) {
                portNetFeelRoute(f, now, p, PORT_FEEL_NONE);
                FL.upAt[p] = 0;
                FL.vanished[p] = 0;
                FL.seat[p] = 0;
            }
        }
        if (up && (ssNetIsHost() || p == 1)) {
            const long long pong = ssNetPongMs(p), quiet = ssNetQuietMs(p);
            if (pong >= 0 && now - (unsigned long long)pong > FL.pongAt[p] + 5) {
                FL.pongAt[p] = now - (unsigned long long)pong;
                portNetFeelRtt(f, now, p, ssNetRttMs(p));
            }
            if (quiet >= 0 && quiet < 50 && now - (unsigned long long)quiet > FL.rxAt[p] + 5) {
                FL.rxAt[p] = now - (unsigned long long)quiet;
                portNetFeelHeard(f, now, p, 0, 0, 0);
            }
        }
        if (up && FL.seatLost[p] > 0 && --FL.seatLost[p] == 0 && seatOf(who) != FL.seat[who]) {
            portNetFeelCount(f, now, PORT_FEEL_LOST_SEAT, who, 1);
        }
    }
    for (p = 1; p <= SS_PLAYERS; p++) {
        const int link = !ssNetIsHost() && p == ssNetMe() ? 1 : p;
        if (!FL.down[link] && FL.seatLost[link] == 0 && (p == ssNetMe() || FL.upAt[p] != 0)) {
            FL.seat[p] = seatOf(p);
        }
    }
}

/* one character as drawn now */
static void feelPlace(PortNetFeel* f, int id, const float at[3], const char* anim, int unseen) {
    const int flags = (feelWalks(anim) ? PORT_FEEL_WALK : 0) | (FL.now < FL.putUntil[id] ? PORT_FEEL_PUT : 0) |
                      (unseen ? PORT_FEEL_UNSEEN : 0);
    portNetFeelPlace(f, FL.now, id, at[0], at[1], at[2], flags);
    if (feelLook()) {
        portLookPlace(id, at[0], at[1], at[2], flags, anim);
    }
}

/* one who was drawn, is still where this game is by all it knows, and isn't drawn any more */
static void feelVanished(PortNetFeel* f) {
    int p;
    for (p = 1; p <= SS_PLAYERS; p++) {
        const Other* o = &G.pl[p];
        const int here = p != ssNetMe() && FL.upAt[p] != 0 && FL.now - FL.upAt[p] < 10000 && o->info.valid &&
                         !o->info.watch && !o->info.coop && o->info.seq == SEQ_GAME && !o->info.inBattle &&
                         !strcmp(o->info.map, gp->currentMapName) && floorSame(o->info.modeFloor, myModeFloor()) &&
                         !gp->inBattle;
        if (o->ghostShown) {
            FL.vanished[p] = 0;
        } else if (!here) {
            FL.drawnAt[p] = FL.vanished[p] == 2 ? FL.drawnAt[p] : 0;
        } else if (FL.drawnAt[p] != 0 && FL.now - FL.drawnAt[p] > FEEL_GONE_SEEN_MS && !FL.vanished[p]) {
            if (FL.down[p]) {
                FL.vanished[p] = 2; /* (or they left: told once they are back) */
            } else {
                FL.vanished[p] = 1;
                portNetFeelCount(f, FL.now, PORT_FEEL_LOST_CHARACTER, p, 1);
            }
        }
    }
}

/* the others' characters where they are drawn, and by which moment of theirs */
static void feelOthers(PortNetFeel* f) {
    int p, k, s;
    for (p = 1; p <= SS_PLAYERS; p++) {
        SsGhostPose at[OTHER_EASES];
        uint32_t ms = 0;
        int had;
        if (p == ssNetMe() || !G.pl[p].ghostShown) {
            continue;
        }
        had = bodiesAt(p, at);
        for (k = 0; k < OTHER_EASES; k++) {
            const int id = had >> k & 1 ? feelId(p, k) : -1;
            if (id >= 0) {
                float x[3];
                easeIn(p, k, &at[k]);
                x[0] = at[k].x, x[1] = at[k].y, x[2] = at[k].z;
                if (k == 0) {
                    /* (a planted one stays where it went until the next, as a real one does: a step each) */
                    static float sAside;
                    sAside = feelPlant("pop") ? 45.0f - sAside : sAside;
                    x[0] += sAside;
                }
                feelPlace(f, id, x, at[k].anim, 0);
            }
        }
        if (had & 1) {
            FL.drawnAt[p] = FL.now;
            if (ssDrawnMoment(p, &ms)) {
                portNetFeelDrawn(f, FL.now, p, ms);
            }
        }
    }
    for (s = 2; ssNetIsHost() && s <= 4; s++) {
        /* a guest's own character, walked in its game and played back here */
        const int q = holder(s);
        const PartyEntry* party = seatParty(s);
        if (q >= 2 && q <= SS_PLAYERS && party != NULL && O[s].placed && O[s].histN > 0 && !gp->inBattle) {
            const float x[3] = {party->position.x, party->position.y, party->position.z};
            feelPlace(f, PORT_FEEL_PLAYER(q), x, party->animName, (party->flags2 & PARTY_DISP_FLAG_HIDDEN) != 0);
            portNetFeelDrawn(f, FL.now, q, (uint32_t)ownTarget(s));
        }
    }
    feelVanished(f);
}

/* the room's NPCs, drawn where another game has them */
static void feelRoom(PortNetFeel* f) {
    NpcWork* w = gp->inBattle ? NULL : npcGetWorkPtr();
    uint32_t ms = 0;
    int i, any = 0;
    const int owner = roomOwner();
    if (owner != 0) {
        portNetFeelOwner(f, FL.now, owner);
    }
    for (i = 0; i < PORT_FEEL_NPCS; i++) {
        const NpcEntry* npc = w != NULL && i < w->total ? &w->entries[i] : NULL;
        float at[3];
        if (npc == NULL || !(npc->flags & NPC_FLAG_USED) || !portStateSyncNpcFollowed(npc)) {
            FL.npc[i].has = 0;
            continue;
        }
        at[0] = npc->position.x, at[1] = npc->position.y, at[2] = npc->position.z;
        if (FL.npc[i].has && feelDist(at, FL.npc[i].at) > 120.0f) {
            FL.putUntil[PORT_FEEL_NPC(i)] = FL.now + 1; /* (a script put it there: it jumps in its own game too) */
        }
        memcpy(FL.npc[i].at, at, sizeof(at));
        FL.npc[i].has = 1;
        any = 1;
        feelPlace(f, PORT_FEEL_NPC(i), at, npc->currentAnim, (npc->flags & (NPC_FLAG_HIDDEN | NPC_FLAG_NO_DISPLAY)) != 0);
    }
    if (any && ssRoomDrawnMoment(&ms)) {
        portNetFeelDrawnRoom(f, FL.now, ms);
    }
}

/* how far p is from the way between a and a + v (the frame this game's own walk was still ahead) */
static float feelOffWay(const float a[3], const float v[3], const float p[3]) {
    const float vv = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    float t = vv > 0.0001f ? ((p[0] - a[0]) * v[0] + (p[1] - a[1]) * v[1] + (p[2] - a[2]) * v[2]) / vv : 0.0f;
    float q[3];
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    q[0] = a[0] + v[0] * t, q[1] = a[1] + v[1] * t, q[2] = a[2] + v[2] * t;
    return feelDist(p, q);
}

/* a guest's own character (seats 2 to 4) before any easing: 1 with its place */
static int feelOwnAt(int s, float at[3]) {
    SsGhostPose pose[OTHER_EASES];
    const int body = s == 2 ? (portBrothersOn() ? 2 : 1) : s;
    const PartyEntry* party = seatParty(s);
    if (OG.drawn) {
        if (party == NULL) {
            return 0;
        }
        at[0] = party->position.x, at[1] = party->position.y, at[2] = party->position.z;
        return 1;
    }
    if (!(bodiesAt(1, pose) >> body & 1)) {
        return 0;
    }
    at[0] = pose[body].x, at[1] = pose[body].y, at[2] = pose[body].z;
    return 1;
}

/* that character is drawn from its own walk, or from the host's word while the host holds it. As it goes from one to
   the other, the gap between the two is how far the host moved it: the whole of it, eased or not */
static void feelOwn(PortNetFeel* f) {
    const int s = portStateSyncCoopGuest() ? seatOf(ssNetMe()) : 0;
    const int by = OG.drawn != 0;
    float at[3], shown[3];
    const int have = s >= 2 && !gp->inBattle && G.pl[1].ghostShown && feelOwnAt(s, at);
    const int gotShown = have && ndDrawnPos(shown); /* (as it is really shown, an easing included) */
    const int next = have && FL.ownHas && FL.now - FL.ownMs <= FEEL_SEEN_MS &&
                     !strncmp(FL.ownMap, gp->currentMapName, sizeof(FL.ownMap) - 1);
    int i;
    if (next && by != FL.ownBy) {
        const float units = feelOffWay(FL.ownAt, FL.ownV, at) + (feelPlant("hold") ? 25.0f : 0.0f);
        portNetFeelHeld(f, FL.now, units);
        FL.stepUntil = FL.now + FEEL_STEP_MS;
        FL.step = 0.0f;
        if (feelLook() && units > 6.0f) {
            portLookFeel(PORT_FEEL_PLAYER(ssNetMe()), by ? "given-back" : "throw-back", units);
        }
    }
    for (i = 0; i < 3; i++) {
        FL.ownV[i] = next && by == FL.ownBy && feelDist(at, FL.ownAt) < 30.0f ? at[i] - FL.ownAt[i] : 0.0f;
    }
    if (FL.stepUntil != 0) {
        if (gotShown && FL.stepHas) {
            const float past = feelDist(shown, FL.stepAt) - FEEL_RUN * fmaxf((float)(FL.now - FL.was) / 16.667f, 1.0f);
            FL.step = past > FL.step ? past : FL.step;
        }
        if (FL.now > FL.stepUntil) {
            portNetFeelHeldStep(f, FL.now, FL.step);
            FL.stepUntil = 0;
        }
    }
    FL.stepHas = gotShown;
    if (gotShown) {
        memcpy(FL.stepAt, shown, sizeof(shown));
    }
    FL.ownHas = have;
    if (have) {
        FL.ownBy = by;
        FL.ownMs = FL.now;
        memcpy(FL.ownAt, at, sizeof(at));
        snprintf(FL.ownMap, sizeof(FL.ownMap), "%s", gp->currentMapName);
    }
}

static void feelFrame(void) {
    PortNetFeel* f = ssNetConnected() || FL.on ? portNetFeelGo(ssNetMe(), ssNetIsHost()) : NULL;
    if (f == NULL) {
        FL.on = 0;
        return;
    }
    if (!FL.on) {
        memset(&FL, 0, sizeof(FL));
        FL.on = 1;
    }
    FL.was = FL.now;
    FL.now = ssNetMs();
    FL.was = FL.was == 0 ? FL.now : FL.was;
    feelLinks(f);
    if (gp != NULL && G.seq == SEQ_GAME) {
        feelOthers(f);
        feelRoom(f);
        feelOwn(f);
    } else {
        FL.ownHas = 0;
    }
    if (gp != NULL && gp->inBattle && portStateSyncCatchUp() > 2 && !portStateSyncCatchUpHidden() && FL.now - FL.was < 250) {
        portNetFeelCount(f, FL.now, PORT_FEEL_BATTLE_FAST_MS, ssNetMe(), (uint32_t)(FL.now - FL.was));
    }
    portNetFeelDone();
}

/* ---- a press until this game's own character shows it: looked at where the frame's end left it ---- */

/* where this game's own character is drawn: 0 when its player can't move it now */
static int feelMine(float at[3]) {
    const Other* h = &G.pl[1];
    const int s = seatOf(ssNetMe());
    SsGhostPose pose[OTHER_EASES];
    if (s == 0 || gp == NULL || G.seq != SEQ_GAME || gp->inBattle || !h->ghostShown || h->info.keysOff ||
        h->info.paused || winCheck()) {
        return 0;
    }
    if (s >= 2) {
        return OG.seat == s && OG.drawn && feelOwnAt(s, at);
    }
    if (marioLeadsNow()) {
        marioLeadDrawn(at); /* (its own Mario) */
        return 1;
    }
    /* Mario: the host's word of him while the host leads him */
    if (!(bodiesAt(1, pose) & 1)) {
        return 0;
    }
    easeIn(1, 0, &pose[0]);
    at[0] = pose[0].x, at[1] = pose[0].y, at[2] = pose[0].z;
    return 1;
}

static void feelPressed(PortNetFeel* f, int kind) {
    if (!FL.press[kind].on) {
        FL.press[kind].on = 1;
        FL.press[kind].since = ssNetMs();
        memcpy(FL.press[kind].at, FL.endAt, sizeof(FL.endAt));
        portNetFeelPress(f, ssNetMs(), kind, G.frame);
    }
}

static void feelFrameEnd(void) {
    PortNetFeel* f = portNetFeel();
    const PadRec *n = &C.hist[0], *b = &C.hist[1];
    const uint16_t raw = FA.raw, trg = (uint16_t)(raw & ~FL.raw);
    float at[3];
    int k, may;
    if (f == NULL || !portStateSyncCoopGuest()) {
        FL.endHas = 0;
        return;
    }
    may = feelMine(at);
    if (may && FL.endHas) {
        const int seat = seatOf(ssNetMe());
        if (n->sx * n->sx + n->sy * n->sy > 30 * 30 && b->sx * b->sx + b->sy * b->sy < 10 * 10) {
            feelPressed(f, PORT_FEEL_PRESS_WALK);
        }
        if ((trg & PAD_BUTTON_A) && (seat == 1 || (seat == 2 && portBrothersOn()))) {
            feelPressed(f, PORT_FEEL_PRESS_JUMP); /* (Mario and Luigi jump; a partner doesn't) */
        }
    }
    for (k = 0; k < 2; k++) {
        if (!FL.press[k].on) {
            continue;
        }
        if (!may) {
            FL.press[k].on = 0; /* (a talk, a scene, the host holds it: the press belonged to that) */
            portNetFeelUnpress(f, k);
        } else if (k == PORT_FEEL_PRESS_WALK ? feelDist(at, FL.press[k].at) > 0.25f
                                             : fabsf(at[1] - FL.press[k].at[1]) > 0.25f) {
            FL.press[k].on = 0;
            portNetFeelShown(f, ssNetMs(), k, G.frame);
        } else if (ssNetMs() - FL.press[k].since > 3000) {
            FL.press[k].on = 0; /* (the recorder counted it as never seen) */
        }
    }
    FL.endHas = may;
    if (may) {
        memcpy(FL.endAt, at, sizeof(at));
    }
    FL.raw = raw;
}

/* the room left, or a new one: this one's file closed */
static void feelReset(void) {
    portNetFeelEnd();
    memset(&FL, 0, sizeof(FL));
}

/* the newest moment (its own clock) this game has of the one who runs the room's NPCs: 0 nobody else's */
uint32_t ssRoomOwnerNewest(void) {
    const int p = roomOwner();
    const Other* o = p >= 1 && p <= SS_PLAYERS && p != ssNetMe() ? &G.pl[p] : NULL;
    return o != NULL && o->count > 0 ? o->s[(o->head + SAMPLES - 1) % SAMPLES].ms : 0;
}

/* the newest moment (its own clock) this game has of that player: 0 none (tests: statesync_fuzz_pc.inc) */
uint32_t ssPlaceNewest(int player) {
    const Other* o = player >= 1 && player <= SS_PLAYERS ? &G.pl[player] : NULL;
    return o != NULL && o->count > 0 ? o->s[(o->head + SAMPLES - 1) % SAMPLES].ms : 0;
}
