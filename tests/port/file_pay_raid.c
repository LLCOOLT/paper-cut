/* file_pay_test.c: the raid's Star Piece of the week, by its own finish */
#ifndef PAY_RAID
#define PAY_RAID "../../port/src/aurora/raid_aurora.c"
#endif
#include PAY_RAID

void payRaidWin(int week) {
    memset(&sSt, 0, sizeof(sSt));
    sSt.active = 1;
    sSt.v2 = 1;
    sSt.week = week;
    sSt.players = 1;
    sSt.turns = 5;
    sSt.par = 5;
    finish(1);
}
