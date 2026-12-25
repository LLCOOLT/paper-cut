/* battle_rules_test: the arithmetic of the Remake rules' battle rows (port/include/port/battle_rules_math.h), on
 * numbers made up here: with a row off the game's own, on the linked remake's or ours. (That each row's setting is
 * declared in every build: tools/port/settings_declared_lint.py.) */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "port/battle_rules_math.h"

static int sFailed;

#define CHECK(cond)                                           \
    do {                                                      \
        if (!(cond)) {                                        \
            printf("FAILED line %d: %s\n", __LINE__, #cond);  \
            sFailed++;                                        \
        }                                                     \
    } while (0)

static void draws(void) {
    static const int kWeights[] = {3, 0, 5, 2};
    int count[5] = {0}, r, i;
    for (r = 0; r < 10; r++) {
        count[pbrPick(kWeights, 4, r)]++;
    }
    for (i = 0; i < 4; i++) {
        CHECK(count[i] == kWeights[i]);
    }
    CHECK(pbrPick(kWeights, 4, 10) == 4);
    CHECK(pbrWeight(12.5f, 0) == 125 && pbrWeight(0.125f, 1) == 125 && pbrWeight(-1.0f, 0) == 0);
}

static void mercy(void) {
    static const int kStep[2] = {70, 30}, kPercent[2] = {11, 22};
    int hp;
    CHECK(pbrMercy(100, 100) == 0 && pbrMercy(PBR_MERCY_FROM, 100) == 0);
    CHECK(pbrMercy(0, 0) == 0 && pbrMercy(1, 200) == PBR_MERCY_MOST);
    for (hp = 1; hp <= 100; hp++) {
        CHECK(pbrMercy(hp, 100) <= pbrMercy(hp - 1, 100));
    }
    CHECK(pbrMercyStep(71, 100, kStep, kPercent) == 0);
    CHECK(pbrMercyStep(70, 100, kStep, kPercent) == 11 && pbrMercyStep(31, 100, kStep, kPercent) == 11);
    CHECK(pbrMercyStep(30, 100, kStep, kPercent) == 22 && pbrMercyStep(0, 100, kStep, kPercent) == 22);
}

static void arena(void) {
    int p;
    /* the game's own sums (tou.c fight_money) */
    for (p = 1; p <= PBR_ARENA_LOWEST; p++) {
        CHECK(pbrArenaPay(p) == (int)(0.99f + ((p > 10 ? 2.0f : 5.0f) + (21 - p) / 2.0f)));
        CHECK(pbrArenaPay(p) >= pbrArenaPay(p + 1));
    }
    CHECK(pbrArenaPay(0) == 20 && pbrArenaPay(99) == pbrArenaPay(PBR_ARENA_LOWEST));
    CHECK(pbrArenaBonus(5) == 3 && pbrArenaBonus(20) == 10);
}

static void conditions(void) {
    int last[PBR_KEPT] = {0}, seen[15] = {0}, i, n, prev = 0;
    unsigned r = 1;
    CHECK(pbrConditionTaken(last, 3, 9));
    for (i = 0; i < PBR_KEPT; i++) {
        last[i] = i + 1;
    }
    for (n = 0; n < PBR_KEPT; n++) {
        CHECK(!pbrConditionTaken(last, 1, n));
        CHECK(pbrConditionTaken(last, PBR_KEPT, n));
        CHECK(pbrConditionTaken(last, 5, n) == (n < 5));
        CHECK(pbrConditionTaken(last, 14, n));
    }
    memset(last, 0, sizeof(last));
    for (n = 0; n < 5000; n++) {
        int code, roll, tries = -1;
        do {
            r = r * 1103515245u + 12345u;
            code = (int)((r >> 16) % 14) + 1;
            r = r * 1103515245u + 12345u;
            roll = (int)((r >> 16) % PBR_KEPT);
        } while (++tries < 100 && !pbrConditionTaken(last, code, roll));
        CHECK(tries < 100 && code != prev);
        for (i = PBR_KEPT - 1; i > 0; i--) {
            last[i] = last[i - 1];
        }
        last[0] = prev = code;
        seen[code]++;
    }
    for (i = 1; i <= 14; i++) {
        CHECK(seen[i] > 100);
    }
}

/* on, off, linked and not: what each row does then */
static void rows(void) {
    int on, own, linked, online, seeded, price, k;
    for (own = 5; own <= 999; own += 7) {
        CHECK(pbrBounty(0, own, -1) == 0 && pbrBounty(0, own, 40) == 0);          /* off */
        CHECK(pbrBounty(1, own, -1) == own);                                      /* nothing read: our own */
        CHECK(pbrBounty(1, own, 40) == 40 && pbrBounty(1, own, 0) == 0);          /* the copy's, none too */
        CHECK(pbrBounty(1, -1, 40) == 0 && pbrBounty(1, -1, -1) == 0);            /* another form to come */
    }
    for (k = 0; k < 16; k++) {
        on = k & 1, linked = k >> 1 & 1, online = k >> 2 & 1, seeded = k >> 3 & 1;
        CHECK(pbrPricesWanted(on, linked, online, seeded) == (k == 3)); /* on and linked, nothing else */
    }
    for (price = 10; price < 300; price += 9) {
        CHECK(pbrPriceNext(price, price, 77, 1) == 77 && pbrPriceNext(77, price, 77, 0) == price); /* in, and back */
        CHECK(pbrPriceNext(77, price, 77, 1) == 77 && pbrPriceNext(price, price, 77, 0) == price); /* already so */
        CHECK(pbrPriceNext(price, price, 0, 1) == price && pbrPriceNext(0, price, 0, 0) == 0);     /* names none */
        CHECK(pbrPriceNext(5, price, 77, 1) == 5 && pbrPriceNext(5, price, 77, 0) == 5);           /* another's */
    }
    CHECK(pbrDooplissUp(1, 0) == 1 && pbrDooplissUp(1, 1) == 0);
    CHECK(pbrDooplissUp(0, 0) == 0 && pbrDooplissUp(0, 1) == 0);
}

static void bounties(void) {
    static const int kAmount[] = {1, 5, 50, 100, 200, 999};
    unsigned k;
    int f, n;
    for (f = 0; f < 100; f++) {
        CHECK(pbrPitBounty(f) >= 1 && pbrPitBounty(f) <= pbrPitBounty(f + 1));
        CHECK(pbrPitBounty(f) == pbrPitBounty(f / 10 * 10));
    }
    for (k = 0; k < sizeof(kAmount) / sizeof(kAmount[0]); k++) {
        for (n = 0, f = 0; f < 90; f++) {
            CHECK(pbrFallen(kAmount[k], f, 90) >= n);
            n = pbrFallen(kAmount[k], f, 90);
        }
        CHECK(n == kAmount[k] && pbrFallen(kAmount[k], 500, 90) == n);
    }
}

static void starPower(void) {
    static const float kDone[3] = {3.0f, 2.0f, 1.5f};
    static const float kLevel[3] = {0.0f, 0.5f, 1.5f};
    static const int kMembers[5] = {0, 1, 20, 100, 200};
    int m, l, s;
    for (m = 0; m < 5; m++) {
        for (l = 0; l < 3; l++) {
            for (s = 0; s < 2; s++) {
                const double crowd = sqrt(4.0 * kMembers[m]), c = 0.8 * kLevel[l], y = s ? 0.4 : 0.0;
                const double times = c > 0.0 ? (s ? 3.0 : 2.0) : s ? 1.5 : 0.0;
                const int got = pbrStarPower((float)crowd, (float)c, (float)y, kDone, 1.25f);
                CHECK(fabs(crowd * (c + y) * times * 1.25 - got) <= 1.01);
                CHECK((got == 0) == (m == 0 || (l == 0 && !s)));
            }
        }
    }
    CHECK(pbrStarPower(10.0f, -1.0f, 0.0f, kDone, 1.0f) == 0);
}

static void runStreak(void) {
    int i;
    for (i = 0; i < PBR_STREAK_MAX; i++) {
        CHECK(pbrRunRate(60, i + 1) < pbrRunRate(60, i));
        CHECK(pbrRunRate(100, i) == 100 && pbrRunRate(0, i) == 0 && pbrRunRate(1, i) == 1);
    }
    CHECK(pbrRunRate(60, 0) == 60 && pbrRunRate(60, 1) == 45);
    CHECK(pbrRunStreakNext(0, 60, 1, 2) == 1 && pbrRunStreakNext(2, 60, 1, 2) == 2);
    CHECK(pbrRunStreakNext(1, 60, 0, 2) == 0 && pbrRunStreakNext(0, 60, 0, 2) == 0);
    CHECK(pbrRunStreakNext(1, 100, 1, 2) == 1 && pbrRunStreakNext(1, 100, 0, 2) == 1);
}

static void shorterTurns(void) {
    int t;
    for (t = 1; t <= 10; t++) {
        CHECK(pbrShorterTurns(t) >= 1 && pbrShorterTurns(t) <= t && (t < 3 || pbrShorterTurns(t) < t));
    }
}

static void wake(void) {
    int hurt;
    for (hurt = 1; hurt < 99; hurt++) {
        CHECK(pbrWake(hurt, 50) >= pbrWake(hurt - 1, 50) && pbrWake(hurt, 50) > 0 && pbrWake(hurt, 50) <= 50);
    }
    CHECK(pbrWake(99, 50) == 50 && pbrWake(1, 50) < 50);
}

static void swoop(void) {
    CHECK(pbrSwoop(5, 9, 20, 20, PBR_DRINKS_ROUND) == 1); /* enough of them drank */
    CHECK(pbrSwoop(9, 9, 20, 20, 0) == -1);               /* not hurt */
    CHECK(pbrSwoop(5, 9, 20, 20, 0) == 0);                /* hurt */
    CHECK(pbrSwoop(5, 9, 1, 20, 0) == -1);                /* hurt, but so is Mario's side */
}

/* every row off is the game's own number, whatever is linked; on, the linked remake's, else ours */
static void switches(void) {
    static const int kStep[2] = {70, 30}, kPercent[2] = {11, 22}, kWeights[4] = {5, 3, 0, 2};
    int linked, k, t, count[4] = {0}, bonus;
    for (k = 1; k < 100; k++) {
        CHECK(pbrLevel(0, k, 40) == k && pbrLevel(1, k, 0) == k && pbrLevel(1, k, 40) == 40);
        CHECK(pbrMerlee(0, k, 90, 20) == 90 && pbrMerlee(1, k, 90, 20) == (k == 99 ? 70 : 90)); /* 98 as before */
        CHECK(pbrWakeChance(0, 50, k % 4, k % 3 - 1, k) == 50);
        CHECK(pbrWakeChance(1, 50, PBR_HIT_OURS, 30, k) == 0 && pbrWakeChance(1, 50, PBR_HIT_NONE, 30, k) == 0);
        CHECK(pbrWakeChance(1, 50, PBR_HIT_CHARGED, 30, k) == 100);
        CHECK(pbrWakeChance(1, 50, PBR_HIT_OTHER, 30, k) == 30 && pbrWakeChance(1, 50, PBR_HIT_OTHER, 0, k) == 0);
        CHECK(pbrWakeChance(1, 50, PBR_HIT_OTHER, -1, k) == pbrWake(k, 50));
        CHECK(pbrMercyChance(0, k & 1, k, 100, kStep, kPercent) == 0);
        CHECK(pbrMercyChance(1, 1, k, 100, kStep, kPercent) == (k <= 30 ? 22 : k <= 70 ? 11 : 0));
        CHECK(pbrMercyChance(1, 0, k, 100, NULL, NULL) == pbrMercy(k, 100));
        CHECK(pbrJunk(k, 1) == 0 && pbrJunk(k, 0) >= 1 && pbrJunk(k, 0) * 2 <= k + 1);
        CHECK(pbrAppeal(0, 25, k) == 25 && pbrAppeal(1, 25, 0) == 25 && pbrAppeal(1, 25, k) == k);
    }
    for (t = 1; t <= 9; t++) { /* poison, sleep and stop alike */
        CHECK(pbrStatusTurns(0, t, 1, 2, 4, 1) == t && pbrStatusTurns(0, t, 0, 0, 0, 0) == t);
        CHECK(pbrStatusTurns(1, t, 0, 0, 0, 0) == pbrShorterTurns(t) && pbrStatusTurns(1, t, 1, 2, 2, 0) == 2);
        CHECK(pbrStatusTurns(1, t, 1, 2, 4, t) >= 2 && pbrStatusTurns(1, t, 1, 2, 4, t) <= 4);
        CHECK(pbrThrows(0, t, NULL, 0) == t && pbrThrows(0, t, kWeights, 0) == t);
    }
    for (k = 0; k < 10; k++) {
        count[pbrThrows(1, 9, kWeights, k)]++;
    }
    CHECK(count[0] == 5 && count[1] == 3 && count[2] == 0 && count[3] == 2 && pbrThrows(1, 9, kWeights, 10) == 0);
    for (k = 0, t = 0; k < PBR_THROW_ONE_IN; k++) {
        t += pbrThrows(1, 9, NULL, k);
    }
    CHECK(t == 1);
    CHECK(pbrStreakMost(0) == PBR_STREAK_OWN && pbrStreakMost(-1) == PBR_STREAK_OWN && pbrStreakMost(1) == 1);
    CHECK(pbrStreakMost(9) == PBR_STREAK_MAX);
    CHECK(pbrRunStart(0, 60, 3, 3) == 60 && pbrRunStart(1, 60, 0, 2) == 60 && pbrRunStart(1, 60, 1, 2) == 45);
    CHECK(pbrRunStart(1, 60, 3, 2) == pbrRunStart(1, 60, 2, 2) && pbrRunStart(1, 100, 3, 3) == 100);
    for (linked = 0; linked < 2; linked++) {
        for (k = 0; k < 4; k++) {
            const int won = k & 1, kept = k >> 1;
            CHECK(pbrGlitzPay(0, 17, won, kept, 3, linked, 40, 8, &bonus) == 17 && bonus == 0);
            t = pbrGlitzPay(1, 17, won, kept, 3, linked, 40, 8, &bonus);
            CHECK(bonus == (won && kept ? linked ? 8 : pbrArenaBonus(pbrArenaPay(3)) : 0));
            CHECK(t - bonus == (linked ? 40 : won ? pbrArenaPay(3) : 17));
        }
    }
    CHECK(pbrThrowCount(0, 0) == 0 && pbrThrowCount(0, 1) == 0 && pbrThrowCount(1, 0) == 1 && pbrThrowCount(1, 1) == 2);
}

int main(void) {
    switches();
    swoop();
    wake();
    shorterTurns();
    bounties();
    rows();
    starPower();
    runStreak();
    conditions();
    arena();
    mercy();
    draws();
    printf("battle_rules_test: %s\n", sFailed ? "FAILED" : "ok");
    return sFailed != 0;
}
