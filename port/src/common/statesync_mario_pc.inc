/* A guest in Mario's seat whose own Mario moves at once (onl-mario1; port/online_wire.h's MarioMsg, the rules in
 * mario_lead_core_pc.c). Included by statesync_pc.c. Off (or with 0.7.0 on either end) SS_MSG_MARIO never goes, the
 * host's word (PlayerMsg.marioEpoch on) is all 0, and both games go the old way: the guest's controller to the host's
 * Mario, and his picture back.
 *
 * The guest: its own Mario is here already, hidden, his keys held (coopFollowFrame). While he leads, that lock is open
 * inside marioMain and nowhere else, so everything the game refuses a held Mario (a pickup, a touch, a talk) stays
 * refused here and is the host's to do. The host: the guest's controller frames played one by one on its own Mario,
 * who is kept on the guest's path. */

#define MARIO_SAY_MS 200   /* a still Mario's place is said this often */
#define MARIO_SAME_MS 300  /* ... and the host waits this long for it */
#define MARIO_EXIT_FLOOR 0x800000 /* a road exit's own floor (evt_bero.c gives it this attribute) */
#define MARIO_FLOORS 24

int ssRoomDrawnMoment(uint32_t* ms); /* statesync_room_pc.c */

_Static_assert(PORT_MARIO_WHY_TALKING == AR_TALKING && PORT_MARIO_WHY_SCENE == AR_SCENE && PORT_MARIO_WHY_MENU == AR_MENU &&
                   PORT_MARIO_WHY_BATTLE == AR_BATTLE && PORT_MARIO_WHY_ROOM == AR_ROOM && PORT_MARIO_WHY_MOVED == AR_MOVED &&
                   PORT_MARIO_WHY_NOTALK == AR_NOTALK && PORT_MARIO_WHY_CANT == AR_CANT &&
                   PORT_MARIO_WHY_BUSYMOVE == AR_BUSYMOVE && PORT_MARIO_WHY_MISMATCH == AR_MISMATCH,
               "the reasons are the co-op's own");
_Static_assert(sizeof(PortMarioPad) == sizeof(PadRec), "a controller's frame");
_Static_assert((int)PORT_MARIO_WAITS == (int)MARIO_WAITS && (int)PORT_MARIO_AT_EXIT == (int)MARIO_AT_EXIT &&
                   (int)PORT_MARIO_ACT_COUNT == (int)MARIO_ACT_COUNT && (int)PORT_MARIO_REWIND == (int)MARIO_G_REWIND,
               "the wire's numbers");

/* the guest */
static struct {
    PortMarioGuest g;
    int leads, stand, run;
    int moves;                /* how the host's Mario moves: MARIO_M_* */
    int puppet;               /* held: this game's own Mario, unhidden, put where and as the host's word has him, so
                                 that every look (a costume, colours, a pack, a Paper Mario 64 sprite) stays on */
    int dirLock;
    int open;                 /* inside marioMain, the lock open */
    int party;                /* ... closed again for partyMain */
    int jumped;               /* a jump began in this marioMain */
    int masked;               /* what he touched is kept here, out of the others' sight */
    HitEntry *front, *frontA, *push, *wall, *head, *hammer, *hammerNew, *standOn, *under;
    int zeroed;               /* the controller kept here while he stands */
    s8 sx, sy, cx, cy;
    u32 button, buttonNew, buttonRepeat, buttonUp;
    PortNetEase ease;         /* his way onto his own place, drawn only */
    MarioMsg said;
    unsigned long long saidMs;
    char off[96];             /* why he doesn't lead, last said */
    unsigned takes, folds;
    float takeMost;
} ML;

/* the host */
static struct {
    PortMarioHost h;
    PortMarioHostOut out;
    int who;                  /* the guest, 0 none */
    uint32_t room;
    unsigned roomFrames;
    char map[16];
    int stripA;               /* back to the old way with A still down: that press is over with */
    int skip, slides, yawOn;
    float yaw;
    int noJump;               /* a check asked for: this frame's A is no jump */
    uint32_t talkWhat;        /* a talk asked for, by whom it is with */
    PortMarioPlace talkAt;
    int talkWait;
    float pre[3];             /* Mario before this frame's step */
    int stepped;
    unsigned logAt, hostWins, settles, holds;
    unsigned long long badSaid;
} MH;

/* drawn off his place for the picture alone (both) */
static struct {
    int on;
    float by[3];
} MD;

static uint32_t marioHash(const char* t) {
    uint32_t h = 2166136261u;
    if (t == NULL || *t == '\0') {
        return 0;
    }
    for (; *t != '\0'; t++) {
        h = (h ^ (uint8_t)*t) * 16777619u;
    }
    return h != 0 ? h : 1;
}

static int marioNumber(float v) {
    return isfinite(v) && fabsf(v) <= 1e5f;
}

int portMarioLeads(void) {
    return ML.leads;
}

/* ---- the room, for the rules ---- */

/* a floor that hasn't moved since it was first asked about */
static int marioFloorStill(HitEntry* hit) {
    static struct { HitEntry* hit; Mtx mtx; unsigned movedAt, at; } sF[MARIO_FLOORS];
    int i, old = 0;
    for (i = 0; i < MARIO_FLOORS; i++) {
        if (sF[i].hit == hit && G.frame - sF[i].at < 600u) {
            if (memcmp(sF[i].mtx, hit->worldMtx, sizeof(sF[i].mtx)) != 0) {
                memcpy(sF[i].mtx, hit->worldMtx, sizeof(sF[i].mtx));
                sF[i].movedAt = G.frame;
            }
            sF[i].at = G.frame;
            return sF[i].movedAt == 0 || G.frame - sF[i].movedAt > 60u;
        }
        if (sF[i].at < sF[old].at) {
            old = i;
        }
    }
    sF[old].hit = hit;
    memcpy(sF[old].mtx, hit->worldMtx, sizeof(sF[old].mtx));
    sF[old].movedAt = 0;
    sF[old].at = G.frame;
    return 1;
}

static HitEntry* marioRay(const float a[3], const float b[3], float n[3], float at[3]) {
    Vec from = {a[0], a[1], a[2]}, dir, pos = {0.0f, 0.0f, 0.0f}, nrm = {0.0f, 0.0f, 0.0f};
    f32 dist = ndDist(a, b);
    HitEntry* hit;
    if (dist < 0.01f) {
        return NULL;
    }
    dir.x = (b[0] - a[0]) / dist, dir.y = (b[1] - a[1]) / dist, dir.z = (b[2] - a[2]) / dist;
    hit = marioHitCheckVec(&from, &dir, &pos, &nrm, &dist);
    n[0] = nrm.x, n[1] = nrm.y, n[2] = nrm.z;
    at[0] = pos.x, at[1] = pos.y, at[2] = pos.z;
    return hit;
}

