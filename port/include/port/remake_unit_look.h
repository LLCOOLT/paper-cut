#ifndef PORT_REMAKE_UNIT_LOOK_H
#define PORT_REMAKE_UNIT_LOOK_H
/* A fighter's status looks on the remake's models (a linked copy, Remake characters on): each a look of its own that
 * adds to the others, where the GameCube mixes them all into one colour. Poison keeps the game's green; Charge has a
 * rainbow shine sliding over him; Dodgy a slow shimmer while he stands or is hurt by himself; a fighter of the players'
 * side whose turn is over keeps his colours, then is grey; a burn leaves a flat black shape for a second.
 * Drawing alone: battle_disp.c says what is true of the unit, nothing goes back to it. A fighter of the players' side
 * drawn by a GameCube-made model beside them (a linked partner, a brother's friend, a costume's hat) goes grey the same
 * way (port/unit_grey.h) and burns as long; his other looks, and an enemy's, stay the GameCube's. In the Shadow look
 * nobody goes grey: he is darkened as on the GameCube.
 * The looks themselves are ours (port/remake_unit_look_math.h; port/settings/hd/remake_3d_unitlook.inc).
 * Tests: $TTYD_REMAKE_UNITLOOK=0 as before; $TTYD_REMAKE_UNITLOOK_LOG=1 a line when a fighter's looks change. */
#ifdef __cplusplus
extern "C" {
#endif

enum {
    PORT_LOOK_SHINE = 1,  /* Charge */
    PORT_LOOK_GREY = 2,   /* his turn is over */
    PORT_LOOK_SOON = 4,   /* he may go grey in this fight: his grey pictures made ahead, one a frame */
    PORT_LOOK_BLACK = 8,  /* burnt, or a script's */
    PORT_LOOK_DODGY = 16,
    PORT_LOOK_POISON = 32
};

struct BattleUnit;
struct BattleUnitPart;
struct AnimationPose;

/* battle_disp.c, once a game frame: before the units, each unit, each of its parts */
void portRemakeUnitLookFrame(void);
void portRemakeUnitLookUnit(const struct BattleUnit* unit);
void portRemakeUnitLookPart(const struct BattleUnitPart* part);
/* around a part's own draw (not its after-images): color, the one colour the GameCube gives it, made the one its pose
 * is to have */
void portRemakeUnitLookBegin(const struct BattleUnitPart* part, unsigned char color[4]);
void portRemakeUnitLookEnd(void);

/* remake_3d_pc.c: the pose being drawn, its colour in tint: the looks for the remake's model of `file`, tint made its
 * colour without the mix; 0 and tint untouched: as before */
unsigned portRemakeUnitLookOf(const struct AnimationPose* pose, const char* file, const char* anim,
                              unsigned char tint[4]);
/* remake_3d_pc.c: the pose wears the Shadow look: never grey, darkened as on the GameCube */
int portRemakePoseInShadow(int poseId);
/* the part being drawn is a fighter's gone grey (the GameCube-made models' draws ask: port/unit_grey.h) */
int portRemakeUnitLookGrey(void);
/* a draw outside a battle: the last fight forgotten */
void portRemakeUnitLookField(void);

/* remake_3d.cpp: the next character draw's looks (PORT_LOOK_SHINE, _GREY, _SOON; 0 none) and the shine's clock, in
 * frames. Cleared after it */
void portRemake3dUnitLook(unsigned bits, float t);

#ifdef __cplusplus
}
#endif
#endif
