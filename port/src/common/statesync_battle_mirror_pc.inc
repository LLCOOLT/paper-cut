/* The other players' battle menus and action commands, shown on every screen (0.7.1; included by
 * statesync_battle_pc.c, which owns the shared battle: B, the places, the messages).
 *
 * A unit's choices are its player's game's (B_CMD), and before this the other games skipped the menu and
 * waited: the host saw nothing while the guest picked the partner's move, and the guest nothing in Mario's
 * turn. Now the deciding game sends where its menu is whenever that changes (B_VIEW: the menu open, the act
 * chosen, every cursor, the hand's target), and each other game opens the same menu for the unit itself and
 * follows it: its cursors are set to the decider's (with the cursor's sound), and a layer the decider went
 * into or back out of is entered or left by an A or a B pressed on the unit's controller here, so the game's
 * own menu code builds, opens, animates and closes every list as it does for a player. Only the outcome still
 * decides (B_CMD, as before): this game's copy never chooses. Its own presses never reach it (the unit's
 * controller here carries only the mirror's), the mouse and touch are off on it (portBtlcmdMirroring), and
 * no A is pressed where it would decide (a target, a partner, Defend's pick, a Tactic that acts, the Badges
 * list, Retry, the battle log) or where the entry is greyed here. The decider's choice closes the copy, with
 * the decision's sound; a decider that changes (a takeover) closes it too.
 *
 * Action commands: while the deciding game's command for its own unit runs, it sends that player's
 * controller frame by frame (B_PADS, PADS_PER frames a message), and the other games, running the same
 * command for that unit, press the same on the unit's controller, from their command's first frame on, so its
 * gauge fills, its stick turns and its buttons show as they did for the player. What they judge here is never
 * used: the outcome still comes from the player's game (B_RES). Versus fights keep their menus to themselves. */

#define PADS_PER 6         /* controller frames a B_PADS message carries (one message every 100 ms) */
#define PADS_KEEP 900      /* frames of one action command kept (15 s: the longest commands are shorter) */

/* where a player's command menu is (B_VIEW; Hdr: place the decider's, step and k its choice's, R_CMD) */
typedef struct MenuView {
    Hdr h;
    int16_t state;   /* the menu's layer: its command state (viewLayer) */
    int16_t unitId;  /* the unit choosing */
    int16_t actType; /* the act the ring chose (its list, its target pick) */
    uint8_t dipMode, pad0;
    int16_t abs[14], rel[14]; /* every cursor (BattleCommand.cursor) */
    int16_t targetUnit, targetPart; /* the hand's target (its unit and part), -1 none */
    int8_t currentTarget;
    uint8_t pad1[3];
    uint32_t seq;
} MenuView;

typedef struct WirePadFrame {
    uint16_t button;
    int8_t sx, sy, cx, cy;
    uint8_t tl, tr;
} WirePadFrame;

/* a player's controller in its own action command (B_PADS; Hdr: place, step, k the command's, R_AC) */
typedef struct PadRun {
    Hdr h;
    uint32_t first; /* the command's frame of f[0] (0 its first) */
    uint8_t n;
    uint8_t pad[3];
    WirePadFrame f[PADS_PER];
} PadRun;

s32 portBtlcmdMirrorInput(BattleWork* wp); /* battle_seq_command.c: the menu run as a copy, its hooks and pointer off */

static struct {
    MenuView got[SLOTS]; /* the newest view from each place */
    int have[SLOTS];
    unsigned long long movedAt[SLOTS]; /* when it last came with something moved */
    unsigned long long openAt[SLOTS];  /* when this choice's first one came */
    MenuView sent;       /* this game's last one sent */
    int sentHave;
    unsigned long long sentAt;
    uint32_t seq;
    /* the copy open here */
    int open;
    uint32_t id, step, k;
    int place, decider;
    int unitId;
    int press, held; /* the press for the next frame (PAD_BUTTON_A/B), and whether the last frame had one */
    int16_t lastState;
    int presses;
} sMirror;

