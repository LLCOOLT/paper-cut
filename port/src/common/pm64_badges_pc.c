/* Paper Mario 64's badges that the Thousand-Year Door lacks (port/include/port/pm64_media.h): items
 * PORT_PM64_BADGE_MIN.., their names, descriptions and BP from the linked ROM's move table, their icons
 * from its icon archive, sold by Rowf at the Star Haven corner (port/src/aurora/pm64_media_aurora.c).
 *
 * Their effects are our own code on the game's machinery:
 * - most are the game's badges (portBadgeGrants, as the Paper Cut badge set's): Attack FX A-E are TTYD's
 *   five Attack FX; Mega Jump, Mega Smash, Power Quake and Mega Quake are two or three of TTYD's Power
 *   Jump, Power Smash and Quake Hammer (the game's own power levels: each copy one more);
 *   Triple Dip two Double Dips; Damage Dodge a Defend Plus;
 * - their moves charge Paper Mario 64's own FP, as their text says (0.6.0, after a tester report:
 *   as copies they cost TTYD's doubling, Mega Quake 12 FP for its 7): portPm64BadgeWeaponFp, called by
 *   BtlUnit_GetWeaponCost (battle_unit.c), so the menu shows and the move pays the same;
 * - Dizzy Stomp: TTYD's Sleepy Stomp worn, its weapon making the enemy dizzy instead of asleep, named and
 *   told as Dizzy Stomp (while no real Sleepy Stomp is worn);
 * - Peekaboo: every enemy's HP shown, tattled or not (battle_seq_command.c BattleDrawEnemyHP);
 * - Pay-Off: as many coins as the damage Mario's side took, when the battle's won (battlex_pc.c);
 * - Speedy Spin, Spin Attack, Dizzy Attack: the Spin Dash's (pm64_spin_pc.c), with "pm64_spin" on;
 * - Attack FX A-E (0.7.1): their TTYD Attack FX's place in the fight, but each plays its own Paper Mario sound
 *   from the ROM (portPm64AttackFxSfx below), their texts saying which.
 *
 * The icons' offsets are the icon archive's order (each badge a 32x32 CI4 picture and two palettes, 0x240 bytes),
 * the moves' the move table's.
 *
 * Only with a ROM linked and "pm64_badges" on (Attack FX A-E worn need no setting: badgeWorks); online only when every player has the ROM (the hello's
 * pm64, portPm64PartnersActive). Their ids are past the game's (port/include/port/battlex.h). */
#include "port/rando_pool.h"
#include "port/battlex.h"
#include "port/brothers.h"
#include "port/luigi_challenge.h"
#include "port/pm64.h"
#include "port/pm64_media.h"
#include "port/pm64_sfx.h"
#include "port/pm64_spin.h"
#include "port/pm64_spirits.h"
#include "port/pm64_text.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/toggles.h"
#include "battle/battle.h"
#include "battle/battle_mario.h"
#include "battle/battle_unit.h"
#include "data/item_data.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Pm64Badge {
    const char* english; /* its name for logs, records and the randomizer, never translated */
    const char* own;     /* what it does in Paper Cut's own words, where the ROM has none in the game's language
                            (port/pm64_text.h; translated in port/assets/lang/<code>/pm64-items-071.txt); NULL Attack
                            FX A-E: kAttackFx's below, always */
    int move;          /* its place in the ROM's table of moves */
    unsigned icon;     /* the icon archive's offset of its picture (a "pair": CI4 32x32, two palettes) */
    short grants[PORT_BADGE_GRANTS];
    short looks;       /* the TTYD badge it sorts beside */
    signed char fp;    /* its move's FP in Paper Mario 64, when no ROM says */
} Pm64Badge;

