/* file_pay_test.c: the Glitz Pit career's savings and prizes, by its own giveBack */
#ifndef PAY_CAREER
#define PAY_CAREER "../../port/src/aurora/glitz_career_aurora.c"
#endif
#include PAY_CAREER

/* a career left with that much saved and the belt's badge won */
void payCareerLeave(int coins) {
    sCareer.savings += coins;
    sCareer.prizes |= PRIZE_BELT;
    sFilePouch = *pouchGetPtr();
    sFileLent = 1;
    giveBack();
}

/* the program started again: the career as its file has it */
void payCareerStart(void) {
    memset(&sCareer, 0, sizeof(sCareer));
    if (!saveRead(&sCareer)) {
        memset(&sCareer, 0, sizeof(sCareer));
    }
    sCareer.magic = SAVE_MAGIC;
    sCareer.version = SAVE_VERSION;
    sCareer.size = sizeof(sCareer);
}

void payCareerFrame(void) {
    frameHook();
}

void payCareerOver(void) {
    sCareer.finished = GLITZ_CAREER_RETIRED;
}

/* a new career from the Modes menu, and out of it again before its first match: nothing of its own to send */
void payCareerNew(void) {
    startNow(1);
    *pouchGetPtr() = sFilePouch;
    sFileLent = 0;
    __atomic_store_n(&sActive, 0, __ATOMIC_SEQ_CST);
}

/* what the career still has for the file: coins, and 1000 for the badge */
int payCareerOffers(void) {
    return sCareer.savings + (sCareer.prizes & ~sCareer.prizesHome ? 1000 : 0);
}