static struct {
    /* sending: this game's player in its own command */
    uint32_t id, step, k;
    int on;
    uint32_t frame;
    PadRun run;
    /* taking: another player's, for the copy of its command here */
    uint32_t inId, inStep, inK;
    int inPlace;
    uint32_t inHave; /* frames there, from the command's first */
    WirePadFrame in[PADS_KEEP];
    uint32_t play;    /* the command's frames run here */
    int playing;
    uint32_t pressed; /* frames with a button down injected (the log) */
} sPads;

static void mirrorForget(void) {
    memset(&sMirror, 0, sizeof(sMirror));
    memset(&sPads, 0, sizeof(sPads));
}

/* a command state where a menu stands taking input (the rest pass in the same frame, or are an error's words) */
static int viewLayer(int state) {
    return state == 2 || state == 7 || state == 11 || state == 13 || state == 16 || state == 21 || state == 26 ||
           state == 28;
}

static const char* layerName(int state) {
    switch (state) {
        case 2: return "the ring";
        case 7: return "a move list";
        case 11: return "the target";
        case 13: return "the Dip's give-up";
        case 16: return "the Dip menu";
        case 21: return "Tactics";
        case 26: return "Change Partner";
        case 28: return "Defend's pick";
    }
    return "?";
}

/* the cursor (BattleCommand.cursor's place) a layer moves, as _btlcmd_GetCursorPtr gives it */
static int layerCursor(int state, int actType, int mario) {
    static const int8_t kList[9] = {2, 3, 11, 12, 7, 8, 4, 5, 6};
    switch (state) {
        case 2: return mario ? 0 : 1;
        case 7: return actType >= 0 && actType < 9 ? (actType == 5 ? (mario ? 8 : 9) : kList[actType]) : 2;
        case 13: return 13;
        case 16: return 12;
        case 21: return mario ? 8 : 9;
        case 26: return 10;
    }
    return -1;
}

static int mirrorOn(void) {
    return B.state == ST_SHARED && !B.versus && B.parts > 0;
}

/* the decider: where its menu is now, to the others when it changed (battle_seq.c, each frame it's open) */
void portStateSyncBattleCommandView(void* work) {
    BattleWork* wp = (BattleWork*)work;
    const BattleCommand* cmd;
    const BattleUnit* unit;
    MenuView v;
    int i;
    if (!mirrorOn() || wp == NULL || B.mySlot < 0) {
        return;
    }
    unit = BattleGetUnitPtr(wp, wp->activeUnitId);
    if (unit == NULL || !mine(unitPlace(unit))) {
        return;
    }
    cmd = &wp->commandMenu;
    if (!viewLayer(cmd->state)) {
        return; /* (passing through, or an error's words: the last view stands) */
    }
    memset(&v, 0, sizeof(v));
    hdr(&v.h, B_VIEW, 0, B.step, B.kCount[R_CMD]);
    v.state = (int16_t)cmd->state;
    v.unitId = (int16_t)wp->activeUnitId;
    v.actType = (int16_t)cmd->actType;
    v.dipMode = cmd->dipMode;
    for (i = 0; i < 14; i++) {
        v.abs[i] = (int16_t)cmd->cursor[i].absPos;
        v.rel[i] = (int16_t)cmd->cursor[i].relPos;
    }
    v.targetUnit = v.targetPart = -1;
    v.currentTarget = -1;
    if (cmd->state == 11 && wp->weaponTargets.numTargets > 0 && wp->weaponTargets.currentTarget >= 0 &&
        wp->weaponTargets.currentTarget < wp->weaponTargets.numTargets) {
        const int at = wp->weaponTargets.targetIndices[wp->weaponTargets.currentTarget];
        if (at >= 0 && at < 74) {
            v.targetUnit = wp->weaponTargets.targets[at].unitIdx;
            v.targetPart = wp->weaponTargets.targets[at].partIdx;
            v.currentTarget = wp->weaponTargets.currentTarget;
        }
    }
    if (sMirror.sentHave && memcmp(&v, &sMirror.sent, offsetof(MenuView, seq)) == 0 &&
        (B.watchers == 0 || ssNetMs() - sMirror.sentAt < 1000)) {
        /* (the same again each second while someone watches: a game that came in under way, its battle not up here
           yet as the menu opened, saw none until the cursor moved) */
        return;
    }
    v.seq = ++sMirror.seq;
    if (!sMirror.sentHave || sMirror.sent.h.id != v.h.id || sMirror.sent.h.step != v.h.step ||
        sMirror.sent.h.k != v.h.k || sMirror.sent.state != v.state) {
        ssLog("battle %u: step %u: this game's menu for unit %d: %s (act %d), shown to the others", B.id, B.step,
              wp->activeUnitId, layerName(v.state), (int)v.actType);
    }
    sMirror.sent = v;
    sMirror.sentHave = 1;
    sMirror.sentAt = ssNetMs();
    sendTo(othersMask(), &v, sizeof(v));
}