static const Pm64Badge kBadges[] = {
    {"Attack FX A", NULL, 84, 0x18A80, {ITEM_ATTACK_FX_R}, ITEM_ATTACK_FX_R},
    {"Attack FX B", NULL, 86, 0x21A80, {ITEM_ATTACK_FX_G}, ITEM_ATTACK_FX_G},
    {"Attack FX C", NULL, 88, 0x21F00, {ITEM_ATTACK_FX_B}, ITEM_ATTACK_FX_B},
    {"Attack FX D", NULL, 85, 0x21840, {ITEM_ATTACK_FX_Y}, ITEM_ATTACK_FX_Y},
    {"Attack FX E", NULL, 87, 0x21CC0, {ITEM_ATTACK_FX_P}, ITEM_ATTACK_FX_P},
    {"Dizzy Stomp",
     "Wear this to use Dizzy Stomp, a jump that can leave an enemy dizzy. It costs 2 FP.",
     34, 0x17F40, {ITEM_SLEEPY_STOMP}, ITEM_SLEEPY_STOMP, 2},
    {"Mega Jump",
     "Wear this to use Mega Jump, a mighty stomp. It costs 6 FP.",
     45, 0x1BE40, {ITEM_POWER_JUMP, ITEM_POWER_JUMP}, ITEM_POWER_JUMP, 6},
    {"Mega Smash",
     "Wear this to use Mega Smash, a mighty hammer blow. It costs 6 FP.",
     23, 0x1C500, {ITEM_POWER_SMASH, ITEM_POWER_SMASH}, ITEM_POWER_SMASH, 6},
    {"Power Quake",
     "Wear this to use Power Quake and shake every enemy on the ground or ceiling. It costs 4 FP.",
     20, 0x16440, {ITEM_QUAKE_HAMMER, ITEM_QUAKE_HAMMER}, ITEM_QUAKE_HAMMER, 4},
    {"Mega Quake",
     "Wear this to use Mega Quake and rock every enemy on the ground or ceiling. It costs 7 FP.",
     14, 0x16680, {ITEM_QUAKE_HAMMER, ITEM_QUAKE_HAMMER, ITEM_QUAKE_HAMMER}, ITEM_QUAKE_HAMMER, 7},
    {"Triple Dip",
     "Lets you use three items in one turn. It costs 6 FP.",
     54, 0x1B540, {ITEM_DOUBLE_DIP, ITEM_DOUBLE_DIP}, ITEM_DOUBLE_DIP, 6},
    {"Damage Dodge",
     "A well-timed guard takes 1 more off the damage.",
     51, 0x1F680, {ITEM_DEFEND_PLUS}, ITEM_DEFEND_PLUS},
    {"Peekaboo",
     "Shows every enemy's HP in battle.",
     118, 0x213C0, {0}, ITEM_TIMING_TUTOR},
    {"Pay-Off",
     "Pays you coins after a battle for the damage you took.",
     99, 0x19EC0, {0}, ITEM_REFUND},
    /* 0.5.1: the Spin Dash's (their effects: pm64_spin_pc.c); Dizzy Attack, the 17th, is past the first range */
    {"Speedy Spin",
     "Mario's Spin Dash goes farther.",
     109, 0x1D940, {0}, ITEM_SLOW_GO},
    {"Spin Attack",
     "Mario's Spin Dash defeats weaker enemies on the spot.",
     106, 0x1DB80, {0}, ITEM_BUMP_ATTACK},
    {"Dizzy Attack",
     "Mario's Spin Dash makes an enemy dizzy before the battle.",
     107, 0x1D700, {0}, ITEM_HEAD_RATTLE},
};
#define BADGES (int)(sizeof(kBadges) / sizeof(kBadges[0]))
typedef char kTripleDipId[PORT_PM64_BADGE_TRIPLE_DIP == PORT_PM64_BADGE_MIN + 10 ? 1 : -1];
typedef char kBadgesFit[BADGES <= PORT_PM64_BADGE_COUNT + PORT_PM64_BADGE2_COUNT ? 1 : -1];
typedef char kSpinIds[PORT_PM64_BADGE_SPEEDY_SPIN == PORT_PM64_BADGE_MIN + 14 &&
                              PORT_PM64_BADGE_DIZZY_ATTACK == PORT_PM64_BADGE2_MIN
                          ? 1
                          : -1];

int portPm64BadgesActive(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("pm64_badges", 0, 0, 1);
    }
    return sOn != NULL && *sOn != 0 && portPm64Linked() != PM64_NONE && (!portStateSyncOn() || portPm64PartnersActive());
}

/* the badges a save holds keep working with the ROM unlinked (their effects are TTYD's own; their names and
 * icons stand in: pm64_badges_aurora.c), with the setting on; online as every player's game has them */
static int badgesWork(void) {
    (void)portPm64BadgesActive(); /* (its setting declared) */
    return (*portSettingsFind("pm64_badges") != 0 || (portRandoPoolWorldFinds() & PORT_FINDS_PM64_BADGES)) &&
           (!portStateSyncOn() || portPm64PartnersActive());
}

#define ATTACK_FX 5 /* Attack FX A-E: kBadges' first five */

/* badge i does what it says now. Attack FX A-E need no setting: "pm64_badges" (off by default) is Rowf and his
 * stock, and a player who wears one of these hears it (a tester wore all five with it off and heard none). Not in
 * Console-accurate mode; online as badgesWork */
static int badgeWorks(int i) {
    if (i >= 0 && i < ATTACK_FX && !portConsoleAccurate() && (!portStateSyncOn() || portPm64PartnersActive())) {
        return 1;
    }
    return badgesWork();
}

int portPm64BadgeCount(void) {
    return BADGES;
}

