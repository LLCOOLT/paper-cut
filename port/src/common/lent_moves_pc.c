/* The paper moves a mode lends Mario (port/include/port/lent_moves.h). */
#include "port/lent_moves.h"
#include "evt/evt_story.h"
#include "mario/mario_pouch.h"
#include <stdio.h>

static unsigned sLent[PORT_LENDERS];

static unsigned bitOf(int curse) {
    switch (curse) {
        case ITEM_PLANE_CURSE: return PORT_MOVE_PLANE;
        case ITEM_PAPER_CURSE: return PORT_MOVE_PAPER;
        case ITEM_TUBE_CURSE: return PORT_MOVE_TUBE;
        case ITEM_BOAT_CURSE: return PORT_MOVE_BOAT;
        case ITEM_ULTRA_BOOTS: return PORT_MOVE_SPRING;
        default: return 0;
    }
}

void portMovesLend(int lender, unsigned moves) {
    static const char* const kWho[PORT_LENDERS] = {"the Paper Tower", "the chapter", "the level"};
    if (lender < 0 || lender >= PORT_LENDERS || sLent[lender] == moves) {
        return;
    }
    sLent[lender] = moves;
    if (moves != 0 && pouchGetPtr() != NULL) {
        const int paper = (moves & PORT_MOVE_PAPER) && !pouchCheckItem(ITEM_PAPER_CURSE);
        const int tube = (moves & PORT_MOVE_TUBE) && !pouchCheckItem(ITEM_TUBE_CURSE);
        const int plane = (moves & PORT_MOVE_PLANE) && !pouchCheckItem(ITEM_PLANE_CURSE);
        const int boat = (moves & PORT_MOVE_BOAT) && !pouchCheckItem(ITEM_BOAT_CURSE);
        const int spring = (moves & PORT_MOVE_SPRING) && !pouchCheckItem(ITEM_ULTRA_BOOTS);
        if (paper || tube || plane || boat || spring) {
            printf("[moves] lent by %s:%s%s%s%s%s\n", kWho[lender], paper ? " paper" : "", tube ? " tube" : "",
                   plane ? " plane" : "", boat ? " boat" : "", spring ? " spring" : "");
            fflush(stdout);
        }
    }
}

int portMoveHas(int curse) {
    const unsigned bit = bitOf(curse);
    int i;
    for (i = 0; i < PORT_LENDERS; i++) {
        if (sLent[i] & bit) {
            return 1;
        }
    }
    return pouchCheckItem((u32)curse) > 0;
}

unsigned portMovesOfStory(int story) {
    /* (the chapters' starts, as the Stage kit has them: chapters_aurora.c's kKit) */
    return story >= STORY_STG6_00_START          ? PORT_MOVE_ALL
           : story >= STORY_STG5_00_LOGBOOK      ? PORT_MOVE_PLANE | PORT_MOVE_PAPER | PORT_MOVE_TUBE
           : story >= STORY_STG2_00_BOGGLY_WOODS ? PORT_MOVE_PLANE | PORT_MOVE_PAPER
           : story >= STORY_STG1_00_PETAL_MEADOWS ? PORT_MOVE_PLANE
                                                  : 0;
}