/* when place's menu for its choice now (this step's, the k-th) last moved, 0 not shown for it; seen: that game has
   shown one in this battle */
static unsigned long long mirrorMovedAt(int place, uint32_t k, int* seen) {
    const MenuView* v = &sMirror.got[place];
    *seen = sMirror.have[place] && v->h.id == B.id;
    return *seen && v->h.step == B.step && v->h.k == k ? sMirror.movedAt[place] : 0;
}

/* place's player has moved in that menu since it opened (not the menu's own opening) */
static int mirrorTouched(int place, uint32_t k) {
    int seen;
    const unsigned long long moved = mirrorMovedAt(place, k, &seen);
    return moved != 0 && moved > sMirror.openAt[place] + 1000;
}

/* the parent of a layer: the one its B goes back to (-1 the first one, the ring, or a Dip's list opened at once) */
static int layerParent(const BattleWork* wp, const BattleUnit* unit, int state, int actType) {
    switch (state) {
        case 16:
        case 21:
            return 2;
        case 26:
        case 28:
            return 21;
        case 13:
            return 7;
        case 7:
            if ((s8)(u8)unit->moveState >= 5 && (s8)(u8)unit->moveState <= 9) {
                return -1; /* (a Double or Triple Dip's next item: the list opens at once) */
            }
            return actType == 2 && (unit->badgesEquipped.DoubleDip || unit->badgesEquipped.TripleDip) ? 16 : 2;
        case 11:
            if ((actType == 0 && ((s32)wp->flags & BATTLE_FLAG_SINGLE_JUMP)) ||
                (actType == 1 && ((s32)wp->flags & BATTLE_FLAG_SINGLE_HAMMER))) {
                return 2;
            }
            return 7;
    }
    return -1;
}

/* the press that takes this game's copy from its layer one step toward the decider's (0 none: there, or not
   safe to press here) */