static int marioFloorAt(void* ctx, float x, float y, float z, float up, float down, PortMarioFloor* out) {
    const float a[3] = {x, y + up, z}, b[3] = {x, y - down, z};
    float n[3], at[3];
    HitEntry* hit = marioRay(a, b, n, at);
    (void)ctx;
    if (hit == NULL || n[1] < 0.5f) {
        return 0;
    }
    out->y = at[1];
    out->name = marioHash(hitGetName(hit));
    out->still = marioFloorStill(hit) && !(hitGetAttr(hit) & (HIT_ATTR_DEEP_WATER | HIT_ATTR_SPIKES));
    return 1;
}

static int marioWallAt(void* ctx, const float a[3], const float b[3]) {
    float n[3], at[3];
    (void)ctx;
    return marioRay(a, b, n, at) != NULL && fabsf(n[1]) < 0.7f;
}

static const PortMarioWorld kMarioWorld = {NULL, marioFloorAt, marioWallAt};

static void marioPlaceNow(PortMarioPlace* p) {
    const MarioWork* m = marioGetPtr();
    memset(p, 0, sizeof(*p));
    p->x = m->position.x, p->y = m->position.y, p->z = m->position.z;
    p->vy = m->jumpVelocityY;
    p->speed = m->baseSpeed;
    p->dir = revise360(m->moveDirection);
    p->face = revise360(m->displayDirection);
    p->ground = m->hitobjStandOn != NULL ? marioHash(hitGetName(m->hitobjStandOn)) : 0;
    p->motion = (uint8_t)m->currMotionId;
    p->sub = (uint8_t)m->currSubMotionId;
    p->flags = (uint16_t)(((m->flags & MARIO_FLAG_IS_JUMPING) ? PORT_MARIO_JUMPING : 0) |
                          ((m->flags & MARIO_FLAG_IS_FALLING) ? PORT_MARIO_FALLING : 0) |
                          ((m->flags & MARIO_FLAG_PAPER_MODE) ? PORT_MARIO_IS_PAPER : 0) |
                          ((m->flags & MARIO_FLAG_TUBE_MODE) ? PORT_MARIO_IS_TUBE : 0));
    if (!(p->flags & (PORT_MARIO_JUMPING | PORT_MARIO_FALLING)) && m->airTimer == 0) {
        p->flags |= PORT_MARIO_GROUND;
    }
}

/* Mario as he always is: not Peach, Bowser, the 8-bit one or the one in the background */
static int marioNormal(void) {
    const MarioWork* m = marioGetPtr();
    return m != NULL && (m->flags & MARIO_FLAG_ACTIVE) && m->characterId == 0 && marioBgmodeChk() != TRUE &&
           !(m->flags & (MARIO_FLAG_IS_8_BIT | MARIO_FLAG_BG_MODE | MARIO_FLAG_IS_SHADOW_MARIO));
}

/* the host's Mario as this guest sees him: their own pick and costume, led or held, so he never changes clothes at a
   talk. How he moves is the host's game's (portMarioLeadMoves) */
static void marioOwnLook(SsGhostPose* me) {
    if (seatOf(ssNetMe()) == 1 && portOnl(PORT_ONL_MARIO) && portStateSyncCoopGuest() && ML.g.haveWord) {
        me->chr = portPlayAs();
        me->costume = sOwnCostume;
    }
}

static int marioFieldNow(void) {
    return gp != NULL && G.seq == SEQ_GAME && !seqCheckSeq() && !gp->inBattle && !ssBattleBusy();
}

static unsigned marioGroupsOn(void) {
    return portOnlMarioGroups(MARIO_G_WALK) & MARIO_G_ALL;
}

/* ---- the messages ---- */

/* the host: from the guest who holds Mario's seat */
static void gotMario(int from, const uint8_t* p, size_t n) {
    MarioMsg m;
    PortMarioSay s;
    int i, r;
    if (!ssNetIsHost() || !(ssNetAbil(from) & SS_ABIL_MARIO)) {
        wireDrop(from, 100 + SS_MSG_MARIO, "not from a game that leads Mario");
        return;
    }
    if (n < sizeof(m)) {
        wireDrop(from, 100 + SS_MSG_MARIO, "too short");
        return;
    }
    if (from < 2 || holder(1) != from || MH.who != from) {
        return; /* (the seat changed hands while it was on its way) */
    }
    memcpy(&m, p, sizeof(m));
    if (!marioNumber(m.x) || !marioNumber(m.y) || !marioNumber(m.z) || !marioNumber(m.rx) || !marioNumber(m.ry) ||
        !marioNumber(m.rz) || m.motion > MARIO_MOTION_DUMMY || (m.flags & ~MARIO_FLAGS_ALL)) {
        wireDrop(from, 100 + SS_MSG_MARIO, "a place or a move no Mario has");
        return;
    }
    memset(&s, 0, sizeof(s));
    for (i = 0; i < 2; i++) {
        if (m.act[i].kind >= MARIO_ACT_COUNT) {
            wireDrop(from, 100 + SS_MSG_MARIO, "a press there isn't");
            return;
        }
        s.act[i].seq = m.act[i].seq;
        s.act[i].kind = m.act[i].kind;
        s.act[i].pad = m.act[i].frame;
        s.act[i].what = m.act[i].target;
    }
    if (m.face != 0 && (m.face < OWN_FACE - 1000 || m.face > OWN_FACE + 3600)) {
        m.face = 0;
    }
    s.ms = m.ms, s.epoch = m.epoch, s.pad = m.padFrame, s.seen = m.seen;
    s.at.x = m.x, s.at.y = m.y, s.at.z = m.z;
    s.at.vy = (float)m.vy / 100.0f, s.at.speed = (float)m.speed / 100.0f;
    s.at.dir = (float)m.dir / 10.0f;
    s.at.face = m.face != 0 ? (float)(m.face - OWN_FACE) / 10.0f : s.at.dir;
    s.at.motion = m.motion, s.at.sub = m.sub, s.at.flags = m.flags, s.at.ground = m.ground;
    r = portMarioHostSay(&MH.h, (uint32_t)ssNetMs(), &kMarioWorld, &s);
    if (r > PORT_MARIO_SAY_OLD && ssNetMs() - MH.badSaid > 2000) {
        MH.badSaid = ssNetMs();
        ssLog("mario: player %d's place not taken (%s)", from,
              r == PORT_MARIO_SAY_BROKEN  ? "no place at all"
              : r == PORT_MARIO_SAY_FAST  ? "too far for the time"
              : r == PORT_MARIO_SAY_HIGH  ? "too high"
              : r == PORT_MARIO_SAY_AHEAD ? "too many frames"
                                          : "not where he was given back");
    }
}