/* badge i's item and icon: the first PORT_PM64_BADGE_COUNT in their range, the rest in the second's */
int portPm64BadgeId(int i) {
    return i < PORT_PM64_BADGE_COUNT ? PORT_PM64_BADGE_MIN + i : PORT_PM64_BADGE2_MIN + (i - PORT_PM64_BADGE_COUNT);
}

static int iconOf(int i) {
    return i < PORT_PM64_BADGE_COUNT ? PORT_ICON_PM64_BASE + i
                                     : PORT_ICON_PM64_BADGE2_BASE + (i - PORT_PM64_BADGE_COUNT);
}

static int badgeOf(int id) {
    int i = id - PORT_PM64_BADGE_MIN;
    if (i >= 0 && i < PORT_PM64_BADGE_COUNT) {
        return i < BADGES ? i : -1;
    }
    i = id - PORT_PM64_BADGE2_MIN;
    if (i >= 0 && i < PORT_PM64_BADGE2_COUNT) {
        return PORT_PM64_BADGE_COUNT + i < BADGES ? PORT_PM64_BADGE_COUNT + i : -1;
    }
    return -1;
}

int portPm64BadgeIndex(int id) {
    return badgeOf(id);
}

int portPm64BadgeByMove(int move) {
    int i;
    for (i = 0; i < BADGES; i++) {
        if (kBadges[i].move == move) {
            return i;
        }
    }
    return -1;
}

int portPm64BadgeGrants(int id, const short** grants) {
    const int i = badgeOf(id);
    int n;
    *grants = NULL;
    if (i < 0 || !badgeWorks(i)) {
        return 0;
    }
    for (n = 0; n < PORT_BADGE_GRANTS && kBadges[i].grants[n] != 0; n++) {
    }
    *grants = kBadges[i].grants;
    return n;
}

const char* portPm64BadgeEnglish(int id) {
    const int i = badgeOf(id);
    return i >= 0 ? kBadges[i].english : "";
}

int portPm64BadgeText(int id, char* name, size_t nameSize, char* desc, size_t descSize) {
    const int i = badgeOf(id);
    unsigned nameMsg = 0, descMsg = 0;
    Pm64Move m;
    name[0] = desc[0] = '\0';
    if (i < 0) {
        return PM64_WORDS_HOST;
    }
    if (portPm64Move(kBadges[i].move, &m)) {
        /* (the spin badges' moves have no name in the table: the badge's own, numbered as its description is) */
        nameMsg = m.nameMsg != 0 ? m.nameMsg : m.fullDescMsg != 0 ? PM64_MSG(0x26, m.fullDescMsg & 0xFFFF) : 0;
        descMsg = m.fullDescMsg;
    }
    if (kBadges[i].own == NULL) { /* Attack FX A-E: ours, the sound each plays (the ROM's say only that it changes) */
        return portPm64ItemWords(kBadges[i].english, nameMsg, portPm64AttackFxDesc(id), 0, name, nameSize, desc, descSize);
    }
    return portPm64ItemWords(kBadges[i].english, nameMsg, kBadges[i].own, descMsg, name, nameSize, desc, descSize);
}

void portPm64DizzyStompText(char* name, size_t nameSize, char* desc, size_t descSize) {
    char skip[64];
    Pm64Move m;
    portPm64BadgeText(PORT_PM64_BADGE_DIZZY_STOMP, name, nameSize, desc, descSize);
    portPm64ItemWords("Dizzy Stomp", 0, "A jump that can leave an enemy dizzy.",
                      portPm64Move(kBadges[badgeOf(PORT_PM64_BADGE_DIZZY_STOMP)].move, &m) ? m.shortDescMsg : 0, skip,
                      sizeof(skip), desc, descSize);
}

/* how many of PM64 badge id are worn now (0 while they're off) */
int portPm64BadgeWorn(int id) {
    PouchData* p = pouchGetPtr();
    int i, n = 0;
    if (p == NULL || badgeOf(id) < 0 || !badgeWorks(badgeOf(id))) {
        return 0;
    }
    for (i = 0; i < MAX_BADGES; i++) {
        n += p->equippedBadges[i] == id;
    }
    return n;
}

/* --- Attack FX A-E (0.7.1): Paper Mario's own sounds --- In Paper Mario each Attack FX badge worn plays a sound
 * of its own as Mario's attack lands: A a Life Shroom's chime, B a slide whistle, C a bonked Whacka, D a Bellbell
 * Plant's ring (Lavalava Island's), E a Yoshi's call (one of those worn picked at random per hit, as TTYD picks
 * among its own). Here each counts as one of TTYD's five (kBadges' grants: what Hooktail is weak to, how the game
 * picks among those worn) and, as the hit's TTYD Attack FX sound would play, its Paper Mario sound plays in its
 * place, the TTYD one its stand-in (its timing and 3D place; pm64_sfx.h). With no ROM linked, or its sounds
 * unread, the TTYD Attack FX's own sound plays. */