static int mirrorPressFor(const BattleWork* wp, const BattleUnit* unit, const MenuView* v) {
    const BattleCommand* cmd = &wp->commandMenu;
    const int mario = unit->currentKind == UNIT_MARIO;
    const int w = cmd->state;
    int chain[8], acts[8], n = 0, s = v->state, j, child, childAct, c;
    if (!viewLayer(w) || !viewLayer(v->state)) {
        return 0;
    }
    /* the decider's layer and its parents up to the first */
    while (s >= 0 && n < 8) {
        chain[n] = s;
        acts[n] = v->actType;
        n++;
        s = layerParent(wp, unit, s, v->actType);
    }
    for (j = 0; j < n; j++) {
        if (chain[j] == w && (w != 7 && w != 11 ? 1 : cmd->actType == acts[j])) {
            break;
        }
    }
    if (j == 0) {
        return 0; /* (the same layer: the cursors are enough) */
    }
    if (j >= n) {
        /* (not on the decider's way: back out, unless it's the first layer) */
        return layerParent(wp, unit, w, cmd->actType) >= 0 ? PAD_BUTTON_B : 0;
    }
    child = chain[j - 1];
    childAct = acts[j - 1];
    c = layerCursor(w, cmd->actType, mario);
    if (child == 13) {
        return PAD_BUTTON_B; /* (a Dip's list backs out into its give-up) */
    }
    switch (w) {
        case 2: {
            const int want = child == 16 ? 2 : child == 21 ? 5 : childAct;
            const int at = cmd->cursor[c].absPos;
            if (at < 0 || at >= BTL_MENU_RING_MAX || at >= cmd->cursor[c].count || !cmd->act[at].enabled ||
                cmd->act[at].type != want || want == 9 || want == 13) {
                return 0;
            }
            return PAD_BUTTON_A;
        }
        case 7: {
            const int at = cmd->cursor[c].absPos;
            if (child != 11 || at < 0 || at >= 21 || at >= cmd->cursor[c].count || !cmd->weapon[at].enabled ||
                cmd->weapon[at].weapon == NULL) {
                return 0;
            }
            return PAD_BUTTON_A;
        }
        case 16: {
            const int at = cmd->cursor[c].absPos;
            if (child != 7 || at < 0 || at >= 3 || at >= cmd->cursor[c].count || !cmd->multiItem[at].enabled) {
                return 0;
            }
            return PAD_BUTTON_A;
        }
        case 21: {
            const int at = cmd->cursor[c].absPos;
            const int ops = (int)(sizeof(cmd->operation) / sizeof(cmd->operation[0]));
            if (at < 0 || at >= ops || at >= cmd->cursor[c].count || !cmd->operation[at].enabled) {
                return 0;
            }
            if ((child == 26 && cmd->operation[at].type == 0) || (child == 28 && cmd->operation[at].type == 4)) {
                return PAD_BUTTON_A;
            }
            return 0;
        }
    }
    return 0; /* (a target, a partner, Defend's pick, a Dip's give-up: their A decides) */
}

/* the view for the unit's choice now, from the game that decides it, or NULL */
static const MenuView* mirrorView(const BattleWork* wp, int place) {
    const int d = deciderOf(place);
    const MenuView* v;
    if (d < 0 || d >= SLOTS || !sMirror.have[d]) {
        return NULL;
    }
    v = &sMirror.got[d];
    if (v->h.id != B.id || v->h.step != B.step || v->h.k != B.kCount[R_CMD] || v->unitId != wp->activeUnitId) {
        return NULL;
    }
    return v;
}

/* the copy open here still follows this choice's decider */
static int mirrorKeep(const BattleWork* wp, int place) {
    return sMirror.open && sMirror.id == B.id && sMirror.step == B.step && sMirror.k == B.kCount[R_CMD] &&
           sMirror.unitId == wp->activeUnitId && sMirror.decider == deciderOf(place);
}

/* the copy closed: the choice came (decided 1: as its player's game closes it), it never will, or another
   player decides now */
static void mirrorClose(BattleWork* wp, int decided, const char* why) {
    int wasTarget;
    if (!sMirror.open) {
        return;
    }
    wasTarget = wp->commandMenu.state == 11;
    sMirror.open = 0;
    sMirror.press = sMirror.held = 0;
    portBtlcmdCloseMenus(wp);
    if (decided) {
        psndSFXOn((const char*)0x9d8); /* (the decision's sound, as the menu's A makes it) */
        if (wasTarget) {
            BattleAcHelpSetDispType(2); /* (the move's help line through its action, as the decider's) */
        } else {
            BattleAcHelpSetDispType(0);
        }
    } else {
        BattleAcHelpSetDispType(0);
    }
    ssLog("battle %u: step %u: player %d's menu shown here closed (%s; %d presses followed it)", B.id, B.step,
          sMirror.decider + 1, why, sMirror.presses);
}