/* the guest: the host's word as it came: only player 1's, and only values a host sends */
static void coopMarioWordCheck(int from, PlayerMsg* m) {
    PortMarioWord w;
    if (from != 1 || ssNetIsHost() || !(ssNetAbil(1) & SS_ABIL_MARIO)) {
        m->marioEpoch = m->marioPad = m->marioGround = 0;
        m->marioHeld = m->marioMotion = m->marioActSeq = m->marioActWhy = 0;
        m->marioRun = m->marioGroups = 0;
        return;
    }
    if (m->marioHeld >= AR_COUNT) {
        m->marioHeld = AR_HOSTBUSY; /* (held, for a reason this game has no words for) */
    }
    if (m->marioActWhy >= AR_COUNT) {
        m->marioActWhy = AR_CANT;
    }
    if (m->marioMotion > MARIO_MOTION_DUMMY) {
        m->marioMotion = 0;
    }
    if (m->marioRun > 1000) {
        m->marioRun = 0;
    }
    m->marioGroups &= MARIO_G_ALL | MARIO_M_ALL;
    if (m->marioEpoch == 0 || seatOf(ssNetMe()) != 1) {
        return;
    }
    memset(&w, 0, sizeof(w));
    w.ms = m->ms, w.epoch = m->marioEpoch, w.pad = m->marioPad;
    w.at.x = m->x, w.at.y = m->y, w.at.z = m->z, w.at.dir = w.at.face = m->dir;
    w.at.motion = m->marioMotion;
    w.at.ground = m->marioGround;
    w.held = m->marioHeld, w.actSeq = m->marioActSeq, w.actWhy = m->marioActWhy;
    w.run = m->marioRun, w.groups = m->marioGroups & MARIO_G_ALL;
    ML.moves = m->marioGroups & MARIO_M_ALL;
    portMarioGuestWord(&ML.g, (uint32_t)ssNetMs(), &w);
}

/* the host's word, as it goes out (sendPlayer) */
static void coopMarioFill(PlayerMsg* m) {
    const MarioWork* mario = marioGetPtr();
    const PortMarioWord* w = &MH.out.word;
    if (MH.who == 0 || w->epoch == 0 || mario == NULL) {
        return;
    }
    m->marioEpoch = w->epoch;
    m->marioPad = w->pad;
    if (MH.out.state == PORT_MARIO_HOST_LEAD) {
        m->marioPad = MH.h.next - 1 + (uint32_t)MH.h.ranOn; /* (written after this frame's step: the place it has) */
    }
    m->marioHeld = w->held;
    m->marioMotion = (uint8_t)mario->currMotionId;
    m->marioActSeq = w->actSeq;
    m->marioActWhy = w->actWhy;
    m->marioRun = w->run;
    m->marioGroups = (uint16_t)(w->groups | (portLuigiHighJump() ? MARIO_M_HIGH_JUMP : 0) |
                                (portPlayAs() == PORT_PLAY_AS_PEACH ? MARIO_M_PARASOL : 0) |
                                (portFunOn(PORT_FUN_MOON_GRAVITY) ? MARIO_M_MOON : 0));
    m->marioGround = mario->hitobjStandOn != NULL ? marioHash(hitGetName(mario->hitobjStandOn)) : 0;
}

/* ---- the host's Mario ---- */

static NpcEntry* marioNpcBy(uint32_t what) {
    NpcWork* w = npcGetWorkPtr();
    int i;
    for (i = 0; w != NULL && what != 0 && i < w->total; i++) {
        NpcEntry* npc = &w->entries[i];
        if ((npc->flags & NPC_FLAG_ACTIVE) && !(npc->flags & NPC_FLAG_ENEMY) && npc->talkEvt &&
            marioHash(npc->description) == what) {
            return npc;
        }
    }
    return NULL;
}

struct NpcEntry* portMarioLeadTalk(void) {
    NpcEntry* npc;
    MarioWork* m = marioGetPtr();
    float at[3], reach;
    if (MH.talkWhat == 0 || MH.talkWait > 0 || (npc = marioNpcBy(MH.talkWhat)) == NULL) {
        return NULL;
    }
    at[0] = npc->position.x, at[1] = npc->position.y, at[2] = npc->position.z;
    reach = 0.5f * (m->wPlayerCollisionBox.x + npc->width) + 10.0f;
    if (!portMarioTalkFits(&MH.talkAt, at, NULL, reach)) {
        return NULL;
    }
    MH.talkWait = 1;
    m->displayDirectionTarget = revise360(angleABf(m->position.x, m->position.z, at[0], at[2]));
    return npc;
}

int portMarioLeadSkip(void) {
    MarioWork* m = marioGetPtr();
    if (!MH.skip && !ML.puppet) {
        return 0;
    }
    m->buttonTrg = m->buttonRepeat = m->buttonUp = 0; /* (a press counts once) */
    return 1;
}

float portMarioLeadStickYaw(float own) {
    return MH.yawOn ? MH.yaw : own;
}

static void marioHostGone(void) {
    if (MH.who != 0) {
        ssLog("mario: player %d's no more", MH.who);
        portMarioHostReset(&MH.h);
        memset(&MH.out, 0, sizeof(MH.out));
    }
    MH.who = 0;
    MH.skip = MH.slides = MH.yawOn = MH.noJump = MH.stepped = 0;
    MH.talkWhat = 0;
}

/* tests: $TTYD_ONL_MARIO_END=<frame>: from then on, 2 seconds long, the host leads him the old way with the guest's
   controller, he stands free; how far he went in the first of them is said (the stick is let go: nowhere) */
static int marioEndTest(const MarioWork* m) {
    static int sAt = -1;
    static float sX, sZ;
    if (sAt < 0) {
        const char* v = getenv("TTYD_ONL_MARIO_END");
        sAt = v != NULL ? (int)strtol(v, NULL, 10) : 0;
    }
    if (sAt <= 0 || G.frame < (unsigned)sAt || G.frame >= (unsigned)sAt + 120u) {
        return 0;
    }
    if (G.frame == (unsigned)sAt) {
        sX = m->position.x, sZ = m->position.z;
        ssLog("test: the guest's lead ends (it %s)", MH.out.state == PORT_MARIO_HOST_LEAD ? "led" : "didn't lead");
    } else if (G.frame == (unsigned)sAt + 60u) {
        ssLog("test: a second after the lead's end Mario has moved %.1f units", hypotf(m->position.x - sX, m->position.z - sZ));
    }
    return 1;
}

/* the host: how far from his place he is drawn after the guest's was taken over. It goes to nothing at a third of a
   run or a twelfth a frame: on the screen he hurries there, he doesn't jump */
