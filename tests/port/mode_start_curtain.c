/* mode_start_test: the curtain call's own code. (The controllers' struct of the native tests has no extButton, which the
 * code clears after the battle's own buttons: any other of its fields does here) */
#include "port_hook.h"
#include <dolphin/pad.h>
#define extButton err
#include "../../port/src/aurora/curtain_call_aurora.c"
