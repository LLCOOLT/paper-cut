/* save_file_kind_test: which of a card file's four files are saves (port/include/port/save_convert.h portSaveFileKind),
 * on a card of 0.4.1's with one save: the empty files the game writes have a mark, a version and checksums of their
 * own, and were taken for saves, so receiving one's saves put them over the other device's. And the names in a file
 * copied to a release that has no letters for them (portSaveConvert).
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
static uint8_t sCard[SIZE], sCopy[SIZE], sEurope[SIZE];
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

/* a file's names, in its first slot and its sums made again */
enum { PLAYER = 0x11C4, YOSHI = 0x19A0 };
static void named(uint8_t* gci, const char* player, const char* yoshi) {
    uint8_t* s = slotOf(gci, 0);
    const uint32_t size = (uint32_t)(s[0x3FF6] << 8 | s[0x3FF7]);
    uint32_t sum = 0, i;
    memset(s + PLAYER, 0, 20);
    memset(s + YOSHI, 0, 16);
    strcpy((char*)s + PLAYER, player);
    strcpy((char*)s + YOSHI, yoshi);
    memset(s + 0x3FF8, 0, 8);
    for (i = 0; i < size; i++) {
        sum += s[i];
    }
    for (i = 0; i < 4; i++) {
        s[0x3FF8 + i] = (uint8_t)(sum >> (24 - 8 * i));
        s[0x3FFC + i] = (uint8_t)(~sum >> (24 - 8 * i));
    }
}

/* the names of a file copied from one release to another */
static void checkNames(char from, char to, const char* player, const char* yoshi, const char* playerIs,
                       const char* yoshiIs) {
    static uint8_t a[SIZE], b[SIZE];
    const uint8_t* s = slotOf(b, 0);
    if (portSaveConvert(sCard, SIZE, from, a) != 1) {
        printf("FAILED no %c file to copy\n", from);
        sBad++;
        return;
    }
    named(a, player, yoshi);
    if (portSaveConvert(a, SIZE, to, b) != 1 || portSaveFileKind(b, SIZE, 0) != PORT_SAVE_FILE_THERE) {
        printf("FAILED %c to %c: the copy is no save\n", from, to);
        sBad++;
    }
    if (strcmp((const char*)s + PLAYER, playerIs) != 0 || strcmp((const char*)s + YOSHI, yoshiIs) != 0) {
        printf("FAILED %c to %c: the names '%s' and '%s', should be '%s' and '%s'\n", from, to,
               (const char*)s + PLAYER, (const char*)s + YOSHI, playerIs, yoshiIs);
        sBad++;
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
    {
        static const char kMario[] = "\x83\x7D\x83\x8A\x83\x49"; /* the Japanese game's own for a new file */
        static const char kYoshi[] = "\x83\x60\x83\x72\x83\x88\x83\x62\x83\x56\x81\x5B"; /* and for Yoshi */
        checkNames('J', 'E', kMario, kYoshi, "Mario", "");
        checkNames('J', 'P', kMario, kYoshi, "Mario", "");
        checkNames('J', 'E', "Mario", "YOSHI", "Mario", "YOSHI");
        checkNames('P', 'J', "Mario", "Yosh\xED", "Mario", "");
        checkNames('P', 'J', "M\xE1rio", "Yoshi", kMario, "Yoshi");
        checkNames('P', 'E', "Mario", "Yosh\xED", "Mario", "Yosh\xED");
        checkNames('J', 'J', kMario, kYoshi, kMario, kYoshi);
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
    /* a European save at 50 Hz, brought to the others: they run at 60, and put no rate of their own back */
    if (portSaveConvert(sCard, SIZE, 'P', sEurope) != 1) {
        printf("FAILED no European card from this one\n");
        sBad++;
    }
    for (i = 0; i < 8; i += 4) {
        uint8_t* s = slotOf(sEurope, i);
        uint32_t sum = 0;
        int k;
        s[8 + 4 + 3] = 50; /* GlobalWork.framerate */
        for (k = 0; k < 0x2260; k++) {
            sum += s[k];
        }
        for (k = 0; k < 4; k++) {
            s[0x3FF8 + k] = (uint8_t)(sum >> (24 - 8 * k));
            s[0x3FFC + k] = (uint8_t)(~sum >> (24 - 8 * k));
        }
    }
    for (i = 0; i < 2; i++) {
        const int files = portSaveConvert(sEurope, SIZE, "EJ"[i], sCopy);
        if (files != 1 || slotOf(sCopy, 0)[8 + 4 + 3] != 60 || slotOf(sCopy, 4)[8 + 4 + 3] != 60) {
            printf("FAILED a European save at 50 Hz for %c: %d files, %d Hz\n", "EJ"[i], files, slotOf(sCopy, 0)[8 + 4 + 3]);
            sBad++;
        }
    }
    printf(sBad ? "%d wrong\n" : "save_file_kind_test: all well\n", sBad);
    return sBad != 0;
}