static float sGlide[3];
static void marioGlide(float by[3]) {
    const float d = sqrtf(sGlide[0] * sGlide[0] + sGlide[1] * sGlide[1] + sGlide[2] * sGlide[2]);
    const float step = d / 12.0f > 0.8f ? d / 12.0f : 0.8f;
    int i;
    if (!(d > step) || d > 150.0f) {
        sGlide[0] = sGlide[1] = sGlide[2] = 0.0f; /* (there; or too far to walk it) */
        return;
    }
    for (i = 0; i < 3; i++) {
        sGlide[i] *= 1.0f - step / d;
        by[i] += sGlide[i];
    }
}

/* the host each frame, as its controllers are read (coopApplyPad), before anything of the frame ran */
static void marioHostFrame(void) {
    const int p = holder(1);
    const int able = p >= 2 && portOnl(PORT_ONL_MARIO) && portStateSyncCoopHost() &&
                     ((ssNetAbil(p) & SS_ABIL_MARIO) || (MH.who == p && seatGrace(p)));
    MarioWork* m = marioGetPtr();
    PortMarioHostIn in;
    const PortMarioHostOut was = MH.out;
    static uint32_t frameAt, stoodAt, stoodMs;
    MH.skip = MH.slides = MH.yawOn = MH.noJump = MH.stepped = 0;
    if (!able || m == NULL || gp == NULL) {
        marioHostGone();
        return;
    }
    if (MH.who != p) {
        marioHostGone();
        portMarioHostReset(&MH.h);
        MH.who = p;
        MH.roomFrames = 0;
        ssLog("mario: player %d may lead Mario (groups %#x)", p, marioGroupsOn());
    }
    if (strcmp(MH.map, gp->currentMapName) != 0 || G.roomFrames < MH.roomFrames) {
        snprintf(MH.map, sizeof(MH.map), "%s", gp->currentMapName);
        MH.room++;
    }
    MH.roomFrames = G.roomFrames;
    if (MH.talkWhat != 0 && ++MH.talkWait > 2) {
        /* (asked for a frame ago: did it start?) */
        const int began = gp->fbatData != NULL && ((FieldBattleData*)gp->fbatData)->mode == 2;
        ssLog("mario: player %d's talk %s", p, began ? "started" : "didn't start: too far, or nobody there");
        portMarioHostAnswer(&MH.h, began ? PORT_MARIO_WHY_NONE : PORT_MARIO_WHY_NOTALK);
        MH.talkWhat = 0;
    }
    memset(&in, 0, sizeof(in));
    in.now = (uint32_t)ssNetMs();
    if (frameAt != 0 && in.now - frameAt > 150u && in.now - frameAt < 60000u) {
        stoodMs = in.now - frameAt, stoodAt = in.now; /* (a loading PC, a dragged window) */
    }
    frameAt = in.now;
    in.rttMs = (uint32_t)(ssNetRttMs(p) > 0 ? ssNetRttMs(p) : 0);
    in.groups = (int)marioGroupsOn();
    in.may = G.seq == SEQ_GAME && marioNormal() && !marioLeadRoomOff(gp->currentMapName) && G.pl[p].info.valid &&
             G.pl[p].info.seq == SEQ_GAME && !strcmp(G.pl[p].info.map, gp->currentMapName) && !marioEndTest(m);
    in.free = marioFieldNow() && marioStGetSystemLevel() == 0 && m->keyOffCount == 0 && m->ctrlOffCount == 0 &&
              sMarioMenuHold == 0 && !winCheck() && !G.pl[p].info.keysOff;
    in.why = gp->inBattle || ssBattleBusy()                                ? PORT_MARIO_WHY_BATTLE
             : seqCheckSeq() || G.seq != SEQ_GAME                          ? PORT_MARIO_WHY_ROOM
             : sMarioMenuHold != 0 || winCheck() || G.pl[p].info.keysOff ? PORT_MARIO_WHY_MENU
                                                                           : PORT_MARIO_WHY_SCENE;
    in.room = MH.room;
    in.run = (int)lroundf(100.0f * gPortRunSpeed * portWalkBoost());
    if (m->playerGravity > 0.0f && m->playerGravity < 0.9f) {
        in.rise = 120.0f, in.air = 80.0f;
    }
    in.hover = portPlayAs() == PORT_PLAY_AS_PEACH ? PORT_PARASOL_FRAMES : 0.0f;
    in.sameMs = MARIO_SAME_MS;
    marioPlaceNow(&in.mario);
    if (m->floorMove.x != 0.0f || m->floorMove.z != 0.0f ||
        (m->hitobjStandOn != NULL && !marioFloorStill(m->hitobjStandOn))) {
        in.free = 0;
        in.why = PORT_MARIO_WHY_BUSYMOVE; /* (a floor that carries him: each game's runs on its own clock) */
    }
    portMarioHostFrame(&MH.h, &in, &kMarioWorld, &MH.out);
    if (MH.out.state != was.state) {
        static const char* const kState[] = {"none", "held", "awaited", "late", "led by", "slides to", "shut"};
        ssLog("mario: %s player %d (epoch %u, why %d, lost to %d) at (%.1f, %.1f, %.1f)",
              MH.out.state <= PORT_MARIO_HOST_SHUT ? kState[MH.out.state] : "?", p, MH.h.epoch, MH.h.why, MH.h.lostTo,
              in.mario.x, in.mario.y, in.mario.z);
    }
    if (MH.out.hostWon || MH.out.guestWon) {
        const PortMarioPlace* g = MH.h.paths > 0 ? &MH.h.path[MH.h.paths - 1].at : &in.mario;
        const float d = sqrtf((g->x - in.mario.x) * (g->x - in.mario.x) + (g->z - in.mario.z) * (g->z - in.mario.z));
        char still[64] = "";
        if (in.now - stoodAt < 2000u && stoodMs != 0) {
            snprintf(still, sizeof(still), "; this game stood still %u ms, %u ms ago", stoodMs, in.now - stoodAt);
        }
        ssLog("mario: %s (lost to %d, %.1f apart)%s", MH.out.hostWon ? "the host's place won" : "the guest was right",
              MH.h.lostTo, d, still);
    }
    MH.pre[0] = in.mario.x, MH.pre[1] = in.mario.y, MH.pre[2] = in.mario.z;
    if (MH.out.move != PORT_MARIO_MOVE_NONE && marioNumber(MH.out.to[0]) && marioNumber(MH.out.to[1]) &&
        marioNumber(MH.out.to[2])) {
        m->position.x = MH.out.to[0], m->position.y = MH.out.to[1], m->position.z = MH.out.to[2];
        if (MH.out.move == PORT_MARIO_MOVE_SLIDE) {
            /* (drawn, he follows at little more than a run: marioGlide) */
            sGlide[0] += MH.pre[0] - MH.out.to[0], sGlide[1] += MH.pre[1] - MH.out.to[1];
            sGlide[2] += MH.pre[2] - MH.out.to[2];
            m->flags &= ~(u32)(MARIO_FLAG_IS_JUMPING | MARIO_FLAG_IS_FALLING);
            m->airTimer = 0;
            m->baseSpeed = 0.0f;
            marioClearJumpPara();
            if (m->currMotionId != MARIO_MOTION_STAY) {
                marioChgMot(MARIO_MOTION_STAY);
            }
            MH.slides = 1;
        }
    }
    MH.skip = MH.out.skip || MH.slides;
    MH.stepped = MH.out.state == PORT_MARIO_HOST_LEAD && !MH.skip;
    if (MH.out.start == PORT_MARIO_ACT_JUMP) {
        ssLog("mario: a jump whose controller frames were lost: started now");
        marioChgMot(MARIO_MOTION_JUMP);
    }
    if (MH.out.ask == PORT_MARIO_ACT_TALK) {
        MH.talkWhat = MH.out.askWhat;
        MH.talkAt = MH.out.askAt;
        MH.talkWait = 0;
        if (MH.talkWhat == 0) {
            portMarioHostAnswer(&MH.h, PORT_MARIO_WHY_NOTALK);
        }
    } else if (MH.out.ask != 0) {
        portMarioHostAnswer(&MH.h, PORT_MARIO_WHY_NONE); /* (marioHostPad presses it, this frame) */
    }
    if (G.frame - MH.logAt >= 1800u) {
        MH.logAt = G.frame;
        ssLog("mario: so far: the host's place won %u, the guest's %u, held %u; pulled %.2f units a frame on average, "
              "%.1f at most, %.1f apart at most; frames dropped %u, skipped %u, filled in %u, late jumps %u, stood %u",
              MH.h.hostWins, MH.h.settles, MH.h.holds, MH.h.pulls ? MH.h.pullSum / MH.h.pulls : 0.0, MH.h.pullMost,
              MH.h.apartMost, MH.h.dropped, MH.h.skips, MH.h.filled, MH.h.lateJumps, MH.h.letGo);
    }
}

