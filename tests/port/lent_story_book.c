/* lent_story_test's Scrapbook: the real file whole, and what its book and its page hold. */
#include "../../port/src/aurora/scrapbook_aurora.c"

int bookLeaves(void) { return sLeafCount; }
int bookReached(void) { return sBook.hw; }
int bookSpent(void) {
    int c, sum = 0;
    for (c = 0; c < CHAPTERS; c++) {
        sum += sBook.ch[c].coins;
    }
    return sum;
}
long long bookFrames(int c) { return sBook.ch[c].frames; }