typedef struct AttackFx {
    int badge;         /* kBadges' index */
    short ttyd;        /* the TTYD Attack FX it counts as */
    const char* sound; /* the PM64 sound's name (port/pm64_sound_ids.h) */
    const char* desc;  /* its description (Paper Cut's: the ROM's says only that the sound changes) */
} AttackFx;
static const AttackFx kAttackFx[] = {
    {0, ITEM_ATTACK_FX_R, "SOUND_BADGE_FX_CHIME", "Mario's attacks ring out with a Life Shroom's chime."},
    {1, ITEM_ATTACK_FX_G, "SOUND_BADGE_FX_WHISTLE", "Mario's attacks sound like a slide whistle."},
    {2, ITEM_ATTACK_FX_B, "SOUND_BADGE_FX_BUMP", "Mario's attacks make the sound of a bonked Whacka."},
    {3, ITEM_ATTACK_FX_Y, "SOUND_BADGE_FX_BELL", "Mario's attacks ring like a Bellbell Plant."},
    {4, ITEM_ATTACK_FX_P, "SOUND_BADGE_FX_YOSHI", "Mario's attacks sound like a Yoshi's call."},
};
typedef char kAttackFxFit[sizeof(kAttackFx) / sizeof(kAttackFx[0]) == ATTACK_FX ? 1 : -1];

const char* portPm64AttackFxDesc(int id) {
    const int i = badgeOf(id);
    int k;
    for (k = 0; k < ATTACK_FX && i >= 0; k++) {
        if (kAttackFx[k].badge == i) {
            return kAttackFx[k].desc;
        }
    }
    return NULL;
}

/* the Attack FX that counts as ttydBadge, how many of its PM64 badge are worn (*pm64) and of the others that count
 * as ttydBadge (*ttyd: TTYD's own, and any other Paper Cut badge granting it) */
static const AttackFx* attackFxWorn(int ttydBadge, int* pm64, int* ttyd) {
    PouchData* p = pouchGetPtr();
    int k, j;
    *pm64 = *ttyd = 0;
    for (k = 0; k < ATTACK_FX && kAttackFx[k].ttyd != ttydBadge; k++) {
    }
    if (k == ATTACK_FX || p == NULL) {
        return k == ATTACK_FX ? NULL : &kAttackFx[k];
    }
    *pm64 = portPm64BadgeWorn(portPm64BadgeId(kAttackFx[k].badge));
    for (j = 0; j < MAX_BADGES; j++) {
        *ttyd += p->equippedBadges[j] == ttydBadge;
    }
    *ttyd += portBadgeEquippedGrants(ttydBadge) - *pm64;
    return &kAttackFx[k];
}

int portPm64AttackFxShare(int ttydBadge) {
    int pm64, ttyd;
    attackFxWorn(ttydBadge, &pm64, &ttyd);
    return pm64 > 0 && ttyd > 0 ? 2 : 1;
}

const char* portPm64AttackFxSfx(int ttydBadge, const char* ttydSfx) {
    static char sName[96];
    static int sLog = -1;
    /* (a TTYD and a PM64 badge of one colour both worn: that colour's hits theirs in turn, no game rng. A turn of
       each colour's own: one turn for all gave a jump's first hit always to Paper Mario's and its second, the one
       left ringing, always to TTYD's) */
    static unsigned sTurn[ATTACK_FX];
    const AttackFx* fx;
    const char* out = ttydSfx;
    const char* why = "no PM64 Attack FX of it worn";
    int pm64, ttyd;
    if (sLog < 0) {
        const char* e = getenv("TTYD_PM64_SFX_LOG");
        sLog = e != NULL && e[0] == '1';
    }
    fx = attackFxWorn(ttydBadge, &pm64, &ttyd);
    if (pm64 > 0 && (ttyd <= 0 || (sTurn[fx - kAttackFx]++ & 1) == 0)) {
        if (!portPm64SfxReady()) {
            why = "no Paper Mario sounds (no ROM linked or its audio unread)";
        } else if (!portPm64SfxHas(fx->sound)) {
            why = "this ROM hasn't the sound";
        } else {
            snprintf(sName, sizeof(sName), "%s|%s", fx->sound, ttydSfx);
            portPm64SfxOwnNext(); /* (its own sound whatever PM64 sounds is set to: the badge is the pick) */
            out = sName;
            why = NULL;
        }
    } else if (pm64 > 0) {
        why = "the TTYD badge's turn";
    }
    if (sLog) {
        if (why == NULL) {
            printf("[attackfx] %s: %s (PM64), stand-in %s\n", kBadges[fx->badge].english, fx->sound, ttydSfx);
        } else {
            printf("[attackfx] %s: %s (TTYD: %s)\n", fx != NULL && pm64 > 0 ? kBadges[fx->badge].english : "TTYD",
                   ttydSfx, why);
        }
        fflush(stdout);
    }
    return out;
}