/* the host: controller frames from the guest in Mario's seat (gotPad) */
static void marioHostGotPad(int from, uint32_t frame, const PadRec* rec, int n) {
    if (MH.who == from) {
        portMarioHostPad(&MH.h, (uint32_t)ssNetMs(), frame, (const PortMarioPad*)rec, n);
    }
}

/* the host: seat 1's controller this frame, 1 set here (else the old way) */
static int marioHostPad(PADStatus* pad, int q) {
    PadRec r;
    if (MH.who == 0 || MH.out.padKind == PORT_MARIO_PAD_TODAY) {
        return 0;
    }
    while (C.in[q].count > 0) {
        C.in[q].cur = C.in[q].q[C.in[q].head]; /* (the old way goes on from the newest, not from before he led) */
        padDropOldest(q);                      /* (played from the rules' own list) */
    }
    if (PORT_PLAYER_MENU_MARK(C.in[q].cur.a)) {
        C.in[q].cur.a = 0;
    }
    C.in[q].owed = C.in[q].shown = 0;
    memset(&r, 0, sizeof(r));
    if (MH.out.padKind == PORT_MARIO_PAD_PLAY) {
        const PortMarioPad* a = &MH.out.pad;
        const uint16_t yaw = (uint16_t)(a->yaw[0] | (a->yaw[1] << 8));
        memcpy(&r, a, sizeof(r));
        if (yaw != 0) {
            MH.yaw = (float)(yaw - 1) * (360.0f / 65000.0f);
            MH.yawOn = 1;
        }
    }
    if (MH.out.ask == PORT_MARIO_ACT_CHECK) {
        r.button |= PAD_BUTTON_A;
        MH.noJump = 1;
    } else if (MH.out.ask == PORT_MARIO_ACT_PARTNER) {
        r.button |= PAD_BUTTON_X;
    }
    padFrom(pad, &r);
    MH.stripA = !(r.button & PAD_BUTTON_A); /* (down for him already, a float's: it stays down) */
    return 1;
}

/* the old way again: an A that was down all along is no new press */
static void marioHostStrip(PADStatus* pad) {
    if (MH.stripA) {
        if (pad->button & PAD_BUTTON_A) {
            pad->button &= (u16)~PAD_BUTTON_A;
        } else {
            MH.stripA = 0;
        }
    }
}

/* the moment the guest who leads Mario drew the enemies at, where the host has him now (port/seen_touch.h) */
int ssMarioSeatSeen(uint32_t* seen, uint32_t* epoch) {
    *seen = MH.who != 0 ? portMarioHostSeen(&MH.h) : 0;
    *epoch = MH.h.epoch;
    return *seen != 0;
}

/* how long nothing was heard of him (ms): 1, or 0 with no guest leading him */
int ssMarioSeatSilent(uint32_t* ms) {
    if (MH.who == 0 || MH.h.state != PORT_MARIO_HOST_LEAD) {
        return 0;
    }
    *ms = (uint32_t)ssNetMs() - MH.h.heardAt;
    return 1;
}

static int sHitsWas;

int portMarioLeadHitsBegin(void) {
    sHitsWas = 0;
    if (MH.who == 0) {
        return 1;
    }
    if (MH.slides || portSeenTouchQuiet(1)) {
        return 0;
    }
    sHitsWas = portSeenTouchBegin(1);
    return 1;
}

void portMarioLeadHitsEnd(struct NpcEntry* hit) {
    if (MH.who != 0 && !MH.slides) {
        portSeenTouchHit(hit);
        portSeenTouchEnd(sHitsWas);
    }
}

/* ---- the guest's Mario ---- */

static void marioLeadStop(void) {
    ML.leads = ML.stand = ML.puppet = 0;
    ML.masked = 0;
    memset(&ML.ease, 0, sizeof(ML.ease));
}

/* he starts where the host's stands, with nothing begun */
static void marioLeadPlace(const PortMarioPlace* to) {
    MarioWork* m = marioGetPtr();
    if (m->flags & MARIO_FLAG_TUBE_MODE) {
        marioRollForceCancel();
    }
    if (m->flags & MARIO_FLAG_PAPER_MODE) {
        marioSlitForceCancel();
    }
    m->flags &= ~(u32)(MARIO_FLAG_IS_JUMPING | MARIO_FLAG_IS_FALLING | MARIO_FLAG_IS_STEPPING | MARIO_FLAG_STOP_AIR_MOVEMENT |
                       MARIO_FLAG_HAS_INPUT_JUMP | MARIO_FLAG_IS_PUSHING);
    m->position.x = to->x, m->position.y = to->y, m->position.z = to->z;
    m->airTimer = 0;
    m->baseSpeed = 0.0f;
    marioClearJumpPara();
    m->hitobjFront = m->hitobjFrontA = m->hitobjPush = m->hitobjWall = m->hitobjHead = NULL;
    m->hitobjHammer = m->hitobjHammerNew = m->hitobjStandOn = m->hitobjUnder = m->hitobjJumpFrom = NULL;
    m->displayDirection = m->displayDirectionTarget = m->moveDirection = revise360(to->dir);
    m->dispFlags &= ~(u32)(MARIO_DISP_FLAG_ANIM_SET_2 | MARIO_DISP_FLAG_REAR_POSE); /* (marioPuppet's) */
    marioChgMot(MARIO_MOTION_STAY); /* (from its first frame: the pose too) */
}

