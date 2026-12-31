/* file_pay_test.c: the Paper Tower's Shine Sprite, by its own endClimb, and its Star Pieces, by its own
 * evt_tower_battle_end */
#ifndef PAY_TOWER
#define PAY_TOWER "../../port/src/aurora/paper_tower_aurora.c"
#endif
#include PAY_TOWER

/* a whole climb */
void payTowerClimb(void) {
    sActive = 1;
    sV2 = 1;
    sFromAct = 1;
    sHelped = 0;
    sSeed = 7;
    sFloor = PORT_TOWER_FLOORS;
    endClimb(1, 0);
    sActive = 0;
}

/* a climb that ended on that floor */
void payTowerFell(int floor) {
    sActive = 1;
    sV2 = 1;
    sFromAct = 1;
    sHelped = 0;
    sSeed = 7;
    sFloor = floor;
    endClimb(0, 0);
    sActive = 0;
}

/* an act's curtain call won, its cue not met */
void payTowerAct(int act) {
    static EventEntry event;
    static s32 args[4];
    event.args = args;
    sActive = 1;
    sV2 = 1;
    sFromAct = 1;
    sHelped = 0;
    sSeed = 7;
    sFloor = act * 5;
    sPlan[sFloor].act = (unsigned char)act;
    sPlan[sFloor].cue = PORT_TOWER_CUE_NO_ITEMS;
    sCueItems = 1;
    evt_tower_battle_end(&event, TRUE);
    sActive = 0;
}

/* the program started again: nothing of the last run in memory */
void payTowerStart(void) {
    sSeedsRead = 0;
    sGiven = sOwed = sGivenNow = 0;
    sOwedMark = 0;
    sSeedCount = 0;
    sBestRead = sBestFloor = 0;
    sBestMs = 0;
}

void payTowerFrame(void) {
    portTowerFrame();
}