/* --- their FP (0.6.0): Paper Mario 64's own, not their TTYD copies' stacked cost --- */

static int moveFpOf(int i) {
    Pm64Move m;
    if (portPm64Move(kBadges[i].move, &m) && m.costFP > 0) {
        return m.costFP; /* (the ROM's own move table: what its text says) */
    }
    return kBadges[i].fp; /* (no ROM linked: the badge kept from a save) */
}

int portPm64BadgeMoveFp(int id) {
    const int i = badgeOf(id);
    return i >= 0 ? moveFpOf(i) : 0;
}

int portPm64BadgeWeaponFp(const void* unitPtr, int itemId, int count, int* ttydCount, int* fp) {
    const BattleUnit* unit = (const BattleUnit*)unitPtr;
    PouchData* p = pouchGetPtr();
    int j, k, copies = 0, sum = 0;
    *ttydCount = count;
    *fp = 0;
    if (p == NULL || itemId == 0 || !badgesWork() || portBrothersPartnerUnit(unitPtr)) {
        return 0; /* (Brothers mode's Luigi: his own moves, one badge's cost: portBrothersWeaponBadge) */
    }
    if (itemId == ITEM_DOUBLE_DIP) {
        return 0; /* (Double Dip's cost doesn't scale with copies: a PM64 Triple Dip's two leave it TTYD's) */
    }
    if (itemId == ITEM_TRIPLE_DIP) {
        /* the Triple Dip choice (badgeWeapon_3KaiItem): one move, whoever gives it; TTYD's cost when a TTYD
           Triple Dip or two TTYD Double Dips give it, else the PM64 Triple Dip's own */
        const int pm = portPm64BadgeWorn(PORT_PM64_BADGE_TRIPLE_DIP);
        if (pm == 0 || count > 0 || unit == NULL || unit->currentKind != UNIT_MARIO ||
            pouchEquipCheckBadge(ITEM_DOUBLE_DIP) - 2 * pm >= 2) {
            return 0;
        }
        *ttydCount = 0;
        *fp = moveFpOf(badgeOf(PORT_PM64_BADGE_TRIPLE_DIP));
        return 1;
    }
    /* each PM64 badge worn that counts as this move: its copies off the count, its own FP added once */
    for (j = 0; j < MAX_BADGES; j++) {
        const int i = badgeOf(p->equippedBadges[j]);
        int n = 0;
        if (i < 0) {
            continue;
        }
        for (k = 0; k < PORT_BADGE_GRANTS && kBadges[i].grants[k] != 0; k++) {
            n += kBadges[i].grants[k] == itemId;
        }
        if (n > 0) {
            copies += n;
            sum += moveFpOf(i);
        }
    }
    if (copies == 0) {
        return 0;
    }
    *ttydCount = count - copies;
    *fp = sum;
    return 1;
}

/* $TTYD_FP_LOG: the FP each PM64-touched move shows in the battle menu (BtlUnit_GetWeaponCost, what the menu
   draws and the move pays), logged as it changes: "[fp] shown Quake Hammer: 10 FP (TTYD-priced copies 1, PM64 FP 7,
   Flower Saver 0)" (tests/port/testpass/pm64_fp_*.json) */
