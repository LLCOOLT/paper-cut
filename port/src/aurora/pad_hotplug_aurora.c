/* Controllers plugged in and pulled out (Aurora's AURORA_CONTROLLER_ADDED / _REMOVED, vi_aurora.c's handleEvents):
 * a line for each in the log, with the port SDL gave it, how many there are and what the game was doing (online
 * host or guest, a battle), so a report says what a hotplug met (a 0.7.0 player's game closed as a DualSense was
 * plugged in mid-session online: its log ended at Aurora's "Added controller"). */
#include <aurora/event.h>
#include <dolphin/pad.h>
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>
#include "port/statesync.h"

int portPadHotplugPortOf(SDL_JoystickID instance);

/* the port (0-3) the controller is in, -1 none */
int portPadHotplugPortOf(SDL_JoystickID instance) {
    SDL_Gamepad* pad = SDL_GetGamepadFromID(instance);
    u32 p;
    if (pad == NULL) {
        return -1;
    }
    for (p = 0; p < PAD_MAX_CONTROLLERS; p++) {
        const s32 index = PADGetIndexForPort(p);
        if (index >= 0 && PADGetSDLGamepadForIndex((u32)index) == pad) {
            return (int)p;
        }
    }
    return -1;
}

/* two controllers in one port (SDL's own pick and Aurora's saved ports once handed the same one to identical pads) */
static void checkPortClash(void) {
    int count = 0, i, j;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    for (i = 0; ids != NULL && i < count; i++) {
        const int a = SDL_GetGamepadPlayerIndexForID(ids[i]);
        for (j = i + 1; a >= 0 && j < count; j++) {
            if (SDL_GetGamepadPlayerIndexForID(ids[j]) == a) {
                printf("[pads] port clash: controllers %d and %d are both in port %d\n", (int)ids[i], (int)ids[j], a + 1);
            }
        }
    }
    SDL_free(ids);
}

static const char* playing(void) {
    if (!portStateSyncOn()) {
        return "one computer";
    }
    if (portStateSyncCoopHost()) {
        return "online, the host";
    }
    return portStateSyncCoopGuest() ? "online, a guest" : "online";
}

void portPadHotplugEvent(const AuroraEvent* event) {
    if (event->type == AURORA_CONTROLLER_ADDED) {
        const char* name = SDL_GetGamepadNameForID(event->controller);
        printf("[pads] controller added: '%s' (instance %d) in port %d, %u connected (%s)\n",
               name != NULL ? name : "?", (int)event->controller, portPadHotplugPortOf(event->controller) + 1,
               (unsigned)PADCount(), playing());
        checkPortClash();
        fflush(stdout);
    } else if (event->type == AURORA_CONTROLLER_REMOVED) {
        printf("[pads] controller removed: instance %d, %u connected (%s)\n", (int)event->controller,
               (unsigned)PADCount(), playing());
        checkPortClash();
        fflush(stdout);
    }
}

int portFlowsPadAttach(int n, const char* kind); /* port/settings/features/flows_devices.cpp: SDL virtual controllers */
void portFlowsPadDetach(int n);
int portFlowsPadSet(int n, const char* keys, int down);

/* the input script's "device N attach [KIND] | detach | press KEYS | release KEYS" (input_pc.c): a real controller
   device as SDL sees one (a virtual joystick, KIND's maker and product: ps is a DualSense's), so Aurora's own
   hotplug runs, as a player's plugging in does */
void portPadHotplugScript(const char* args) {
    char what[16] = "", rest[64] = "";
    int n = 0;
    if (sscanf(args, "%d %15s %63s", &n, what, rest) < 2) {
        printf("[pads] script: can't read 'device %s'\n", args);
    } else if (strcmp(what, "attach") == 0) {
        printf("[pads] script: device %d plugged in (%s): %s\n", n, rest[0] ? rest : "xbox",
               portFlowsPadAttach(n, rest[0] ? rest : NULL) ? "done" : "no virtual controller");
    } else if (strcmp(what, "detach") == 0) {
        portFlowsPadDetach(n);
        printf("[pads] script: device %d pulled out\n", n);
    } else if ((strcmp(what, "press") == 0 || strcmp(what, "release") == 0) && rest[0]) {
        if (!portFlowsPadSet(n, rest, what[0] == 'p')) {
            printf("[pads] script: device %d can't %s %s\n", n, what, rest);
        }
    } else {
        printf("[pads] script: can't read 'device %s'\n", args);
    }
    fflush(stdout);
}
