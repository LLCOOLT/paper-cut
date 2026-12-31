#ifndef PORT_DAYNIGHT_H
#define PORT_DAYNIGHT_H

/* Day and night (Graphics > Remaster and light > Day and night; port/settings/features/daynight.cpp,
 * port/src/aurora/daynight_aurora.c): the light of the game's outdoor field rooms follows a time of day.
 *
 *   daynight         0 Off (the default), 1 Real time (the computer's clock), 2 Cycle (a day every Day length)
 *   daynight_length  Cycle's day: 0 12 minutes, 1 24 minutes (the default), 2 48 minutes, 3 2 hours
 *   daynight_clock   Show the time: the hour drawn small under the status bar's right end in the field (1, the
 *                    default: on whenever Day and night is; port/src/aurora/daynight_clock_aurora.c)
 *   daynight_clock_form  Clock: 0 12-hour (the default), 1 24-hour (the on-screen time and Set the time's hours)
 *   daynight_freeze  Freeze time (Cycle): 1 the cycle's minute held at daynight_frozen_at (a night's sleep too)
 *   (Set the time, Cycle only: a choice of the 24 hours with no key of its own, moving daynight_shift, or the
 *   held minute while frozen)
 *
 * Draw-only: one full-screen pass over the 3D scene, under the HUD and the text (with Remaster's, before bloom), so
 * nothing the game reads changes: play, saves, replays and online are the same. Only the outdoor rooms of the field
 * (a list by map: Rogueport's streets, Petal Meadows, Petalburg, Boggly Woods, Glitzville's plaza, Keelhaul Key,
 * Poshley Heights, Fahr Outpost, Mario Bros.' house, Hooktail Castle's moat and rampart; in the halls and cells of
 * Hooktail Castle and the rooms with windows only the sky seen through them, the remake rooms' white window glass too;
 * the Great Tree, open to the sky between its trunks, whole, its lamps left lit; in Shhwonk Fortress's halls only the sun's shafts of light). The shafts of light (the map's
 * "hikari" planes) fade out and cool to the moon's at night wherever the room takes the look. Fahr Outpost's overcast
 * sky has no stars. Inside those rooms' houses, in the rooms with windows and in Poshley Sanctum a softer look of the
 * hour, and in battles the hour of the room they are fought from (GitHub #158). Never in menus, the sewers and caves,
 * the Glitz Pit's lit halls, the places that keep their own hour (Twilight Town and
 * its trail, Creepy Steeple, Riverside Station, the Excess Express, the Moon, the X-Naut Fortress, the Palace of
 * Shadow, the Pit of 100 Trials, the sea before Rogueport, the staff roll, Mario Bros.' house while the story has its
 * prologue or epilogue there: held, the on-screen time hidden there; time itself goes on), and never while the game's
 * own scripts colour the room (a scene's darkening or flash: the map's blend colours).
 * Noon is the game's own picture (the pass isn't drawn from about nine to four).
 *
 * $TTYD_DAYNIGHT_HOUR=<hours, 0-24> (tests): the clock at that hour, whatever the source; the setting
 * daynight_test_hour (0 none, else the hour x 4 + 1: 49 is noon, 77 is 19:00) does the same while a run goes. */