/* the host's Mario as he is drawn here, worn by this game's own: 0 a model he hasn't (the ghost is drawn then) */
static int marioPuppet(SsGhostPose* me) {
    MarioWork* m = marioGetPtr();
    int i;
    for (i = 0; i < 3 && (m->paperAnimGroupId[i] < 0 || strcmp(poseModel(m->paperAnimGroupId[i]), me->model) != 0); i++) {
    }
    if (i == 3 || me->anim[0] == '\0') {
        return 0;
    }
    holdFold(0, me);
    m->position.x = me->x, m->position.y = me->y, m->position.z = me->z;
    m->displayDirection = m->displayDirectionTarget = revise360(me->dir);
    m->moveDirection = m->displayDirection;
    marioChgPose(me->anim);
    m->dispFlags &= ~(u32)(MARIO_DISP_FLAG_HIDDEN | MARIO_DISP_FLAG_ANIM_SET_2 | MARIO_DISP_FLAG_REAR_POSE);
    m->dispFlags |= i == 2 ? MARIO_DISP_FLAG_ANIM_SET_2 : i == 1 ? MARIO_DISP_FLAG_REAR_POSE : 0;
    return 1;
}

static void coopMarioGuestFrame(void) {
    const Other* h = &G.pl[1];
    MarioWork* m = marioGetPtr();
    PortMarioGuestIn in;
    PortMarioGuestOut out;
    SsGhostPose me, partner, luigi;
    int hasPartner = 0, hasLuigi = 0, ghost;
    const int seat = seatOf(ssNetMe()) == 1;
    const char* why = NULL;
    if (!seat || m == NULL || gp == NULL || !portOnl(PORT_ONL_MARIO) ||
        !((ssNetAbil(1) & SS_ABIL_MARIO) || (ML.g.state != PORT_MARIO_OFF && guestGrace()))) {
        if (ML.leads || ML.puppet || ML.g.state != PORT_MARIO_OFF) {
            marioLeadStop();
            portMarioGuestReset(&ML.g);
        }
        return;
    }
    memset(&in, 0, sizeof(in));
    in.now = (uint32_t)ssNetMs();
    in.rttMs = (uint32_t)(ssNetRttMs(1) > 0 ? ssNetRttMs(1) : 0);
    in.pad = C.padFrame;
    in.groups = (int)marioGroupsOn();
    why = !portStateSyncCoopGuest() || !(present(1) || guestGrace()) || h->count == 0 ? "no word from the host"
          : !marioFieldNow() || h->info.seq != SEQ_GAME                               ? "not in the field"
          : strcmp(h->info.map, gp->currentMapName) != 0                              ? "not in the host's room"
          : !marioNormal()                                                            ? "another Mario"
          : marioLeadRoomOff(gp->currentMapName)                                      ? "a room of moving floors"
                                                                                      : NULL;
    in.may = why == NULL;
    in.locked = !(m->keyOffCount == 1 && ssKeysHeld()) || m->ctrlOffCount != 0 || winCheck() ||
                marioStGetSystemLevel() != 0 || m->floorMove.x != 0.0f || m->floorMove.z != 0.0f ||
                (ML.leads && ML.standOn != NULL && ML.masked && !marioFloorStill(ML.standOn));
    if (in.may && in.locked) {
        why = "held in this game";
    }
    in.exitFloor = ML.leads && ML.masked && ML.standOn != NULL && (hitGetAttr(ML.standOn) & MARIO_EXIT_FLOOR) != 0;
    marioPlaceNow(&in.own);
    if (ML.masked) {
        in.own.ground = ML.standOn != NULL ? marioHash(hitGetName(ML.standOn)) : 0;
    }
    ghost = (in.may || (why != NULL && !strcmp(why, "a room of moving floors"))) &&
            interpolate(1, &me, &partner, &hasPartner, &luigi, &hasLuigi);
    if (ghost) {
        in.ghost[0] = me.x, in.ghost[1] = me.y, in.ghost[2] = me.z;
    } else {
        memcpy(in.ghost, &in.own.x, sizeof(in.ghost));
    }
    {
        const int waited = ML.g.state == PORT_MARIO_WAIT;
        portMarioGuestFrame(&ML.g, &in, &out);
        if (waited && ML.g.state == PORT_MARIO_LEAD) {
            ssLog("mario: stood %u ms for a press that held nobody", in.now - ML.g.waitAt);
        }
    }
    if (out.lead && !ML.leads) {
        ssLog("mario: this game's own leads (epoch %u) from (%.1f, %.1f, %.1f), %.1f from where he was drawn", ML.g.epoch,
              out.to.x, out.to.y, out.to.z, ndDist(in.ghost, &out.to.x));
        ML.masked = 0;
    } else if (!out.lead && ML.leads) {
        const float own[3] = {in.own.x, in.own.y, in.own.z};
        const float d = ndDist(own, in.ghost);
        ML.takes++;
        ML.folds += (unsigned)(out.fold != 0);
        ML.takeMost = d > ML.takeMost ? d : ML.takeMost;
        ssLog("mario: the host's again (%s, why %d): %.1f units%s; so far %u times, %u folded, %.1f at most",
              why != NULL ? why : "the host holds him", ML.g.word.held, d, out.fold ? ", folded" : "", ML.takes, ML.folds,
              ML.takeMost);
        feelCorrect(PORT_FEEL_PLAYER(ssNetMe()), d);
        memset(&G.pl[1].ease[0], 0, sizeof(G.pl[1].ease[0]));
        if (out.fold) {
            HD.foldAt[0] = ssNetMs();
        } else if (out.ease) {
            portNetEaseAdd(&G.pl[1].ease[0], (uint32_t)ssNetMs(), out.from[0], out.from[1], out.from[2]);
        }
        marioLeadStop();
        /* (as he waits hidden for the next time: standing) */
        marioLeadPlace(&in.own);
    }
    if (why != NULL && !out.lead && strcmp(why, ML.off) != 0) {
        snprintf(ML.off, sizeof(ML.off), "%s", why);
        ssLog("mario: not led here: %s", why);
    } else if (out.lead) {
        ML.off[0] = '\0';
    }
    ML.leads = out.lead;
    ML.stand = out.stand;
    ML.run = out.run;
    ML.puppet = !out.lead && ghost && marioNormal() && !winCheck() && marioPuppet(&me);
    if (!out.lead) {
        return;
    }
    if (out.place) {
        marioLeadPlace(&out.to);
        memset(&ML.ease, 0, sizeof(ML.ease));
        if (out.ease) {
            portNetEaseAdd(&ML.ease, (uint32_t)ssNetMs(), out.from[0], out.from[1], out.from[2]);
        }
        marioPlaceNow(&in.own);
    }
    if (out.why != 0) {
        actWhyShow(out.why);
    }
    m->dispFlags &= ~(u32)MARIO_DISP_FLAG_HIDDEN;
    {
        PortMarioSay say;
        uint32_t seen = 0;
        if (!ssRoomDrawnMoment(&seen)) {
            seen = 0;
        }
        if (portMarioGuestSay(&ML.g, (uint32_t)ssNetMs(), seen, &in.own, &say)) {
            MarioMsg g, a, b;
            int i;
            memset(&g, 0, sizeof(g));
            g.ms = say.ms, g.epoch = say.epoch, g.padFrame = say.pad, g.seen = say.seen;
            g.x = say.at.x, g.y = say.at.y, g.z = say.at.z;
            g.vy = (int16_t)lroundf(fminf(fmaxf(say.at.vy, -300.0f), 300.0f) * 100.0f);
            g.speed = (int16_t)lroundf(fminf(fmaxf(say.at.speed, -300.0f), 300.0f) * 100.0f);
            g.dir = (int16_t)lroundf(say.at.dir * 10.0f);
            g.face = (int16_t)(lroundf(say.at.face * 10.0f) + OWN_FACE);
            g.motion = say.at.motion, g.sub = say.at.sub, g.flags = say.at.flags, g.ground = say.at.ground;
            for (i = 0; i < 2; i++) {
                g.act[i].seq = say.act[i].seq, g.act[i].kind = say.act[i].kind;
                g.act[i].frame = say.act[i].pad, g.act[i].target = say.act[i].what;
            }
            a = g, b = ML.said;
            a.ms = b.ms = a.padFrame = b.padFrame = a.seen = b.seen = 0;
            a.sub = b.sub = 0;
            if (memcmp(&a, &b, sizeof(a)) != 0 || ssNetMs() - ML.saidMs >= MARIO_SAY_MS) {
                ML.said = g;
                ML.saidMs = ssNetMs();
                ssNetSendTo(1, SS_MSG_MARIO, &g, sizeof(g));
            }
        }
    }
}

