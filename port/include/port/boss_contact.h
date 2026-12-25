#pragma once
/* Where the other games' bosses are touched, read from what is drawn (spm_bosses_aurora.c, ss_bosses_aurora.c,
 * pm64_bosses_aurora.c; Aurora only).
 *
 * TTYD puts a foe's hit spot (BattleUnitKindPart hitBaseOffset) at the front of its body, near its top (a Goomba's
 * 15 ahead and 25 of 30 up, Bowser's 34 and 62 of 80, Magnus's 37 and 103): a jump comes down onto that spot, a
 * hammer swings from 35 in front of it, a partner runs up to it. These bosses had theirs in the middle of their box,
 * so everyone jumped down through the head and hammered from between the feet. And a foe's shadow is its
 * shadowSize as a radius (TTYD's: about two thirds of what's drawn wide, Mario's 20 of 30), never its width.
 *
 * The outline: the drawn shapes of its parts in its stand, each as the upper line of its vertices. */

struct BattleUnit;
struct BattleUnitPart;
struct BattleWeapon;

#define CONTACT_POINTS 2048

typedef struct PortBossOutline {
    int n;
    float p[CONTACT_POINTS][2];   /* ahead of its unit (toward its foes), over its feet */
    short shape[CONTACT_POINTS];  /* the shape each is of (its part's and its own) */
    float front, back, top;       /* its reach ahead and behind, its height */
    float low;                    /* its reach ahead near the floor (what a hammer meets) */
    float hitX, hitY;             /* the spot: ahead, over its feet */
    int byHand;                   /* its spot set by hand (portBossOutlineByHand) */
} PortBossOutline;

/* the outline of the parts (their numbers, ended by 0) as last drawn, and its hit spot; 0: nothing read (their places
 * are marked read, so a second read needs a draw between) */
int portBossOutlineRead(const struct BattleUnit* u, const int* parts, PortBossOutline* out);
/* the same for one that is only a box (a sprite) */
void portBossOutlineBox(float width, float bottom, float top, PortBossOutline* out);
/* the outline's top at `ahead` (the highest of its shapes there), -1 none */
float portBossOutlineTop(const PortBossOutline* o, float ahead);
/* its spot by hand, where its vertices aren't what's seen (one big picture with empty corners, tentacles all over the
 * stage), and half its body's width (0: as read) */
void portBossOutlineByHand(PortBossOutline* o, float x, float y, float halfWidth);
/* a shadow's size (its radius) for a body drawn this wide */
int portBossShadowSize(float width);
/* touched there from here on: its part's spot and shadow (and its kind's), where the partners that walk up to it stop */
void portBossContactSet(struct BattleUnit* u, struct BattleUnitPart* part, const PortBossOutline* o);

/* tests ($TTYD_BOSS_CONTACT=1, or "shots": a contact_NN_kK picture of each too): each hit a boss takes logged, "[contact] <boss>: <jump|hammer|other> by kind K ...:
 * OK | THROUGH | SHORT", where the attacker stands against the outline, and each boss's shadow against its width */
int portBossContactOn(void);
void portBossContactHit(const char* boss, const PortBossOutline* o, const struct BattleUnit* attacker,
                        const struct BattleUnit* target, const struct BattleUnitPart* part,
                        const struct BattleWeapon* weapon);
void portBossContactShadow(const char* boss, const struct BattleUnitPart* part, float width);
