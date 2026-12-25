/* The remake's environment silences on its music (port/remake_snd_env.h), as the remake plays them, in our
 * own words:
 *
 * - Its game sound keeps "silences", each three ramps (music, ambience, sound effects) that move a set step a frame
 *   from where they are to a target over a fade in ms (60 frames a second; a fade of 0 is at once). Every frame on
 *   the field the music takes the quietest of the talk's, the cinema's and the house's music ramps and the pause's:
 *   on each music voice whose own data opts in to them (its option 12), the pause's alone on the rest, nothing on the
 *   special music slot's. Off the field (a fight, one starting) none of these apply.
 * - Talk: when a script stops Mario (the player's stop request: any stop but the two encounter stops, the map
 *   entry's (its priority, 800, the map link manager's entry stop) and two event-flag cases) the talk silence goes to
 *   the talk volumes over the talk fade; the stop's restart brings it back to 1 over the same fade.
 * - Cinema: the field's letterbox bars coming in take the cinema silence over the cinema fade (at once when the bars
 *   come at once), and their going brings it back the same way. A fight starting under the bars lets it go over
 *   half a second, and takes it again over half a second when the field is back and they are still up.
 * - House: Mario inside a house (its front faded away) takes the house silence over the in-and-out fade; out of it,
 *   back over the same.
 * - Pause: the pause menu and the partner wheel take the music to the menu volume at once; closing them brings it
 *   back over the menu's way-out fade. Both stop Mario as well ("Menu"), so the talk silence comes with them.
 * - Roll mode: the music slot goes to 0.7 over the roll's fade in, and back to 1 over its fade out.
 * - The other paper moves (paperStep): the plane and the boat dull the music slot a little, the plane turns the ambience
 *   down beside it, paper-thin brings its left and right together, a spring's charge turns it down in three steps; the
 *   roll dulls the ambience. A room come into rolled is narrowed too, one come into as a boat turned down. Neutral in a
 *   fight and in the Parlor's games; a lesson leaves what is heard as it is.
 * - Ambience and sounds (soundsStep): the ambience takes the lowest of the talk's, the cinema's and the house's ambience
 *   volumes, a sound whose row has option 12 the lowest of their sound volumes; the pause holds every sound but the
 *   menu's own where it is and brings it back over the menu's way-out fade; a house's own ambience and the street's
 *   change places as Mario goes in and out. The game's own ambience under the remake's sounds goes down as well.
 * - A fight's speech (its status bars away): the fight's talk volume over its talk fade.
 * All volumes and fades are the remake's named values in the player's own sound data, read on the device
 * (remake_sound_tables_pc.c); without them nothing here moves.
 *
 * How the game's moments map to the remake's: Mario stopped by a script is the game's key-off count (the scripts'
 * key off, as the remake's are its stop requests), the cinema is the game's own bars on screen (the 2D camera's
 * letterbox flag, which the door ways in and a scene's own switch keep off), save while a map's entry runs (from the map change until the entry
 * gives the keys back: the remake's entry stop); inside a house is the game's door-in sound flag (the remake's
 * house front out); the pause is the game's own menu up (or the port's partner wheel); the roll mode is the game's
 * tube mode; an encounter starting is the field battle's battle mode.
 *
 * Not here (open, not settled): the remake's scripts that keep the cinema silence off under the bars (which of the
 * game's scenes they are is not known); the talk silence's two event-flag
 * exclusions (the player's event flags 2 and 4: which of the game's moments they are is not known); a music voice
 * whose option 12 is unset in the data (inherited from elsewhere at run time) counts as not taking the silences;
 * the scripts' switch that keeps the talk silence off the music; a script's stop taken while
 * a map's entry still runs (the remake silences it, here it waits until the entry gives the keys back); the paper
 * modes' music control switched off by a script; the quick house fade (0 ms) of an instant house change but at a room's
 * entry. */
#include "port/remake_snd_env.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/bg_write.h"
#include "port/gameplus.h" /* (gPortPartnerWheelOpen) */
#include "port/music.h"    /* (portMusicLogOn) */
#include "port/remake_fight_music.h"

#include "driver/camdrv.h"
#include "driver/npcdrv.h"
#include "driver/seqdrv.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "pmario_sound.h"
#include "win/win_main.h"