/* what the host's Mario stands on, as he is drawn here: scripts here begin when his step does */
static void marioStandRays(MarioWork* m) {
    SsGhostPose me, partner, luigi;
    int hasPartner = 0, hasLuigi = 0;
    m->hitobjStandOn = m->hitobjUnder = NULL;
    if (interpolate(1, &me, &partner, &hasPartner, &luigi, &hasLuigi) && marioNumber(me.x) && marioNumber(me.y) &&
        marioNumber(me.z)) {
        const float a[3] = {me.x, me.y + 10.0f, me.z}, on[3] = {me.x, me.y - 3.0f, me.z};
        const float below[3] = {me.x, me.y - 1000.0f, me.z};
        float n[3], at[3];
        m->hitobjStandOn = marioRay(a, on, n, at);
        m->hitobjUnder = marioRay(a, below, n, at);
    }
}

void portMarioLeadBegin(void) {
    MarioWork* m = marioGetPtr();
    if (ML.puppet && m != NULL) {
        ML.dirLock = (m->dispFlags & MARIO_DISP_FLAG_DIR_LOCK) != 0;
        m->dispFlags |= MARIO_DISP_FLAG_DIR_LOCK; /* (he faces as the host's word says) */
        return;
    }
    if (!ML.leads || m == NULL || m->keyOffCount != 1 || !ssKeysHeld() || m->ctrlOffCount != 0) {
        return; /* (something took him since: nothing opens) */
    }
    if (ML.masked) {
        m->hitobjFront = ML.front, m->hitobjFrontA = ML.frontA, m->hitobjPush = ML.push, m->hitobjWall = ML.wall;
        m->hitobjHead = ML.head, m->hitobjHammer = ML.hammer, m->hitobjHammerNew = ML.hammerNew;
        m->hitobjStandOn = ML.standOn, m->hitobjUnder = ML.under;
        ML.masked = 0;
    }
    if (ML.stand) {
        ML.sx = gp->stickX[0], ML.sy = gp->stickY[0], ML.cx = gp->substickX[0], ML.cy = gp->substickY[0];
        ML.button = gp->button[0], ML.buttonNew = gp->buttonNew[0];
        ML.buttonRepeat = gp->buttonRepeat[0], ML.buttonUp = gp->buttonUp[0];
        gp->stickX[0] = gp->stickY[0] = gp->substickX[0] = gp->substickY[0] = 0;
        gp->button[0] = gp->buttonNew[0] = gp->buttonRepeat[0] = gp->buttonUp[0] = 0;
        ML.zeroed = 1;
    }
    m->keyOffCount = 0;
    m->flags &= ~(u32)MARIO_FLAG_KEY_OFF;
    ML.jumped = 0;
    ML.open = 1;
}