/* each frame this game waits on another player's choice: that player's menu, shown here. 1 while it's up */
static int mirrorFrame(BattleWork* wp, BattleUnit* unit, int place) {
    BattleCommand* cmd = &wp->commandMenu;
    const MenuView* v;
    const int mario = unit->currentKind == UNIT_MARIO;
    int i, c, r;
    if (!mirrorOn()) {
        return 0;
    }
    v = mirrorView(wp, place);
    if (v == NULL) {
        return sMirror.open && mirrorKeep(wp, place); /* (nothing newer yet: the copy stays as it is) */
    }
    if (!sMirror.open) {
        sMirror.open = 1;
        sMirror.id = B.id;
        sMirror.step = B.step;
        sMirror.k = B.kCount[R_CMD];
        sMirror.place = place;
        sMirror.decider = deciderOf(place);
        sMirror.unitId = wp->activeUnitId;
        sMirror.press = sMirror.held = 0;
        sMirror.lastState = -1;
        sMirror.presses = 0;
        ssLog("battle %u: step %u: player %d's menu for unit %d shown here (%s)", B.id, B.step, sMirror.decider + 1,
              wp->activeUnitId, layerName(v->state));
    }
    /* the cursors as the decider's (its sound when the one this layer moves turns) */
    c = layerCursor(cmd->state, cmd->actType, mario);
    if (c >= 0 && viewLayer(cmd->state) && cmd->state == v->state && cmd->cursor[c].absPos != v->abs[c]) {
        psndSFXOn(cmd->state == 2 ? "SFX_BTL_CURSOR_MOVE1" : "SFX_BTL_CURSOR_MOVE2");
    }
    for (i = 0; i < 14; i++) {
        int a = v->abs[i], rl = v->rel[i];
        const int n = cmd->cursor[i].count;
        if (n > 0) {
            a = a < 0 ? 0 : a >= n ? n - 1 : a;
            rl = rl < 0 ? 0 : rl >= n ? n - 1 : rl;
        } else {
            a = a < 0 ? 0 : a > 20 ? 0 : a;
            rl = rl < 0 ? 0 : rl > 20 ? 0 : rl;
        }
        cmd->cursor[i].absPos = a;
        cmd->cursor[i].relPos = rl;
    }
    if (cmd->state == v->state) {
        cmd->dipMode = v->dipMode;
    }
    if (cmd->state == 11 && v->state == 11 && cmd->actType == v->actType && v->targetUnit >= 0) {
        /* (the hand on the same unit and part: BattleCommandInput keeps it on the one it was on) */
        BattleWorkWeaponTargets* t = &wp->weaponTargets;
        for (i = 0; i < t->numTargets; i++) {
            const int at = t->targetIndices[i];
            if (at >= 0 && at < 74 && t->targets[at].unitIdx == v->targetUnit &&
                t->targets[at].partIdx == v->targetPart) {
                if (t->currentTarget != i) {
                    t->currentTarget = (s8)i;
                    psndSFXOn("SFX_BTL_CURSOR_MOVE2");
                }
                break;
            }
        }
    }
    r = portBtlcmdMirrorInput(wp);
    if (r) {
        /* (never: no press here decides. Should it, the copy's choice is dropped: the decider's stands) */
        ssLog("battle %u: step %u: the menu shown here for player %d chose by itself: dropped", B.id, B.step,
              sMirror.decider + 1);
        mirrorClose(wp, 0, "chose by itself");
        return 0;
    }
    if (cmd->state != sMirror.lastState && viewLayer(cmd->state)) {
        if (getenv("TTYD_SYNC_BATTLE_LOG") != NULL || sMirror.lastState < 0 || cmd->state != 2) {
            ssLog("battle %u: step %u: the menu shown here for player %d: %s (act %d)", B.id, B.step,
                  sMirror.decider + 1, layerName(cmd->state), (int)cmd->actType);
        }
        sMirror.lastState = (int16_t)cmd->state;
    }
    sMirror.press = mirrorPressFor(wp, unit, v);
    return 1;
}