#include "remake_sound_tables.h"

#include <stdio.h>

/* the remake's named values (port/remake_names.h keys): talk music, ambience, sounds, fade; cinema, house the same; the
   menu's music volume and its way back; the roll mode's fades in and out */
#define K_TALK_BGM "#h510e75617043b8b7"
#define K_TALK_AMB "#h58127d6173c59cd5"
#define K_TALK_SE "#h9160fcb1f3b45a33"
#define K_TALK_FADE "#hc6e453d1d36ee6b6"
#define K_CINEMA_BGM "#h4168f7d38f45e79e"
#define K_CINEMA_AMB "#h38bef7d38a5d06f4"
#define K_CINEMA_SE "#had6dc03d1a0de1a8"
#define K_CINEMA_FADE "#h81e8c75f30bd6cd7"
#define K_HOUSE_BGM "#h29d0ca6e4f7543ad"
#define K_HOUSE_AMB "#h0fb99a6e40a6ee67"
#define K_HOUSE_SE "#h0e993cfcb8c81201"
#define K_HOUSE_FADE "#hdad43bb16d6c7d58"
#define K_MENU_BGM "#h4060a6cdf61c648a"
#define K_MENU_FADE "#hacf97828ee3fd318"
#define K_ROLL_IN "#hf780f53dfdc93f8e"
#define K_ROLL_OUT "#h49d86e5634ad5a4f"
/* the field's sound out of a fight's way, and back */
#define K_FIGHT_IN "#h6026f9a4a19cd5e8"
#define K_FIGHT_OUT "#h101c06bea71362ed"

/* a fight's music while someone speaks */
#define K_FIGHT_TALK "#h5a1729dc5073178e"
#define K_FIGHT_TALK_FADE "#h76b702126dae2c47"
/* a bounty's fade */
#define K_FAST "#h731c6de339be99ea"
#define BOUNTY_VOLUME 0.5f /* (ours: the copy names none) */

#define FRAME_MS (1000.0f / 60.0f)
#define HOUSE_IN_MS 2000.f  /* (ours: a house's own ambience in and the street's out, going in; */
#define HOUSE_OUT_MS 1500.f /*  and going out) */
#define FIGHT_FADE 500.f /* (the cinema silence out of a fight's way, and back) */
#define ROLL_VOLUME 0.7f /* (the music slot's volume in the roll mode) */
/* Mario's other paper moves: the fade into the plane's and the boat's, and out; the paper-thin one's, the spring's charge's
   in and out; how far the plane, the boat (the music) and the roll (the ambience) are dulled */
#define K_PAPER_IN "#hf54a01d88579403e"
#define K_PAPER_OUT "#hbcf26736552b1201"
#define K_THIN_IN "#h0a5f87640db60c99"
#define K_THIN_OUT "#h240fe8033050e9ba"
#define K_SPRING_IN "#hb994d3acb9eac25b"
#define K_SPRING_OUT "#h32d3657fe15f0988"
#define K_PAPER_LOW "#hcc00a4d1567cedd6"
/* (ours, the copy names none: the ambience beside the plane, the music's narrowing, the spring's three steps) */
#define PLANE_AMBIENCE 0.75f
#define THIN_NARROW 0.45f
static const float kSpring[4] = {1.f, 0.92f, 0.84f, 0.75f};

typedef struct Ramp {
    float value, target, step;
} Ramp;

typedef struct Silent {
    Ramp bgm, amb, se;
} Silent;

static Silent sTalk = {{1, 1, 0}, {1, 1, 0}, {1, 1, 0}};
static Silent sCinema = {{1, 1, 0}, {1, 1, 0}, {1, 1, 0}};
static Silent sHouse = {{1, 1, 0}, {1, 1, 0}, {1, 1, 0}};
static Ramp sPause = {1, 1, 0};
static Ramp sSlot = {1, 1, 0}; /* (the music slot's volume) */
static Ramp sFight = {1, 1, 0}; /* (the room's music in a fight it goes on through: port/remake_fight_music.h) */
static Ramp sSpeech = {1, 1, 0}; /* (a fight's music under its speech) */
static Ramp sBounty = {1, 1, 0}; /* (portRemakeSndEnvBounty) */
static int sSpeechOn;
static int sTalkOn, sCinemaOn, sHouseOn, sPauseOn, sRollOn;

