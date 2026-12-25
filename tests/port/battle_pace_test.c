/* A shared battle's pace and its one limit, without a game (tests/port/battle_pace_check.py): the game's own rules
 * (battle_pace_pc.c) in battles of two games over a line. Player 1's game goes on a step at a time and says each to the
 * other, which plays them as they come; some need the other player's outcome (a command, a guard), pressed on their own
 * screen and sent. The line delivers in order: a lost message is sent again, later each time, and everything behind it
 * waits. Checked over many battles: never over twice the speed in view, a turn of one's own never hurried, no wait over
 * the limit, and no press landed before a stall of up to four seconds called a miss. The same battles by the rules
 * before are counted beside them. */
#include "port/battle_pace.h"
#include <stdio.h>
#include <stdlib.h>

#define FRAME 16.667
#define STEPS 48
#define MOST(a, b) ((a) > (b) ? (a) : (b))

static unsigned sSeed;
static double rnd(double lo, double hi) {
    sSeed = sSeed * 1664525u + 1013904223u;
    return lo + (hi - lo) * ((sSeed >> 8) & 0xFFFF) / 65535.0;
}

typedef struct Line {
    const char* name;
    double way, jitter, loss;      /* one way (ms), and more at most; the part of the messages lost */
    double stallEvery, stallMs;    /* now and then nothing at all for so long */
    int stallsWild;                /* any length up to stallMs times 4: presses may be missed then, waits still end */
} Line;

static const Line kLines[] = {
    {"good", 20, 4, 0, 0, 0, 0},
    {"far", 75, 20, 0.05, 0, 0, 0},
    {"stall 2 s", 75, 20, 0.05, 30000, 2000, 0},
    {"stall 4 s", 75, 20, 0.05, 30000, 4000, 0},
    {"stall any", 75, 20, 0.05, 30000, 4000, 1},
};

typedef struct Way {
    double last; /* the newest arrival: in order */
} Way;

static double sStallAt[64], sStallEnd[64];
static int sStalls;

/* when a message sent at t is there */
static double arrives(Way* w, const Line* l, double t) {
    double at = t, again = 200;
    int i, ok = 0;
    while (!ok) {
        ok = rnd(0, 1) >= l->loss;
        for (i = 0; i < sStalls; i++) {
            ok = ok && !(at >= sStallAt[i] && at < sStallEnd[i]);
        }
        if (!ok) {
            at += again; /* (sent again, waiting longer each time, a second at most) */
            again = again * 2 > 1000 ? 1000 : again * 2;
        }
    }
    at += l->way + rnd(0, l->jitter);
    w->last = MOST(w->last, at);
    return w->last;
}

typedef struct Out {
    double longest;        /* a wait of player 1's */
    int presses, missed;
    int hurried;           /* frames of an own turn at more than play speed */
    int racing;            /* frames in view over twice the speed */
    int curtain, curtains; /* frames behind it; times */
    double lagEnd;         /* how far behind at the end */
} Out;

/* one battle; part: the new rules */
static void battle(const Line* l, int part, int drop, Out* o) {
    double len[STEPS], press[STEPS], stepAt[STEPS], resAt[STEPS], beatAt = 0, passedHere[STEPS];
    int needs[STEPS], own[STEPS];
    Way down = {0}, up = {0};
    PortBattlePace pace = {0, 0, 0};
    int i, a = 0, f = 0, back = 0, was = 0;
    double t, inA = 0, inF = 0, since = -1, dropAt = -1, dropEnd = -1;
    double beats[8] = {0};
    int beatN = 0;
    sStalls = 0;
    if (l->stallEvery > 0) {
        for (t = rnd(3000, l->stallEvery); sStalls < 64 && t < 400000; t += l->stallEvery) {
            sStallAt[sStalls] = t;
            sStallEnd[sStalls++] = t + (l->stallsWild ? rnd(500, l->stallMs * 4) : l->stallMs);
        }
    }
    for (i = 0; i < STEPS; i++) {
        const int kind = (int)rnd(0, 3.99); /* 0 player 1's, 1 the other's own turn, 2 a foe at them, 3 a phase's */
        len[i] = kind == 3 ? 300 : rnd(1200, 3500);
        needs[i] = kind == 1 || kind == 2;
        own[i] = kind == 1;
        press[i] = len[i] * rnd(0.3, 0.8);
        stepAt[i] = resAt[i] = passedHere[i] = -1;
    }
    if (drop) {
        dropAt = rnd(8000, 30000); /* the link gone: player 1 plays their units, who are back once they caught up */
        dropEnd = dropAt + rnd(8000, 25000);
        sStallAt[0] = dropAt, sStallEnd[0] = dropEnd, sStalls = 1;
    }
    stepAt[0] = arrives(&down, l, 0);
    for (t = 0; t < 900000 && f < STEPS; t += FRAME) {
        const int away = drop && t > dropAt + 5000 && f + 2 < a && a < STEPS;
        /* player 1's game */
        if (a < STEPS) {
            const int theirs = needs[a] && !away;
            if (theirs && inA >= press[a] && resAt[a] < 0) {
                PortMissIn in;
                int why;
                since = since < 0 ? t : since;
                in.now = (unsigned long long)t + 1, in.since = (unsigned long long)since + 1;
                in.passedAt = 0;
                in.heard = MOST(in.since, (unsigned long long)beatAt);
                in.slack = (unsigned long long)(l->way * 8), in.part = part, in.duo = 0;
                why = portBattleMiss(&in);
                o->longest = MOST(o->longest, t - since);
                if (passedHere[a] >= 0 && passedHere[a] <= t) {
                    resAt[a] = t;
                } else if (why != PORT_MISS_NO) {
                    /* (a miss: of a press that had landed, or of one never made) */
                    o->missed += passedHere[a] >= 0;
                    resAt[a] = t;
                }
            } else {
                since = -1;
                inA += FRAME;
                if (inA >= len[a]) {
                    inA = 0;
                    if (++a < STEPS) {
                        stepAt[a] = arrives(&down, l, t);
                        if (away) {
                            needs[a] = own[a] = 0; /* (its word says who plays it) */
                        }
                    }
                }
            }
        }
        for (i = 0; i < beatN; i++) {
            if (beats[i] <= t) {
                beatAt = MOST(beatAt, beats[i]);
            }
        }
        /* the other game */
        if (stepAt[f] >= 0 && stepAt[f] <= t) {
            PortBattlePaceIn in = {0, 0, 0, 0};
            int speed, k;
            for (k = f; k + 1 < STEPS && stepAt[k + 1] >= 0 && stepAt[k + 1] <= t; k++) {
            }
            in.behind = k - f;
            back = in.behind == 0 ? 0 : back || away;
            in.back = back, in.own = own[f], in.over = a >= STEPS;
            if (part) {
                speed = portBattlePace(&pace, &in);
                o->hurried += in.own && speed > 1;
                o->racing += speed > PORT_PACE_IN_VIEW && pace.shade < PORT_PACE_CLOSING;
                o->curtain += pace.shade > 0;
                o->curtains += pace.shade > 0 && !was;
                was = pace.shade > 0;
            } else {
                speed = in.behind >= 1 || in.over ? 8 : 1;
                o->hurried += in.own && speed > 1;
                o->racing += speed > 2;
            }
            inF += FRAME * speed;
            if (needs[f] && passedHere[f] < 0 && inF >= press[f]) {
                passedHere[f] = arrives(&up, l, t);
                o->presses++;
            }
            if (inF >= len[f]) {
                inF = 0;
                f++;
                o->lagEnd = t;
            }
        }
        if (f < STEPS && (int)(t / FRAME) % 6 == 0) {
            beats[beatN % 8] = arrives(&up, l, t);
            beatN = beatN < 8 ? beatN + 1 : 8;
        }
        if (beatN == 8 && (int)(t / FRAME) % 6 == 0) {
            for (i = 0; i < 7; i++) {
                beats[i] = beats[i + 1];
            }
            beatN = 7;
        }
    }
    if (f < STEPS) {
        o->longest = 1e9; /* (never at its end) */
    }
}