static void fpLog(void) {
    static int sOn = -1;
    static int sLast[6] = {-1, -1, -1, -1, -1, -1};
    static const struct {
        BattleWeapon* w;
        const char* name;
    } kMoves[6] = {
        {&badgeWeapon_GatsunJump, "Power Jump"}, {&badgeWeapon_NemuraseFumi, "Sleepy Stomp"},
        {&badgeWeapon_GatsunHammer, "Power Smash"}, {&badgeWeapon_JishinHammer, "Quake Hammer"},
        {&badgeWeapon_2KaiItem, "Double Dip"}, {&badgeWeapon_3KaiItem, "Triple Dip"},
    };
    BattleUnit* mario;
    int i;
    if (sOn < 0) {
        sOn = getenv("TTYD_FP_LOG") != NULL;
    }
    if (!sOn) {
        return;
    }
    if (gp == NULL || !gp->inBattle || _battleWorkPointer == NULL ||
        (mario = BattleGetMarioPtr(_battleWorkPointer)) == NULL) {
        for (i = 0; i < 6; i++) {
            sLast[i] = -1;
        }
        return;
    }
    for (i = 0; i < 6; i++) {
        const int itemId = kMoves[i].w->itemId;
        /* (the move is in the menu: the dips by the unit's counts, the rest by the badges worn) */
        const int there = itemId == ITEM_TRIPLE_DIP   ? mario->badgesEquipped.TripleDip
                          : itemId == ITEM_DOUBLE_DIP ? mario->badgesEquipped.DoubleDip
                                                      : pouchEquipCheckBadge(itemId);
        const int count = pouchEquipCheckBadge(itemId); /* (as BtlUnit_GetWeaponCost counts) */
        int cost, ttyd = count, fp = 0;
        if (there <= 0) {
            continue;
        }
        cost = BtlUnit_GetWeaponCost(mario, kMoves[i].w);
        if (cost == sLast[i]) {
            continue;
        }
        sLast[i] = cost;
        if (!portPm64BadgeWeaponFp(mario, itemId, count, &ttyd, &fp)) {
            ttyd = count;
            fp = 0;
        }
        printf("[fp] shown %s: %d FP (TTYD-priced copies %d, PM64 FP %d, Flower Saver %d)\n", kMoves[i].name, cost,
               ttyd, fp, (int)mario->badgesEquipped.FlowerSaver);
    }
}

int portPm64Peekaboo(void) {
    return portPm64BadgeWorn(PORT_PM64_BADGE_PEEKABOO) > 0;
}

int portPm64PayOff(void) {
    return portPm64BadgeWorn(PORT_PM64_BADGE_PAY_OFF);
}

/* --- the items' table entries --- */

static unsigned sFilledGen PORT_STATE_DATA = ~0u; /* (with the table, over a state) */

void portPm64BadgesFill(void) {
    int i;
    if (sFilledGen == portPm64Generation()) {
        return;
    }
    sFilledGen = portPm64Generation();
    portItemsInit();
    for (i = 0; i < BADGES; i++) {
        ItemData* d = &itemDataTable[portPm64BadgeId(i)];
        const ItemData* look = &itemDataTable[kBadges[i].looks];
        Pm64Move m;
        int bp = portBadgeRealCost(kBadges[i].looks);
        if (portPm64Move(kBadges[i].move, &m) && m.costBP > 0) {
            bp = m.costBP;
        }
        portLuigiChallengeSetCost(portPm64BadgeId(i), bp);
        d->buy_price = d->discount_price = (u16)portBadgeMakerPrice(bp);
        d->sell_price = (u16)(d->buy_price / 2);
        d->star_piece_price = 0;
        d->type_sort_order = (s16)(look->type_sort_order + 1);
        d->usable_locations = 0;
        d->battle_params = NULL;
        d->icon_id = (u16)(portPm64Linked() != PM64_NONE ? iconOf(i) : look->icon_id);
    }
}

int portPm64MerchantStock(int* out, int max) {
    int i, n = 0;
    const int spin = portSpinDashOn();
    if (portPm64BadgesActive()) {
        portPm64BadgesFill();
        for (i = 0; i < BADGES && n < max; i++) {
            const int id = portPm64BadgeId(i);
            if (!spin && (id == PORT_PM64_BADGE_SPEEDY_SPIN || id == PORT_PM64_BADGE_SPIN_ATTACK ||
                          id == PORT_PM64_BADGE_DIZZY_ATTACK)) {
                continue; /* (the Spin Dash's: sold with it on, pm64_spin.h) */
            }
            out[n++] = id;
        }
    }
    return n + portPm64FoodStock(out + n, max - n); /* and Tayce T.'s ingredients (pm64_food_pc.c) */
}

/* --- the icons: CI4 with an RGBA5551 palette, made GX RGBA8 (4x4 tiles: AR then GB) --- */

#define ICON_W 32
#define ICON_H 32
#define OUT_WH 64      /* the texture made: the picture cropped to what it shows and drawn over it, finer */
#define OUT_FILL 0.88f /* how much of the frame the picture's larger side fills: the game's own badges' and items' */
/* the badges', then Tayce T.'s recipes', then the badges past the first range's */
#define ICONS (PORT_PM64_BADGE_COUNT + PORT_PM64_FOOD_COUNT + PORT_PM64_BADGE2_COUNT)
static unsigned char sIcon[ICONS][OUT_WH * OUT_WH * 4] __attribute__((aligned(32)));
static unsigned sIconGen[ICONS];

/* A PM64 icon's 32x32 has a wide empty margin round its picture; the game's icons fill their frame (an icon
 * borrows a game icon's frame, icondrv.c, and is drawn at its size). So the picture is cut to what it shows,
 * squared about its middle, and stretched over OUT_FILL of the texture (bilinear: as the game's own soft
 * icons), into GX RGBA8 tiles. px: the ROM's 32x32 as RGBA. */