/* what the mixer reads (written by the game thread) */
static volatile float sOptGain = 1.f, sPauseGain = 1.f, sSlotGain = 1.f;
static volatile float sAmbGain = 1.f, sSeGain = 1.f, sWorldGain = 1.f, sKindGain[2] = {1.f, 1.f};
static volatile int sWorldHeld;
static volatile float sLowNow, sNarrowNow, sAmbLowNow, sPlaneNow = 1.f;
static Ramp sLow, sNarrow, sAmbLow;      /* (the paper moves': the music's low-pass and narrowing, the ambience's low-pass) */
static Ramp sPlane = {1, 1, 0};          /* (the ambience beside the plane) */
static Ramp sWorld = {1, 1, 0};                /* (the room's sounds held by a menu, coming back) */
static Ramp sKind[2] = {{1, 1, 0}, {1, 1, 0}}; /* (the ambience of a house's inside, the street's) */
static volatile float sFieldGain = 1.f, sFightGain = 1.f; /* (the room's music that goes on through a fight) */

static void rampStart(Ramp* r, float target, float fadeMs) {
    r->target = target;
    if (fadeMs <= 0.f) {
        r->value = target;
        r->step = 0.f;
    } else {
        r->step = (target - r->value) / (fadeMs / FRAME_MS);
    }
}

static void rampStep(Ramp* r) {
    if (r->step != 0.f) {
        r->value += r->step;
        if (r->step < 0.f ? r->value < r->target : r->value > r->target) {
            r->value = r->target;
            r->step = 0.f;
        }
    }
}

static void silentStart(Silent* s, float bgm, float amb, float se, float fadeMs) {
    rampStart(&s->bgm, bgm, fadeMs);
    rampStart(&s->amb, amb, fadeMs);
    rampStart(&s->se, se, fadeMs);
}

static void silentStep(Silent* s) {
    rampStep(&s->bgm);
    rampStep(&s->amb);
    rampStep(&s->se);
}

static float minf(float a, float b) {
    return a < b ? a : b;
}

/* (tests: tools/port/audio_oracle.py's env check) a frame's moments, logged once at its end with the music's gains
   once all their ramps are through (over the longest of their fades) */
static char sMoment[96];
static float sMomentFade;

static void logMoment(const char* what, float fadeMs) {
    const size_t n = strlen(sMoment);
    snprintf(sMoment + n, sizeof(sMoment) - n, "%s%s", n > 0 ? " + " : "", what);
    if (fadeMs > sMomentFade) {
        sMomentFade = fadeMs;
    }
}

static void logFlush(void) {
    if (sMoment[0] != '\0' && portMusicLogOn()) {
        const float opt = minf(minf(minf(sTalk.bgm.target, sCinema.bgm.target), sHouse.bgm.target), sPause.target);
        printf("[music log] frame %u: env %s: opt %.3f pause %.3f slot %.3f over %.0f ms\n", portMusicLogFrame(),
               sMoment, (double)opt, (double)sPause.target, (double)sSlot.target, (double)sMomentFade);
        printf("[music log] frame %u: env sounds: ambience %.3f, with the option %.3f\n", portMusicLogFrame(),
               (double)minf(minf(sTalk.amb.target, sCinema.amb.target), sHouse.amb.target),
               (double)minf(minf(sTalk.se.target, sCinema.se.target), sHouse.se.target));
        portLogFlushSoon();
    }
    sMoment[0] = '\0';
    sMomentFade = 0.f;
}

/* the bars are up, and whether they came (or went) at once this frame: 2 a quick change */
static int barsNow(void) {
    static int sWas;
    const CameraEntry* camera = camGetPtr(CAMERA_2D);
    const int up = camera != NULL && (camera->flags & CAM_FLAG_LETTER_BOX) != 0;
    int quick = 0;
    if (up != sWas) {
        quick = (camera != NULL && (camera->flags & CAM_FLAG_LETTER_BOX_SNAP) != 0) ||
                (up ? camera->letterBoxTop >= 0x31 : camera == NULL || camera->letterBoxAlpha <= 0);
    }
    sWas = up;
    return up | (quick ? 2 : 0);
}

