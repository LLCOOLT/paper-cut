/* A bounty paid ("rules_boss_coins" of 0.7.1, port/include/port/rules.h): from the win on the music is low; once whoever
 * fell is up again, coins fall on the stage and hop to Mario while he and his partner cheer and a counter runs up, and
 * only then comes the fanfare. The coins are the game's own picture; how many fall at once, how fast and how long is
 * Paper Cut's own. Every player of a shared battle sees it in their own game; no game random number is drawn. */
#include <stdio.h>
#include <string.h>

#include "battle/battle.h"
#include "battle/battle_pad.h"
#include "battle/battle_seq.h"
#include "battle/battle_unit.h"
#include "data/item_data.h"
#include "driver/dispdrv.h"
#include "driver/icondrv.h"
#include "driver/seqdrv.h"
#include "driver/windowdrv.h"
#include "manager/evtmgr.h"
#include "mario/mario_pouch.h"
#include "pmario_sound.h"
#include "port/battle_rules_math.h"
#include "port/remake_snd_env.h"
#include "port/rules.h"
#include <dolphin/mtx.h>
#include <dolphin/pad.h>

#define COINS_SHOWN 240   /* at most: a bigger bounty's coins stand for more than one */
#define POUR_FRAMES 90    /* at most: a small bounty falls a coin a frame */
#define LEAST_FRAMES 130  /* the whole show, however few coins */
#define SKIP_FROM 20      /* A counts from here (the press that won the battle doesn't) */
#define FALL_FROM 170.0f  /* over Mario's feet */
#define SPREAD_X 90.0f
#define SPREAD_Z 20.0f
#define FALL_PULL 0.42f
#define REST_FRAMES 14
#define HOP_FRAMES 18
#define HOP_HEIGHT 34.0f
#define CHEST 22.0f       /* where on Mario a coin goes in */
#define SOUND_EVERY 4     /* frames between two coins' sounds */
#define SOUND_FULL 127
#define SOUND_LOW 48      /* after the first few, down over SOUND_FADE frames */
#define SOUND_FADE 45

typedef struct FallingCoin {
    float x, y, z, vy, fromX, fromY, fromZ;
    short age;           /* in its state */
    unsigned char state; /* 0 none yet, 1 falls, 2 lies, 3 hops, 4 Mario's */
} FallingCoin;

enum { SHOW_NONE, SHOW_WON, SHOW_FALLS };

static FallingCoin sCoins[COINS_SHOWN];
static int sShow, sBounty, sShown, sFrame, sSinceWin, sIn, sSoundAt, sFirstIn;
static unsigned sSeed;

static float roll(void) { /* -1 to 1, its own numbers: the game's are the battle's */
    sSeed = sSeed * 1103515245u + 12345u;
    return (float)((sSeed >> 16) & 0x7FFF) / 16383.5f - 1.0f;
}

static void showOver(void) {
    portRemakeSndEnvBounty(0);
    sShow = SHOW_NONE;
}

void portBountyWon(struct BattleWork* wp, int coins) {
    (void)wp;
    if (coins <= 0) {
        return;
    }
    sBounty = coins;
    sShow = SHOW_WON;
    sSinceWin = 0;
    portRemakeSndEnvBounty(1);
}

static void counterDisp(CameraId camId, void* param) {
    const int got = pbrFallen(sBounty, sIn - 1, sShown);
    const int digits = sBounty >= 1000 ? 4 : sBounty >= 100 ? 3 : sBounty >= 10 ? 2 : 1;
    const float w = 78.0f + 20.0f * (float)digits, x = -w / 2.0f, y = 150.0f;
    Vec pos = {0.0f, 0.0f, 0.0f};
    Mtx mtx;
    (void)camId;
    (void)param;
    windowDispGX_Waku_col(0, (GXColor){0xFF, 0xFF, 0xFF, 0xFF}, x, y, w, 40.0f, 10.0f);
    pos.x = x + 28.0f;
    pos.y = y - 32.0f;
    iconDispGx(&pos, ICON_DISP_2D, itemDataTable[ITEM_COIN].icon_id, 0.8f);
    PSMTXTrans(mtx, x + w - 26.0f, y - 35.0f, 0.0f); /* (the last digit's place: the others go to its left) */
    iconNumberDispGx(mtx, sIn > 0 ? got : 0, FALSE, (GXColor){0xFF, 0xFF, 0xFF, 0xFF});
}

static void coinsDisp(CameraId camId, void* param) {
    int i;
    (void)camId;
    (void)param;
    for (i = 0; i < sShown; i++) {
        const FallingCoin* c = &sCoins[i];
        if (c->state >= 1 && c->state <= 3) {
            Vec pos = {c->x, c->y, c->z};
            iconDispGx(&pos, 0, itemDataTable[ITEM_COIN].icon_id, 0.6f);
        }
    }
}

static void cheer(BattleUnit* unit) {
    EvtWord* script = unit != NULL && unit->currentHp > 0 ? (EvtWord*)BtlUnit_GetData(unit, 0x40) : NULL;
    EventEntry* e = script != NULL ? evtEntry(script, 10, 0) : NULL;
    if (e != NULL) {
        e->unitId = unit->unitId;
        unit->attackEventId = e->eventId;
    }
}

