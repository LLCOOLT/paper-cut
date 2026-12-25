/* The file select (src/sequence/seq_load.c), whole, with its own steps callable: what it does when a file is chosen. */
#include "src/sequence/seq_load.c"

void sc_load_new(int slot) { /* (its states 0x22-0x23: the name entered) */
    wp->slot = slot;
    strcpy((char*)gp->playerName, "Mario");
    gp->lastSlot = slot;
    loadNewGameSetup();
    gp->saveSlot = slot;
}

void sc_load_continue(int slot) { /* (its state 0x1d: a file chosen) */
    wp->slot = slot;
    continueGame();
}