static int sEntry = 1; /* (a map's entry still running: its key-off is no talk) */
static int sArrive;    /* (the same through a door only: not as the field comes back from a fight) */

void portRemakeSndEnvFight(float volume, float fadeMs) {
    rampStart(&sFight, volume, fadeMs);
    if (portMusicLogOn()) {
        printf("[music log] frame %u: the room's music in a fight: to %.3f over %.0f ms\n", portMusicLogFrame(),
               (double)volume, (double)fadeMs);
        portLogFlushSoon();
    }
}

/* tests: TTYD_REMAKE_SCENE_SOUNDS=0 talks, scenes, houses and menus move the music alone */
static int scenesOn(void) {
    static int s = -1;
    if (s < 0) {
        const char* e = getenv("TTYD_REMAKE_SCENE_SOUNDS");
        s = e == NULL || e[0] != '0';
    }
    return s;
}

/* the ambience and the sounds in it (sounds: remake_sfx_pc.c plays them by these) */
static void soundsStep(int field, int pause, int house, int quick) {
    static int sWasPause, sWasHouse, sBeenIn;
    const int seq = seqGetSeq();
    if (!scenesOn()) {
        return;
    }
    if (pause != sWasPause) {
        sWasPause = pause;
        rampStart(&sWorld, pause ? 0.f : 1.f, pause ? 0.f : rsDefineKey(K_MENU_FADE, 0.f));
        if (portMusicLogOn()) {
            printf("[music log] frame %u: the room's sounds %s\n", portMusicLogFrame(),
                   pause ? "wait under a menu" : "come back");
            portLogFlushSoon();
        }
    }
    /* (which of a room's ambience is a house's inside is only told apart once Mario has been in one there) */
    if (seq == SEQ_MAP_CHANGE) {
        sBeenIn = sWasHouse = 0;
        rampStart(&sKind[0], 1.f, 0.f);
        rampStart(&sKind[1], 1.f, 0.f);
    } else if (field && house != sWasHouse) {
        const float ms = quick ? 0.f : house ? HOUSE_IN_MS : HOUSE_OUT_MS;
        if (house && !sBeenIn) {
            rampStart(&sKind[0], 0.f, 0.f);
        }
        sWasHouse = house;
        sBeenIn = 1;
        rampStart(&sKind[0], house ? 1.f : 0.f, ms);
        rampStart(&sKind[1], house ? 0.f : 1.f, ms);
    }
    rampStep(&sWorld);
    rampStep(&sKind[0]);
    rampStep(&sKind[1]);
    /* (a fight, one starting: these have let go, over their fade) */
    sAmbGain = minf(minf(sTalk.amb.value, sCinema.amb.value), sHouse.amb.value);
    sSeGain = minf(minf(sTalk.se.value, sCinema.se.value), sHouse.se.value);
    sWorldGain = sWorld.value;
    sWorldHeld = pause;
    sKindGain[0] = sKind[0].value;
    sKindGain[1] = sKind[1].value;
}

float portRemakeSndEnvAmbGain(void) {
    return sAmbGain * sPlaneNow;
}

float portRemakeSndEnvSeGain(void) {
    return sSeGain;
}

float portRemakeSndEnvHeldGain(int* held) {
    *held = sWorldHeld;
    return sWorldGain;
}

float portRemakeSndEnvHouseGain(int outside) {
    return sKindGain[outside != 0];
}

/* ---- Mario's paper moves ----
   Tests: TTYD_REMAKE_PAPER_SOUNDS=0 the roll's turning down alone. */
static int paperOn(void) {
    static int s = -1;
    if (s < 0) {
        const char* e = getenv("TTYD_REMAKE_PAPER_SOUNDS");
        s = e == NULL || e[0] != '0';
    }
    return s;
}

static int sSpring;   /* the spring's charge heard, 0-3 */
static int sBoatIn;   /* a room come into as a boat */

/* the music slot's volume the moves ask for but the roll, and the fade there */
static float slotWant(float* ms) {
    static int sWasSpring, sWasBoat;
    *ms = sSpring > 0 || sWasSpring > 0 ? rsDefineKey(sSpring > 0 ? K_SPRING_IN : K_SPRING_OUT, 0.f)
          : sBoatIn || sWasBoat         ? rsDefineKey(K_PAPER_OUT, 0.f)
                                        : -1.f;
    sWasSpring = sSpring;
    sWasBoat = sBoatIn;
    return sSpring > 0 ? kSpring[sSpring] : sBoatIn ? ROLL_VOLUME : 1.f;
}