/* ssBattleApplyPad: the unit's controller here carries the copy's presses alone while its menu is shown, and the
   decider's own presses while the copy of its action command runs; this game's player 2's presses go to their
   action command as ever. And this game's own player in its own command: their controller to the others */
static void mirrorPads(PADStatus* out, const PADStatus* local) {
    BattleWork* wp = _battleWorkPointer;
    if (!mirrorOn() || wp == NULL) {
        sPads.on = 0;
        return;
    }
    if (sMirror.open && sMirror.id == B.id && (wp->flags & BATTLE_FLAG_COMMAND_INPUT) &&
        BattleGetSeq(wp, SEQ_ACT) == 0x6000002 && sMirror.place >= 0 && sMirror.place < SLOTS &&
        sMirror.place != B.mySlot) {
        PADStatus* p = &out[sMirror.place];
        memset(p, 0, sizeof(*p));
        if (sMirror.press != 0 && !sMirror.held) {
            p->button = (u16)sMirror.press;
            sMirror.held = 1;
            sMirror.presses++;
        } else {
            sMirror.held = 0;
        }
        sMirror.press = 0;
    }
    {
        const BattleUnit* acUnit = wp->actionCommands.acUnit;
        const int running = wp->actionCommands.maincb != NULL && acUnit != NULL;
        const int place = running ? unitPlace(acUnit) : -1;
        /* sending: this game's player's own command */
        if (running && B.mySlot >= 0 && mine(place)) {
            if (!sPads.on || sPads.id != B.id || sPads.step != B.step || sPads.k != B.kCount[R_AC]) {
                if (sPads.on && sPads.run.n > 0) {
                    sendTo(othersMask(), &sPads.run, sizeof(sPads.run));
                }
                sPads.on = 1;
                sPads.id = B.id;
                sPads.step = B.step;
                sPads.k = B.kCount[R_AC];
                sPads.frame = 0;
                memset(&sPads.run, 0, sizeof(sPads.run));
            }
            if (sPads.run.n == 0) {
                hdr(&sPads.run.h, B_PADS, 0, B.step, B.kCount[R_AC]);
                sPads.run.first = sPads.frame;
            }
            {
                WirePadFrame* f = &sPads.run.f[sPads.run.n++];
                f->button = (uint16_t)(local->button & ~PAD_BUTTON_START);
                f->sx = local->stickX;
                f->sy = local->stickY;
                f->cx = local->substickX;
                f->cy = local->substickY;
                f->tl = local->triggerLeft;
                f->tr = local->triggerRight;
            }
            sPads.frame++;
            if (sPads.run.n >= PADS_PER) {
                sendTo(othersMask(), &sPads.run, sizeof(sPads.run));
                sPads.run.n = 0;
            }
        } else if (sPads.on) {
            /* (its command over: the frames left) */
            if (sPads.run.n > 0) {
                sendTo(othersMask(), &sPads.run, sizeof(sPads.run));
            }
            sPads.on = 0;
            sPads.run.n = 0;
        }
        /* taking: the copy of another player's command here */
        if (running && place >= 0 && place < SLOTS && place != B.mySlot && !mine(place) && sPads.inId == B.id &&
            sPads.inStep == B.step && sPads.inK == B.kCount[R_AC] && sPads.inPlace == deciderOf(place)) {
            PADStatus* p = &out[place];
            if (!sPads.playing) {
                sPads.playing = 1;
                sPads.play = 0;
                sPads.pressed = 0;
                ssLog("battle %u: step %u: player %d's presses in their action command shown here", B.id, B.step,
                      sPads.inPlace + 1);
            }
            memset(p, 0, sizeof(*p));
            if (sPads.play < sPads.inHave) {
                const WirePadFrame* f = &sPads.in[sPads.play++];
                p->button = f->button;
                p->stickX = f->sx;
                p->stickY = f->sy;
                p->substickX = f->cx;
                p->substickY = f->cy;
                p->triggerLeft = f->tl;
                p->triggerRight = f->tr;
                sPads.pressed += f->button != 0 || f->sx > 30 || f->sx < -30 || f->sy > 30 || f->sy < -30;
            }
        } else if (sPads.playing && !running) {
            ssLog("battle %u: step %u: the action command's copy over (%u of %u frames played, %u pressed)", B.id,
                  B.step, sPads.play, sPads.inHave, sPads.pressed);
            sPads.playing = 0;
        }
    }
}