#ifdef __cplusplus
extern "C" {
#endif

/* Cycle's hour now, 0-24: the clock's share of the cycle's day plus daynight_shift
 * (port/src/common/daynight_sleep_pc.c) */
float portDayNightCycleHour(void);
/* (Aurora, each frame) the game paused or a menu up: Cycle's hour stands still until it goes on; Real time and Off
 * don't hold */
void portDayNightCycleHold(int held);
/* A night's sleep (an inn's bed, the locker room's bench, the train's bunk, Mario's top bunk): on Cycle the day moves
 * on eight of its hours; Real time and Off keep their hour. The event command: CALL(portEvtDayNightSleep),
 * in the dark. */
struct EventEntry;
void portDayNightSlept(void);
int portEvtDayNightSleep(struct EventEntry* event, int isFirstCall);
/* Set the time: Cycle's hour now made hour:00 (0-23), by daynight_shift */
void portDayNightSetCycleHour(int hour);

/* (Aurora) the hour the look takes now, 0-24 (Real time's clock, Cycle's, or a test's): the clock shows it */
float portDayNightHour(void);
/* (Aurora) the place's own time, for the log, where the story holds the room's hour (Twilight Town, the Moon...),
 * else NULL: no look drawn and no on-screen time there */
const char* portDayNightHeldHere(void);
/* (Aurora) the on-screen time's game-frame hook, added once the game runs (daynight_clock_aurora.c) */
void portDayNightClockInit(void);

/* the room's shafts of light for the hour, each frame (daynight_shafts_aurora.c): fade 0 the game's, 1 the night's;
 * dusk 1 at sunset (warm) */
void portDayNightShafts(float fade, float dusk);

/* dispdrv.c's scene passes (after Remaster's, before bloom) */
void portDayNightApply(void);
/* remaster_aurora.c's portScenePostReadsDepth: the pass reads the scene's depth this frame */
int portDayNightReadsDepth(void);
/* the sun's share a remake room's baked light keeps (the pale patches under its windows): 1 by day, with the look off
 * and in every other room; 0 at night in Hooktail Castle's window rooms and Shhwonk Fortress's shaft halls (elsewhere
 * the bake can hold the room's own light) */
float portDayNightBakeSun(void);
/* the Great Tree at another hour than the day's: its signs (a Heart Block's price) are drawn over the look, as names
 * and the HUD are (dispdrv.c portDispDefer) */
int portDayNightSignsOver(void);
/* how warm that sun is in the same rooms: 1 at sunset, 0 by day and with the look off */
float portDayNightBakeDusk(void);
/* a remake room's window glass (its sky material) in a room with windows: the colour it is multiplied by, and how
 * much (rgba[3]; 0 by day, with the look off and in every other kind of room) */
void portDayNightGlass(float rgba[4]);

/* the pass's numbers for this frame (daynight_aurora.c -> daynight.cpp) */
typedef struct PortDayNightParams {
    float light[3];   /* the sun's colour and strength, multiplied in */
    float shadow[3];  /* the dark parts' tint (luminance about 1) */
    float lift[3];    /* the sky's light into the darkest parts */
    float saturation; /* 1 the game's */
    float glow[3];    /* the low sun's colour at the horizon (dawn, dusk) */
    float glowAmount; /* 0 none */
    float sky[3];     /* the sky's colour (night) */
    float skyAmount;  /* 0 the game's sky */
    float haze;       /* far things toward the sky's colour, 0 none */
    float keep;       /* lit windows, lamps and fires kept bright, 0 none */
    float stars;      /* 0 none */
    float weight;     /* the whole look's share, 0 the game's picture */
    float focus;      /* how far the camera's target is (the game's units): the backdrop lies well beyond it */
    float nearShare;  /* 1 the whole picture (outdoors, the Great Tree), 0 only the far layer (the sky through a room's windows) */
    float panes;      /* 2 the sky is the blue between the trunks, at any depth (the Great Tree), 0 none */
    float (*models)[4]; /* (with panes 2) the drawn characters and things, never sky: x, y, z in the view, radius */
    int modelCount;
    float (*boxes)[4]; /* (with panes 2) the room's own blue things (a cell's bars), never sky: least and most corner */
    int boxCount;      /* (two rows of boxes each, in the world; the first's w 1: what is behind it too) */
    float eye[3];      /* the camera, in the world */
    float rot[9];     /* the 3D camera's view rotation (rows: world -> view) */
} PortDayNightParams;
#define PORT_DAYNIGHT_MODELS 128
#define PORT_DAYNIGHT_BOXES 64
/* animdrv.c, icondrv.c: a character or thing is drawn here in the 3D scene (world position of its middle, radius), so
 * the Great Tree's blue sky isn't looked for in it (Mario's overalls, a blue key) */
void portDayNightPose(int poseId, float (*matrix)[4], float scale);
void portDayNightThing(float x, float y, float z, float radius);
/* daynight.cpp: whether the device can draw it, and the draw */
int portDayNightAvailable(void);
void portDayNightDraw(const PortDayNightParams* params);

#ifdef __cplusplus
}
#endif

#endif