static int sBad;
static void need(int ok, const char* what, const char* line) {
    if (!ok) {
        printf("FAIL %s: %s\n", line, what);
        sBad = 1;
    }
}

int main(void) {
    unsigned i, part, drop;
    int n;
    for (i = 0; i < sizeof(kLines) / sizeof(kLines[0]); i++) {
        for (drop = 0; drop < 2; drop++) {
            Out o[2] = {{0}};
            for (part = 0; part < 2; part++) {
                for (n = 0; n < 500; n++) {
                    sSeed = (unsigned)n * 7919u + i * 104729u + 1u;
                    battle(&kLines[i], (int)part, (int)drop, &o[part]);
                }
            }
            printf("%-9s%s: longest wait %.1f s (before %.1f); of %d presses %d called a miss (before %d of %d); own turn "
                   "hurried %.0f s (before %.0f); over 2x in view %.0f s (before %.0f); curtain %d times, %.0f s\n",
                   kLines[i].name, drop ? ", dropped" : "", o[1].longest / 1000, o[0].longest / 1000, o[1].presses,
                   o[1].missed, o[0].missed, o[0].presses, o[1].hurried / 60.0, o[0].hurried / 60.0, o[1].racing / 60.0,
                   o[0].racing / 60.0, o[1].curtains, o[1].curtain / 60.0);
            need(o[1].longest <= PORT_MISS_LIMIT_MS + 2 * FRAME, "a wait over the limit", kLines[i].name);
            need(o[1].hurried == 0, "an own turn hurried", kLines[i].name);
            need(o[1].racing == 0, "over twice the speed in view", kLines[i].name);
            need(kLines[i].stallsWild || drop || o[1].missed == 0, "a press that landed called a miss", kLines[i].name);
            need(drop || kLines[i].stallsWild || o[1].curtains == 0, "the curtain with no drop", kLines[i].name);
            need(!drop || o[1].curtains > 0, "no curtain after a drop", kLines[i].name);
        }
    }
    {
        /* (the rules' edges) */
        PortBattlePace s = {0, 0, 0};
        PortBattlePaceIn in = {2, 0, 0, 0};
        PortMissIn m = {20000, 12000, 0, 12000, 0, 1, 0};
        need(portBattlePace(&s, &in) == 1, "two steps behind hurried", "rules");
        in.behind = 3;
        need(portBattlePace(&s, &in) == 2, "three steps behind not caught up", "rules");
        in.behind = 1;
        need(portBattlePace(&s, &in) == 2, "stopped before it is there", "rules");
        in.behind = 0;
        need(portBattlePace(&s, &in) == 1, "hurried with nothing to catch up", "rules");
        in.behind = 5, in.back = 1;
        for (n = 1; n < PORT_PACE_CLOSING; n++) {
            need(portBattlePace(&s, &in) == 2, "races before the curtain is closed", "rules");
        }
        need(portBattlePace(&s, &in) == 8, "slow behind the closed curtain", "rules");
        in.own = 1;
        need(portBattlePace(&s, &in) == 1, "an own turn hurried", "rules");
        need(portBattleMiss(&m) == PORT_MISS_NO, "a miss at the limit", "rules");
        m.now++;
        need(portBattleMiss(&m) == PORT_MISS_DUE, "no miss past the limit", "rules");
    }
    printf(sBad ? "battle_pace: FAILED\n" : "battle_pace: ok\n");
    return sBad;
}