static void sacGot(const PadRun* r); /* (statesync_battle_sac_pc.inc) */

/* a B_VIEW or B_PADS from another game (ssBattleRel) */
static void mirrorGot(int from, const uint8_t* p, size_t n) {
    Hdr h;
    int s;
    if (n < sizeof(Hdr) || B.state != ST_SHARED || B.parts <= 0) {
        return;
    }
    memcpy(&h, p, sizeof(h));
    if (!mirrorOn() && !(h.kind == B_PADS && h.sub == 1)) {
        return; /* (a versus fight's menus and commands stay its players' own; a Special Move's minigame shows) */
    }
    if (h.id != B.id || h.place >= SLOTS) {
        return;
    }
    s = slotOf(from);
    if (s < 0 && !(B.watchers & bitOf(from))) {
        return;
    }
    if (s != 0 && h.place != s) {
        return; /* (A may pass on anyone's; another game only its own) */
    }
    if (h.kind == B_VIEW && n >= sizeof(MenuView)) {
        MenuView v;
        memcpy(&v, p, sizeof(v));
        if (v.state < 0 || v.state > 28 || v.actType < -1 || v.actType > 32 || v.currentTarget >= 74) {
            return;
        }
        if (sMirror.have[h.place]) {
            const MenuView* o = &sMirror.got[h.place];
            if (o->h.id == v.h.id &&
                (o->h.step > v.h.step || (o->h.step == v.h.step && (o->h.k > v.h.k || (o->h.k == v.h.k && o->seq >= v.seq))))) {
                return; /* (older than the one here) */
            }
        }
        if (!sMirror.have[h.place] || sMirror.got[h.place].h.id != v.h.id || sMirror.got[h.place].h.step != v.h.step ||
            sMirror.got[h.place].h.k != v.h.k) {
            sMirror.openAt[h.place] = ssNetMs();
        }
        if (!sMirror.have[h.place] || memcmp(&v, &sMirror.got[h.place], offsetof(MenuView, seq)) != 0) {
            sMirror.movedAt[h.place] = ssNetMs();
        }
        sMirror.got[h.place] = v;
        sMirror.have[h.place] = 1;
    } else if (h.kind == B_PADS && n >= sizeof(PadRun)) {
        PadRun r;
        uint32_t i;
        memcpy(&r, p, sizeof(r));
        if (r.h.sub == 1) {
            sacGot(&r);
            return;
        }
        if (r.n > PADS_PER) {
            return;
        }
        if (sPads.inId != h.id || sPads.inStep != h.step || sPads.inK != h.k || sPads.inPlace != h.place) {
            if (sPads.inId == h.id && sPads.inPlace == h.place &&
                (sPads.inStep > h.step || (sPads.inStep == h.step && sPads.inK > h.k))) {
                return; /* (an older command's) */
            }
            sPads.inId = h.id;
            sPads.inStep = h.step;
            sPads.inK = h.k;
            sPads.inPlace = h.place;
            sPads.inHave = 0;
            sPads.playing = 0;
        }
        if (r.first != sPads.inHave) {
            return; /* (in order or not at all: a gap would shift every press after it) */
        }
        for (i = 0; i < r.n && sPads.inHave < PADS_KEEP; i++) {
            sPads.in[sPads.inHave++] = r.f[i];
        }
    }
}

int portStateSyncBattleShown(void) {
    const BattleWork* wp = _battleWorkPointer;
    if (!sMirror.open || sMirror.id != B.id || wp == NULL || !mirrorOn() || !viewLayer(wp->commandMenu.state)) {
        return -1;
    }
    return wp->commandMenu.state;
}
