/* minigame_speed_test.c: Peach's dance, by the room's own script (rels/aji/src/aji_17.c) */
#include "../../rels/aji/src/aji_17.c"

/* the script from its top, step by step as it stands, its own marks called as they come: at each step that the test asks
 * about (a prompt, the waltz's end, the retry's jump back), seen(which) */
void danceWalk(void (*seen)(int which)) {
    static EventEntry event;
    static EvtWord args[16];
    const EvtWord* p = peach_evt_dance;
    while ((int)(*p & 0xFFFF) != OPCODE_END_SCRIPT) {
        const int opcode = (int)(*p & 0xFFFF), count = (int)(*p >> 16);
        const EvtWord* arg = p + 1;
        if (opcode == OPCODE_USER_FUNC && (arg[0] == (EvtWord)port_dance_cue || arg[0] == (EvtWord)port_dance_over)) {
            int i;
            for (i = 1; i < count; i++) {
                args[i - 1] = arg[i];
            }
            event.args = args;
            (void)((s32 (*)(EventEntry*, BOOL))arg[0])(&event, TRUE);
        } else if (opcode == OPCODE_RUN_CHILD_EVENT && arg[0] == (EvtWord)dance_btn_disp) {
            seen('p');
        } else if (opcode == OPCODE_USER_FUNC && arg[0] == (EvtWord)evt_snd_bgmoff &&
                   arg[1] == (EvtWord)(PSND_FADE_OUT | PSND_CH(1))) { /* (the waltz's) */
            seen('e');
        } else if (opcode == OPCODE_GOTO && arg[0] == 100) {
            seen('r');
        }
        p += count + 1;
    }
}