static void iconFit(const unsigned char px[ICON_H][ICON_W][4], unsigned char* o) {
    int x, y, x0 = ICON_W, y0 = ICON_H, x1 = -1, y1 = -1, tx, ty;
    float cx, cy, side;
    for (y = 0; y < ICON_H; y++) {
        for (x = 0; x < ICON_W; x++) {
            if (px[y][x][3] != 0) {
                x0 = x < x0 ? x : x0;
                y0 = y < y0 ? y : y0;
                x1 = x > x1 ? x : x1;
                y1 = y > y1 ? y : y1;
            }
        }
    }
    if (x1 < 0) {
        x0 = y0 = 0;
        x1 = ICON_W - 1;
        y1 = ICON_H - 1;
    }
    cx = (x0 + x1 + 1) * 0.5f;
    cy = (y0 + y1 + 1) * 0.5f;
    side = (float)((x1 - x0 > y1 - y0 ? x1 - x0 : y1 - y0) + 1) / OUT_FILL;
    if (side > (float)ICON_W) {
        side = (float)ICON_W; /* (never smaller than the ROM draws it) */
    }
    for (ty = 0; ty < OUT_WH; ty += 4) {
        for (tx = 0; tx < OUT_WH; tx += 4) {
            for (y = 0; y < 4; y++) {
                for (x = 0; x < 4; x++) {
                    /* the source point under this texel's middle, and its four neighbours' mix */
                    const float sx = cx - side * 0.5f + ((float)(tx + x) + 0.5f) * side / OUT_WH - 0.5f;
                    const float sy = cy - side * 0.5f + ((float)(ty + y) + 0.5f) * side / OUT_WH - 0.5f;
                    const int ix = (int)(sx + 1.0f) - 1, iy = (int)(sy + 1.0f) - 1;
                    const float fx = sx - (float)ix, fy = sy - (float)iy;
                    float acc[4] = {0, 0, 0, 0}, wsum = 0.f;
                    int c, k = (y * 4 + x) * 2, dx, dy;
                    for (dy = 0; dy < 2; dy++) {
                        for (dx = 0; dx < 2; dx++) {
                            const int qx = ix + dx, qy = iy + dy;
                            const float wgt = (dx ? fx : 1.f - fx) * (dy ? fy : 1.f - fy);
                            float a;
                            if (qx < 0 || qy < 0 || qx >= ICON_W || qy >= ICON_H) {
                                continue; /* (outside: clear) */
                            }
                            a = px[qy][qx][3] / 255.f;
                            for (c = 0; c < 3; c++) {
                                acc[c] += px[qy][qx][c] * a * wgt; /* (colour weighted by alpha: no dark fringe) */
                            }
                            acc[3] += a * wgt;
                            wsum += wgt;
                        }
                    }
                    (void)wsum;
                    o[k] = (unsigned char)(acc[3] * 255.f + 0.5f);
                    for (c = 0; c < 3; c++) {
                        acc[c] = acc[3] > 0.f ? acc[c] / acc[3] : 0.f;
                    }
                    o[k + 1] = (unsigned char)(acc[0] + 0.5f);
                    o[32 + k] = (unsigned char)(acc[1] + 0.5f);
                    o[32 + k + 1] = (unsigned char)(acc[2] + 0.5f);
                }
            }
            o += 64;
        }
    }
}

/* an icon id's badge index, -1 when it isn't a badge's */
static int iconBadge(int iconId) {
    int i = iconId - PORT_ICON_PM64_BASE;
    if (i >= 0 && i < PORT_PM64_BADGE_COUNT) {
        return i < BADGES ? i : -1;
    }
    i = iconId - PORT_ICON_PM64_BADGE2_BASE;
    if (i >= 0 && i < PORT_PM64_BADGE2_COUNT && PORT_PM64_BADGE_COUNT + i < BADGES) {
        return PORT_PM64_BADGE_COUNT + i;
    }
    return -1;
}