static void coinSound(const Vec* at) {
    if (sFrame - sSoundAt >= SOUND_EVERY || sFirstIn < 0) {
        int down;
        Vec pos = *at;
        sFirstIn = sFirstIn < 0 ? sFrame : sFirstIn;
        down = sFrame - sFirstIn;
        down = down > SOUND_FADE ? SOUND_FADE : down;
        sSoundAt = sFrame;
        psndSFXOnEx_3D("SFX_COIN_GET1", &pos, (u8)(SOUND_FULL - (SOUND_FULL - SOUND_LOW) * down / SOUND_FADE), 0xFF, 0, 8);
    }
}

/* one coin's frame: falls, lies, hops to Mario */
static void coinStep(BattleWork* wp, FallingCoin* c, const Vec* mario) {
    const float floor = c->state == 1 ? BattleGetFloorHeight(wp, c->x, 0.0f, c->z) + 2.0f : 0.0f;
    c->age++;
    switch (c->state) {
        case 1:
            c->vy -= FALL_PULL;
            c->y += c->vy;
            if (c->y <= floor) {
                c->y = floor;
                if (c->vy < -2.5f) {
                    c->vy = -c->vy * 0.35f; /* (it jumps once, lower) */
                } else {
                    c->state = 2;
                    c->age = 0;
                }
            }
            break;
        case 2:
            if (c->age >= REST_FRAMES) {
                c->state = 3;
                c->age = 0;
                c->fromX = c->x;
                c->fromY = c->y;
                c->fromZ = c->z;
            }
            break;
        case 3: {
            const float t = (float)c->age / HOP_FRAMES;
            c->x = c->fromX + (mario->x - c->fromX) * t;
            c->z = c->fromZ + (mario->z - c->fromZ) * t;
            c->y = c->fromY + (mario->y + CHEST - c->fromY) * t + HOP_HEIGHT * 4.0f * t * (1.0f - t);
            if (c->age >= HOP_FRAMES) {
                c->state = 4;
                sIn++;
                coinSound(mario);
            }
            break;
        }
    }
}

int portBountyFrames(void) {
    return sShow == SHOW_FALLS ? sFrame : 0;
}

int portBountyShower(struct BattleWork* wp) {
    const BattleUnit* mario = BattleGetMarioPtr(wp);
    int i, fallen, pour;
    if (sShow == SHOW_NONE) {
        return 0;
    }
    if (sShow == SHOW_WON) {
        if (!BattleWaitAllActiveEvtEnd(wp)) {
            return 1; /* (whoever fell gets up first) */
        }
        sShow = SHOW_FALLS;
        sFrame = sIn = 0;
        sFirstIn = -1;
        sSoundAt = -SOUND_EVERY;
        sSeed = 0x2F6E2B1u + (unsigned)sBounty;
        sShown = sBounty > COINS_SHOWN ? COINS_SHOWN : sBounty;
        memset(sCoins, 0, sizeof(sCoins));
        pouchAddCoin(sBounty); /* (all at once and first: nothing that ends the show early can lose them) */
        cheer(BattleGetMarioPtr(wp));
        cheer(BattleGetPartyPtr(wp));
        portRuleTrace("rules_boss_coins, shower", 1, "%d coins fall %d frames after the win, the pouch at %d", sBounty,
                      sSinceWin, pouchGetCoin());
    }
    pour = sShown < POUR_FRAMES ? sShown : POUR_FRAMES;
    fallen = pbrFallen(sShown, sFrame, pour);
    for (i = 0; i < sShown && mario != NULL; i++) {
        FallingCoin* c = &sCoins[i];
        if (c->state == 0 && i < fallen) {
            c->x = mario->position.x + roll() * SPREAD_X;
            c->y = mario->position.y + FALL_FROM + roll() * 12.0f;
            c->z = mario->position.z + roll() * SPREAD_Z;
            c->state = 1;
        } else if (c->state != 0 && c->state != 4) {
            coinStep(wp, c, &mario->position);
        }
    }
    dispEntry(CAMERA_2D, 900.0f, 1, counterDisp, NULL);
    if (mario != NULL) {
        Vec at = mario->position;
        dispEntry(CAMERA_3D, dispCalcZ(&at), 2, coinsDisp, NULL);
    }
    sFrame++;
    if ((sIn >= sShown && sFrame >= LEAST_FRAMES) || mario == NULL ||
        (sFrame > SKIP_FROM && BattlePadCheckTrigger(PAD_BUTTON_A))) {
        portRuleTrace("rules_boss_coins, fanfare", 1, "the fanfare %d frames after the win, %d of %d coins in", sSinceWin,
                      sIn, sShown);
        showOver();
        return 0;
    }
    return 1;
}

/* each game frame: the frames since the win; a battle left before its show (a reset, a mode's end) leaves the music
 * as it was */
void portBountyFrame(void) {
    if (sShow == SHOW_NONE) {
        return;
    }
    sSinceWin++;
    if (seqGetSeq() != SEQ_BATTLE) {
        showOver();
    }
}
