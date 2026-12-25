/* Archipelago: whose file is this? (port/include/port/ap_native.h, portApFileAsk; docs/ARCHIPELAGO.md, "One file,
 * one slot"): the question card over the field, for a file that doesn't say which slot it plays. "No" is where the
 * choice starts: a check sent to a room can't be taken back. */
#include "port/ap_native.h"
#include "port/ask_card.h"
#include "port/tr.h"
#include "port/ui_kit.h"

void portApFileAskClose(void) {
    portAskCardClose("ap-file");
}

int portApFileAsk(const char* slot, int played, void (*done)(int answer)) {
    PortAskCard card = {0};
    char name[96];
    card.id = "ap-file";
    card.title = "Archipelago";
    card.answers[0] = "No";
    card.answers[1] = "Yes, it is";
    card.count = 2;
    card.back = -1;
    card.first = 0;
    card.done = done;
    portTextForGame(slot, name, sizeof(name));
    return portAskCardOpen(
        &card, portUiGameFormat(played ? "This file has played Archipelago before. Is it the one for your slot %s? If "
                                         "it is, what it found is sent to the room and the slot's items come here."
                                       : "Is this the file for your Archipelago slot %s? If it is, what it found is "
                                         "sent to the room and the slot's items come here.",
                                name));
}