static void rampTo(Ramp* r, float target, float ms, const char* what) {
    if (r->target == target) {
        return;
    }
    rampStart(r, target, ms);
    if (portMusicLogOn()) {
        printf("[music log] frame %u: paper move: %s to %.3f over %.0f ms\n", portMusicLogFrame(), what, (double)target,
               (double)ms);
        portLogFlushSoon();
    }
}

static void paperStep(const MarioWork* mp, int field, int fight, int wasFight, int roll) {
    static int sRollIn; /* (a room come into rolled up) */
    const int parlor = strncmp(gp->currentMapName, "yuu", 3) == 0;
    const float low = rsDefineKey(K_PAPER_LOW, 0.f);
    const float in = rsDefineKey(K_PAPER_IN, 0.f), out = rsDefineKey(K_PAPER_OUT, 0.f);
    const float away = portMusicBattleFieldGoesOn() ? FIGHT_FADE : 0.f, back = rsDefineKey(K_FIGHT_OUT, 0.f);
    int plane, boat, thin, spring = 0, motion;
    if (!paperOn() || mp == NULL) {
        return;
    }
    /* (a lesson, a menu: what is heard stays. The Parlor's games have moves of their own) */
    if (!field || parlor || marioStGetSystemLevel() == 0) {
        const int may = field && !parlor;
        motion = may ? mp->currMotionId : MARIO_MOTION_STAY;
        plane = motion == MARIO_MOTION_PLANE;
        boat = motion == MARIO_MOTION_SHIP;
        thin = may && !plane && !boat && !roll && (mp->flags & MARIO_FLAG_PAPER_MODE) != 0;
        if (motion == MARIO_MOTION_JABARA && mp->motJabara != NULL) {
            const u32 f = *(const u32*)mp->motJabara; /* (mot_jabara.c's flags: how far it is charged) */
            spring = f & 0x40000 ? 3 : f & 0x20000 ? 2 : f & 0x10000 ? 1 : 0;
        }
        sBoatIn = boat && (sBoatIn || sArrive);
        sRollIn = roll && may && (sRollIn || sArrive);
        sSpring = spring;
        rampTo(&sLow, plane || boat ? low : 0.f, fight ? away : wasFight ? back : plane || boat ? in : out,
               "the music's low-pass");
        rampTo(&sPlane, plane ? PLANE_AMBIENCE : 1.f, fight ? away : wasFight ? back : plane ? in : out,
               "the ambience");
        rampTo(&sNarrow, thin || sRollIn ? THIN_NARROW : 0.f,
               fight                ? away
               : wasFight           ? back
               : (thin || sRollIn) ? rsDefineKey(K_THIN_IN, 0.f)
                                    : rsDefineKey(K_THIN_OUT, 0.f),
               "the music's narrowing");
        rampTo(&sAmbLow, roll && may ? low : 0.f,
               fight ? away : wasFight ? back : rsDefineKey(roll ? K_ROLL_IN : K_ROLL_OUT, 0.f),
               "the ambience's low-pass");
    }
    rampStep(&sLow);
    rampStep(&sPlane);
    rampStep(&sNarrow);
    rampStep(&sAmbLow);
    sPlaneNow = sPlane.value;
    sLowNow = sLow.value;
    sNarrowNow = sNarrow.value;
    sAmbLowNow = sAmbLow.value;
}

void portRemakeSndEnvPaper(float* low, float* narrow) {
    *low = sLowNow;
    *narrow = sNarrowNow;
}

float portRemakeSndEnvAmbLow(void) {
    return sAmbLowNow;
}

void portRemakeSndEnvBounty(int on) {
    rampStart(&sBounty, on ? BOUNTY_VOLUME : 1.f, rsDefineKey(K_FAST, 500.f /* ours */));
}

int portRemakeSndEnvFightDone(void) {
    return sFight.value == 1.f && sFight.target == 1.f;
}

