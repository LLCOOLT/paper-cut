/* The input script's "device N ..." (port/src/aurora/pad_hotplug_aurora.c): no controller devices headless */
#include <stdio.h>

void portPadHotplugScript(const char* args) {
    printf("[pads] script: 'device %s' needs the Aurora build (no controller devices headless)\n", args);
    fflush(stdout);
}