void portMarioLeadEnd(void) {
    MarioWork* m = marioGetPtr();
    if (ML.puppet && m != NULL) {
        if (!ML.dirLock) {
            m->dispFlags &= ~(u32)MARIO_DISP_FLAG_DIR_LOCK;
        }
        marioStandRays(m);
    }
    if (!ML.open) {
        return;
    }
    ML.open = 0;
    m->keyOffCount++; /* (whatever locked him inside keeps its own count) */
    m->flags |= MARIO_FLAG_KEY_OFF;
    if (ML.zeroed) {
        gp->stickX[0] = ML.sx, gp->stickY[0] = ML.sy, gp->substickX[0] = ML.cx, gp->substickY[0] = ML.cy;
        gp->button[0] = ML.button, gp->buttonNew[0] = ML.buttonNew;
        gp->buttonRepeat[0] = ML.buttonRepeat, gp->buttonUp[0] = ML.buttonUp;
        ML.zeroed = 0;
    }
    if ((m->buttonTrg & PAD_BUTTON_A) && !ML.jumped && !(m->flags & (MARIO_FLAG_IS_JUMPING | MARIO_FLAG_IS_FALLING)) &&
        (m->currMotionId == MARIO_MOTION_STAY || m->currMotionId == MARIO_MOTION_WALK || m->currMotionId == MARIO_MOTION_DASH)) {
        /* the game itself wouldn't jump here: somebody to talk to, or something A does */
        const NpcEntry* npc = fbatNpcTalkCheck();
        const int thing = npc != NULL || portMarioAThing(); /* (else nobody answers: he walks on) */
        const HitEntry* at = m->hitobjFront != NULL ? m->hitobjFront : m->hitobjStandOn;
        const uint32_t what = npc != NULL ? marioHash(npc->description) : at != NULL ? marioHash(hitGetName((HitEntry*)at)) : 0;
        if (thing) {
            portMarioGuestPress(&ML.g, (uint32_t)ssNetMs(), npc != NULL ? PORT_MARIO_ACT_TALK : PORT_MARIO_ACT_CHECK, what);
            ssLog("mario: A for the host: %s", npc != NULL ? "a talk" : "a check");
        }
    }
    if ((m->buttonTrg & PAD_BUTTON_X) && m->currPartySlotId[0] >= 0 && m->airTimer == 0 && !(m->dispFlags & MARIO_DISP_FLAG_SLIT) &&
        !(m->flags & (MARIO_FLAG_IS_JUMPING | MARIO_FLAG_IS_FALLING)) &&
        (m->currMotionId == MARIO_MOTION_STAY || m->currMotionId == MARIO_MOTION_WALK || m->currMotionId == MARIO_MOTION_DASH)) {
        /* (as marioUseParty: in the air, or with nobody out, X is nothing to wait for) */
        portMarioGuestPress(&ML.g, (uint32_t)ssNetMs(), PORT_MARIO_ACT_PARTNER, 0);
        ssLog("mario: X for the host: the partner's move");
    }
    /* what he touched is for him alone */
    ML.front = m->hitobjFront, ML.frontA = m->hitobjFrontA, ML.push = m->hitobjPush, ML.wall = m->hitobjWall;
    ML.head = m->hitobjHead, ML.hammer = m->hitobjHammer, ML.hammerNew = m->hitobjHammerNew;
    ML.standOn = m->hitobjStandOn, ML.under = m->hitobjUnder;
    ML.masked = 1;
    m->hitobjFront = m->hitobjFrontA = m->hitobjPush = m->hitobjWall = m->hitobjHead = NULL;
    m->hitobjHammer = m->hitobjHammerNew = m->hitobjStandOn = m->hitobjUnder = NULL;
    m->buttonTrg = m->buttonHold = m->buttonRepeat = m->buttonUp = 0;
    marioStandRays(m);
}

void portMarioLeadParty(int begin) {
    MarioWork* m;
    if (!ML.open || (m = marioGetPtr()) == NULL) {
        return;
    }
    if (begin && !ML.party) {
        m->keyOffCount++;
        m->flags |= MARIO_FLAG_KEY_OFF;
        ML.party = 1;
    } else if (!begin && ML.party) {
        ML.party = 0;
        if (--m->keyOffCount == 0) {
            m->flags &= ~(u32)MARIO_FLAG_KEY_OFF;
        }
    }
}

int portMarioLeadMotionOk(int motion) {
    if (ML.open) {
        if (!portMarioGuestMotion(&ML.g, (uint32_t)ssNetMs(), motion)) {
            return 0;
        }
        if (motion == MARIO_MOTION_JUMP && (marioGetPtr()->buttonTrg & PAD_BUTTON_A)) {
            ML.jumped = 1;
            portMarioGuestPress(&ML.g, (uint32_t)ssNetMs(), PORT_MARIO_ACT_JUMP, 0);
        }
        return 1;
    }
    return !(MH.noJump && motion == MARIO_MOTION_JUMP);
}

int portMarioLeadMoves(int which, int own) {
    return ML.open ? (ML.moves & which) != 0 : own;
}

float portMarioLeadRun(float own) {
    return ML.open && ML.run > 0 ? (float)ML.run / 100.0f : own;
}

/* ---- the picture ---- */

/* the frame's end, after the sends: he is drawn a little off his place (a hand-over's glide; on the host, between two
   steps of a slower guest's), until marioDrawnEnd */
static void marioDrawnBegin(void) {
    MarioWork* m = marioGetPtr();
    float by[3] = {0.0f, 0.0f, 0.0f};
    if (MD.on || m == NULL) {
        return;
    }
    if (ML.leads) {
        portNetEaseAt(&ML.ease, (uint32_t)ssNetMs(), &by[0], &by[1], &by[2]);
    } else if (MH.who != 0 && MH.stepped && MH.out.part < 1.0f) {
        const float part = MH.out.part;
        by[0] = (MH.pre[0] - m->position.x) * (1.0f - part);
        by[1] = (MH.pre[1] - m->position.y) * (1.0f - part);
        by[2] = (MH.pre[2] - m->position.z) * (1.0f - part);
        if (fabsf(by[0]) + fabsf(by[1]) + fabsf(by[2]) > 30.0f) {
            by[0] = by[1] = by[2] = 0.0f; /* (moved by something else: as it is) */
        }
    }
    if (!ML.leads && MH.who != 0 && (MH.out.state == PORT_MARIO_HOST_LEAD || MH.out.state == PORT_MARIO_HOST_SLIDE)) {
        marioGlide(by);
    } else {
        sGlide[0] = sGlide[1] = sGlide[2] = 0.0f; /* (a scene, a battle, another room: at his place) */
    }
    if (by[0] == 0.0f && by[1] == 0.0f && by[2] == 0.0f) {
        return;
    }
    m->position.x += by[0], m->position.y += by[1], m->position.z += by[2];
    memcpy(MD.by, by, sizeof(MD.by));
    MD.on = 1;
}

static void marioDrawnEnd(void) {
    MarioWork* m = marioGetPtr();
    if (MD.on && m != NULL) {
        m->position.x -= MD.by[0], m->position.y -= MD.by[1], m->position.z -= MD.by[2];
    }
    MD.on = 0;
}

/* this game's own Mario is the one drawn */
static int marioDrawnHere(void) {
    return ML.leads || ML.puppet;
}

/* he waits for the host's word on a press: the stick isn't his meanwhile, in neither game */
static int marioLeadWaits(void) {
    return ML.leads && ML.g.state == PORT_MARIO_WAIT;
}

/* the guest's own Mario as drawn (the delay log, the camera) */
static int marioLeadsNow(void) {
    return ML.leads;
}

static void marioLeadDrawn(float out[3]) {
    const MarioWork* m = marioGetPtr();
    float by[3] = {0.0f, 0.0f, 0.0f};
    if (!MD.on) {
        portNetEaseAt(&ML.ease, (uint32_t)ssNetMs(), &by[0], &by[1], &by[2]);
    }
    out[0] = m->position.x + by[0], out[1] = m->position.y + by[1], out[2] = m->position.z + by[2];
}

static void coopMarioSend(void) {
}

static void coopMarioReset(void) {
    if (ML.leads && ssKeysHeld() && marioGetPtr() != NULL) {
        marioLeadStop();
    }
    memset(&ML, 0, sizeof(ML));
    portMarioGuestReset(&ML.g);
    memset(&MH, 0, sizeof(MH));
    portMarioHostReset(&MH.h);
}
