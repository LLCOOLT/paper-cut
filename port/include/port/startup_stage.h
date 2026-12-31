#ifndef PORT_STARTUP_STAGE_H
#define PORT_STARTUP_STAGE_H
/* Timing of each step before the launcher shows and before the first game frame (port/src/aurora/startup_stage_aurora.c).
 * Each call logs "[startup] <what>: +<ms since the last stage> ms, <ms since start> ms in" to the output and to the
 * report's log.txt, so a player's "black screen at start" report says which step took the time. */
#ifdef __cplusplus
extern "C" {
#endif

void portStartupStage(const char* what);
/* the stage that begins now (PORT_START_*, port/include/port/boot_fail.h): what a start that takes long is said to be at */
void portStartupNext(int stage);
/* a step inside one (the launcher's own) that took ms: "[startup] <what>: <ms> ms" */
void portStartupNote(const char* what, unsigned long long ms);

#ifdef __cplusplus
}
#endif
#endif