const void* portPm64BadgeIcon(int iconId, int* w, int* h) {
    const int b = iconBadge(iconId);
    /* its picture's slot: a first-range badge's or a recipe's by its icon id, a second-range badge's after them */
    const int i = b >= PORT_PM64_BADGE_COUNT ? PORT_PM64_BADGE_COUNT + PORT_PM64_FOOD_COUNT + (b - PORT_PM64_BADGE_COUNT)
                                             : iconId - PORT_ICON_PM64_BASE;
    const uint8_t* arc;
    size_t size;
    unsigned at;
    int looks;
    if (b >= 0) {
        at = kBadges[b].icon;
    } else if (!portPm64FoodIcon(iconId, &at, &looks)) {
        return NULL;
    }
    if (i < 0 || i >= ICONS || (arc = portPm64Segment(PM64_SEG_ICONS, &size)) == NULL || at + ICON_W * ICON_H / 2 + 32 > size) {
        return NULL;
    }
    *w = OUT_WH;
    *h = OUT_WH;
    if (sIconGen[i] != portPm64Generation() + 1) {
        const uint8_t* px = arc + at;
        const uint8_t* pal = px + ICON_W * ICON_H / 2;
        static unsigned char rgba[ICON_H][ICON_W][4];
        int x, y;
        for (y = 0; y < ICON_H; y++) {
            for (x = 0; x < ICON_W; x++) {
                const int c = (px[(y * ICON_W + x) / 2] >> ((x & 1) ? 0 : 4)) & 0xF;
                const unsigned v = (unsigned)pal[c * 2] << 8 | pal[c * 2 + 1];
                rgba[y][x][0] = (unsigned char)(((v >> 11) & 0x1F) * 255 / 31);
                rgba[y][x][1] = (unsigned char)(((v >> 6) & 0x1F) * 255 / 31);
                rgba[y][x][2] = (unsigned char)(((v >> 1) & 0x1F) * 255 / 31);
                rgba[y][x][3] = (v & 1) ? 0xFF : 0x00;
            }
        }
        iconFit((const unsigned char(*)[ICON_W][4])rgba, sIcon[i]);
        sIconGen[i] = portPm64Generation() + 1;
    }
    return sIcon[i];
}

unsigned portPm64IconBinId(unsigned iconId) {
    if (portPm64SpiritIconBin(iconId) != iconId) {
        return portPm64SpiritIconBin(iconId); /* (a Star Spirit move's: a Special's frame, port/pm64_spirits.h) */
    }
    if ((iconId >= PORT_ICON_PM64_BASE && iconId < PORT_ICON_PM64_BASE + PORT_PM64_BADGE_COUNT) ||
        (iconId >= PORT_ICON_PM64_BADGE2_BASE && iconId < PORT_ICON_PM64_BADGE2_BASE + PORT_PM64_BADGE2_COUNT)) {
        const int i = iconBadge((int)iconId);
        return itemDataTable[i >= 0 ? kBadges[i].looks : ITEM_POWER_JUMP].icon_id;
    }
    {
        unsigned at;
        int looks;
        if (portPm64FoodIcon((int)iconId, &at, &looks)) {
            return itemDataTable[looks].icon_id; /* (a dish's: the game's dish's frame) */
        }
    }
    return iconId;
}

/* --- Dizzy Stomp: Sleepy Stomp's weapon as it, while Dizzy Stomp is worn and no Sleepy Stomp --- */

/* (in a state with the weapon and the item table they tell of, PORT_STATE_DATA: a battle's retry state holds Dizzy
   Stomp's numbers, and a mark outside it took those for Sleepy Stomp's own after a Game Over's Retry) */
static BattleWeapon sSleepy PORT_STATE_DATA;
static const char* sSleepyDesc PORT_STATE_DATA; /* the badge's own description (the Jump list's help shows it; its icon stays Sleepy Stomp's: the battle menu draws icons from icon.bin only) */
static int sSwapped PORT_STATE_DATA;

void portPm64BadgesBattleFrame(void) {
    PouchData* p = pouchGetPtr();
    int want = 0, i, real = 0;
    fpLog();
    if (gp != NULL && gp->inBattle && p != NULL && portPm64BadgeWorn(PORT_PM64_BADGE_DIZZY_STOMP) > 0) {
        for (i = 0; i < MAX_BADGES; i++) {
            real += p->equippedBadges[i] == ITEM_SLEEPY_STOMP;
        }
        want = real == 0;
    }
    if (want && !sSwapped) {
        BattleWeapon* w = &badgeWeapon_NemuraseFumi;
        sSleepy = *w;
        w->name = "pc_pm64_dizzy_stomp";
        w->description = "pc_pm64_dizzy_stomp_desc";
        w->dizzyChance = w->sleepChance > 0 ? w->sleepChance : 100;
        w->dizzyTime = w->sleepTime > 0 ? w->sleepTime : 2;
        w->sleepChance = 0;
        w->sleepTime = 0;
        sSleepyDesc = itemDataTable[ITEM_SLEEPY_STOMP].description;
        itemDataTable[ITEM_SLEEPY_STOMP].description = "pc_pm64_dizzy_stomp_desc";
        sSwapped = 1;
    } else if (!want && sSwapped) {
        badgeWeapon_NemuraseFumi = sSleepy;
        itemDataTable[ITEM_SLEEPY_STOMP].description = sSleepyDesc;
        sSwapped = 0;
    }
}
