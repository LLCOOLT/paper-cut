#ifndef PORT_LAUNCHER_CHOSEN_DISC_H
#define PORT_LAUNCHER_CHOSEN_DISC_H
/* The disc a page outside the game reads (HD textures' Prepare, the remake's icons and windows): the one the
 * launcher's Library has chosen while it shows (a disc given at start by RecompLauncher, or the first of the
 * Library, is chosen there before it was ever played, so last_disc.txt isn't written yet: #145), else the last
 * disc played (last_disc.txt). port/settings/launcher_ui.cpp. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 1 and its path in out when the launcher shows and has a disc of this build's version chosen that is there; else 0 */
int portLauncherChosenDisc(char* out, size_t size);

#ifdef __cplusplus
}

#include <string>

/* the disc to read: the launcher's chosen one (portLauncherChosenDisc), else last_disc.txt's (userDir: the user
 * folder), "" when there is neither */
std::string portChosenDiscPath(const std::string& userDir);
#endif

#endif
