/* save_file_kind_test: which of a card file's four files are saves (port/include/port/save_convert.h portSaveFileKind),
 * on a card of 0.4.1's with one save: the empty files the game writes have a mark, a version and checksums of their
 * own, and were taken for saves, so receiving one's saves put them over the other device's.
 * usage: save_file_kind_test <tests/port/upgrade/0.4.1/card1.gci> */
#include "port/save_convert.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "data/item_data.h"

/* (named by the file's other functions, none called here) */
ItemData itemDataTable[1];
void portItemsInit(void) {}
int portBadgeRealCost(int id) { return id * 0; }
const char* portCardImageExtra(const uint8_t* image) { return image != NULL ? NULL : NULL; }

enum { SIZE = 0x40 + 0x2000 + 8 * 0x4000 };
static uint8_t sCard[SIZE], sCopy[SIZE];
static int sBad;

static uint8_t* slotOf(uint8_t* gci, int i) {
    return gci + 0x40 + 0x2000 + i * 0x4000;
}

static void check(const char* what, const uint8_t* gci, size_t size, int a, int b, int c, int d) {
    const int want[4] = {a, b, c, d};
    int k;
    for (k = 0; k < 4; k++) {
        const int is = portSaveFileKind(gci, size, k);
        if (is != want[k]) {
            printf("FAILED %s: file %d is %d, should be %d\n", what, k + 1, is, want[k]);
            sBad++;
        }
    }
}

int main(int argc, char** argv) {
    enum { E = PORT_SAVE_FILE_EMPTY, T = PORT_SAVE_FILE_THERE, D = PORT_SAVE_FILE_DAMAGED };
    FILE* f = argc > 1 ? fopen(argv[1], "rb") : NULL;
    int bytes = 0, i;
    if (f == NULL || fread(sCard, 1, SIZE, f) != SIZE) {
        printf("no card\n");
        return 2;
    }
    fclose(f);
    for (i = 0; i < 0x4000; i++) {
        bytes += slotOf(sCard, 1)[i] != 0;
    }
    if (bytes == 0) {
        printf("FAILED the card's empty files are all zeroes: this test shows nothing\n");
        sBad++;
    }
    check("one save", sCard, SIZE, T, E, E, E);
    memcpy(sCopy, sCard, SIZE);
    slotOf(sCopy, 0)[0x100] ^= 0x55;
    check("its first copy damaged", sCopy, SIZE, T, E, E, E);
    slotOf(sCopy, 4)[0x100] ^= 0x55;
    check("both copies damaged", sCopy, SIZE, D, E, E, E);
    memcpy(sCopy, sCard, SIZE);
    memset(slotOf(sCopy, 2), 0, 0x4000);
    memset(slotOf(sCopy, 6), 0, 0x4000);
    memcpy(slotOf(sCopy, 3), slotOf(sCard, 0), 0x4000);
    check("a file never written, and a save in the fourth", sCopy, SIZE, T, E, E, T);
    check("no card here", sCopy, 0, E, E, E, E);
    printf(sBad ? "%d wrong\n" : "save_file_kind_test: all well\n", sBad);
    return sBad != 0;
}
