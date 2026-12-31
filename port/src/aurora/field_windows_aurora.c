/* The one table of the port's windows that hold the field (port/include/port/field_windows.h). */
#include "port/field_windows.h"
#include <stddef.h>

/* source: the file that takes the lock and keeps who has it (the lint's) */
static const struct {
    const char* source;
    int (*holds)(void);
} kWindows[] = {
    {"ask_card_aurora.c", portAskCardHolds},
    {"notes_aurora.c", portNotesHolds},
    {"story_recap_aurora.c", portStoryRecapHolds},
    {"results_aurora.c", portResultsHolds},
    {"pou_aurora.c", portPouHolds},
    {"curtain_call_aurora.c", portCurtainCardHolds},
    {"cards_aurora.c", portCardsHolds},
    {"quiz_aurora.c", portQuizHolds},
    {"quiz_show_aurora.c", portQuizShowHolds},
    {"whats_new_aurora.c", portWhatsNewHolds},
    {"online_end_pc.c", portOnlineEndHolds},
    {"online_status_pc.c", portOnlineJoinHolds},
    {"map_edits_pc.c", portMapEditsHolds},
};

int portFieldWindowHolds(void) {
    size_t i;
    for (i = 0; i < sizeof(kWindows) / sizeof(kWindows[0]); i++) {
        if (kWindows[i].holds()) {
            return 1;
        }
    }
    return 0;
}