void portRemakeSndEnvFrame(void) {
    const int seq = seqGetSeq();
    const MarioWork* mp = marioGetPtr();
    const FieldBattleData* fb = (seq == SEQ_GAME || seq == SEQ_MAP_CHANGE) ? fbatGetPointer() : NULL;
    const int field = (seq == SEQ_GAME || seq == SEQ_MAP_CHANGE) && (fb == NULL || fb->mode != 5);
    const int fight = seq == SEQ_BATTLE || (fb != NULL && fb->mode == 5);
    int talk, cinema, house, pause, roll, bars;
    static int sWasFight;
    const int wasFight = sWasFight;
    portFightMusicFrame();
    rampStep(&sFight);
    sFightGain = sFight.value;
    if (!rsTablesReady() || rsDefineKey(K_TALK_BGM, -1.f) < 0.f) {
        sOptGain = sPauseGain = sSlotGain = sFieldGain = sAmbGain = sSeGain = sWorldGain = 1.f;
        sKindGain[0] = sKindGain[1] = 1.f;
        sWorldHeld = 0;
        sLowNow = sNarrowNow = sAmbLowNow = 0.f;
        sPlaneNow = 1.f;
        return; /* (no remake values: nothing moves) */
    }
    /* (a map's entry: from the map change until the entry gives Mario back his keys; the remake's entry stop has the
       priority its talk silence leaves out) */
    if (seq == SEQ_MAP_CHANGE || seq != SEQ_GAME) {
        sEntry = 1;
    } else if (mp != NULL && mp->keyOffCount == 0) {
        sEntry = 0;
    }
    sArrive = seq == SEQ_MAP_CHANGE || (sArrive && sEntry && seq == SEQ_GAME);
    /* (a map change resets them at once, as the remake's GogoS::Reset does on leaving a map: the talk's and the
       house's back to 1 with no fade; a house is silenced again on the way in if Mario is still inside) */
    const int reset = seq == SEQ_MAP_CHANGE;
    house = field && !reset && (psndGetFlag() & PSND_FLAG_MUTE_DOOR_SFX) != 0;
    pause = field && seq == SEQ_GAME && (winCheck() || gPortPartnerWheelOpen || gPortPartnerWheelShutting);
    /* (the pause menu and the partner wheel stop Mario too) */
    talk = (field && seq == SEQ_GAME && !sEntry && mp != NULL && mp->keyOffCount > 0) || pause;
    roll = mp != NULL && (mp->flags & MARIO_FLAG_TUBE_MODE) != 0 && !fight; /* (neutral in a fight) */
    if (talk != sTalkOn) {
        const float fade = reset ? 0.f : fight ? FIGHT_FADE : rsDefineKey(K_TALK_FADE, 0.f);
        sTalkOn = talk;
        if (talk) {
            silentStart(&sTalk, rsDefineKey(K_TALK_BGM, 1.f), rsDefineKey(K_TALK_AMB, 1.f),
                        rsDefineKey(K_TALK_SE, 1.f), fade);
        } else {
            silentStart(&sTalk, 1.f, 1.f, 1.f, fade);
        }
        logMoment(talk ? "talk in" : reset ? "talk reset" : "talk out", fade);
    }
    bars = barsNow();
    cinema = (bars & 1) && !fight && (seq == SEQ_GAME || seq == SEQ_MAP_CHANGE);
    if (cinema != sCinemaOn) {
        const float fade = fight || sWasFight ? FIGHT_FADE
                           : (bars & 2)       ? 0.f
                                              : rsDefineKey(K_CINEMA_FADE, 0.f);
        sCinemaOn = cinema;
        if (cinema) {
            silentStart(&sCinema, rsDefineKey(K_CINEMA_BGM, 1.f), rsDefineKey(K_CINEMA_AMB, 1.f),
                        rsDefineKey(K_CINEMA_SE, 1.f), fade);
        } else {
            silentStart(&sCinema, 1.f, 1.f, 1.f, fade);
        }
        logMoment(cinema ? sWasFight ? "cinema back" : "cinema in" : fight ? "cinema let go" : "cinema out", fade);
    }
    sWasFight = fight;
    if (house != sHouseOn) {
        /* (come into the room already inside: at once) */
        const float fade = reset || (house && sArrive && scenesOn()) ? 0.f : fight ? FIGHT_FADE : rsDefineKey(K_HOUSE_FADE, 0.f);
        sHouseOn = house;
        if (house) {
            silentStart(&sHouse, rsDefineKey(K_HOUSE_BGM, 1.f), rsDefineKey(K_HOUSE_AMB, 1.f),
                        rsDefineKey(K_HOUSE_SE, 1.f), fade);
        } else {
            silentStart(&sHouse, 1.f, 1.f, 1.f, fade);
        }
        logMoment(house ? "house in" : reset ? "house reset" : "house out", fade);
    }
    {
        const int speech = fight && portFightSpeech();
        if (speech != sSpeechOn) {
            const float fade = fight ? rsDefineKey(K_FIGHT_TALK_FADE, 0.f) : 0.f;
            sSpeechOn = speech;
            rampStart(&sSpeech, speech ? rsDefineKey(K_FIGHT_TALK, 1.f) : 1.f, fade);
            if (portMusicLogOn()) {
                printf("[music log] frame %u: a fight's speech %s: its music to %.3f over %.0f ms\n", portMusicLogFrame(),
                       speech ? "in" : "out", (double)sSpeech.target, (double)fade);
                portLogFlushSoon();
            }
        }
    }
    if (pause != sPauseOn) {
        /* (a trip asked in the menu, the Journal's map: the room changes with the menu up, a way the remake hasn't,
           and the place's music heard on the map can play on into its room. The menu's own way back there too: at
           once, that music jumped up in the middle of a bar) */
        const float fade = pause ? 0.f : rsDefineKey(K_MENU_FADE, 0.f);
        sPauseOn = pause;
        rampStart(&sPause, pause ? rsDefineKey(K_MENU_BGM, 1.f) : 1.f, fade);
        logMoment(pause ? "menu in" : "menu out", fade);
    }
    if (roll != sRollOn) {
        /* (a fight: at once for its own theme, over a while for a room's music that goes on; back after it) */
        const float fade = fight    ? portMusicBattleFieldGoesOn() ? rsDefineKey(K_FIGHT_IN, 0.f) : 0.f
                           : wasFight ? rsDefineKey(K_FIGHT_OUT, 0.f)
                                      : rsDefineKey(roll ? K_ROLL_IN : K_ROLL_OUT, 0.f);
        sRollOn = roll;
        rampStart(&sSlot, roll ? ROLL_VOLUME : 1.f, fade);
        logMoment(roll ? "roll in" : "roll out", fade);
    }
    paperStep(mp, field, fight, wasFight, roll);
    if (paperOn() && !roll) {
        float ms;
        const float want = slotWant(&ms);
        if (ms >= 0.f && want != sSlot.target) {
            const float fade = fight ? portMusicBattleFieldGoesOn() ? FIGHT_FADE : 0.f : ms;
            rampStart(&sSlot, want, fade);
            logMoment("paper move", fade);
        }
    }
    logFlush();
    silentStep(&sTalk);
    silentStep(&sCinema);
    silentStep(&sHouse);
    soundsStep(field, pause, house, sArrive);
    rampStep(&sPause);
    rampStep(&sSlot);
    rampStep(&sSpeech);
    rampStep(&sBounty);
    if (field) {
        sOptGain = minf(minf(minf(minf(sTalk.bgm.value, sCinema.bgm.value), sHouse.bgm.value), sPause.value),
                        sBounty.value);
        sPauseGain = sPause.value;
    } else {
        sOptGain = fight ? minf(sCinema.bgm.value, sSpeech.value) : 1.f; /* (the cinema's way back runs on into the fight) */
        sPauseGain = 1.f;
    }
    sSlotGain = sSlot.value;
    sFieldGain = minf(minf(minf(minf(sTalk.bgm.value, sCinema.bgm.value), sHouse.bgm.value), sPause.value),
                      minf(sSpeech.value, sBounty.value));
}

float portRemakeSndEnvFieldGain(unsigned flags) {
    float g = sFightGain;
    if (flags & 1u) {
        g *= sFieldGain;
    }
    if (flags & 4u) {
        g *= sSlotGain;
    }
    return g;
}

float portRemakeSndEnvMusicGain(unsigned flags) {
    float g = 1.f;
    if (flags & 1u) {
        g = sOptGain;
    } else if (flags & 2u) {
        g = sPauseGain;
    }
    if (flags & 4u) {
        g *= sSlotGain;
    }
    return g;
}
