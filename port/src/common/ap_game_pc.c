/* The game side of the port's Archipelago support (port/archipelago/ttyd_ap.h):
 * the game's flags and the few tables the seed changes; headless too. */
#include "../../archipelago/ttyd_ap.h"
#include "data/item_data.h"
#include "port/battlex.h" /* PORT_ITEM_END: Paper Cut's badges have their prices too */
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "mario/mariost.h"

#include <dolphin/dvd.h>
#include <stdlib.h>
#include <string.h>

extern ItemData itemDataTable[]; /* src/data/item_data.c */

int portApGswfGet(int flag) { return swGet(flag) ? 1 : 0; }

void portApGswfSet(int flag) { swSet(flag); }

int portApGswGet(int index) { return swByteGet(index); }

void portApGswSet(int index, int value) { swByteSet(index, value); }

uint8_t* portApGswBytes(void) { return gp->gsw; }

const char* portApMapName(void) { return gp->currentMapName; }

int portApInFile(void) {
    if (gp != NULL && strncmp(gp->currentMapName, "dmo_", 4) == 0) {
        return 0; /* (the opening's storybook: the title plays it by itself with no file loaded) */
    }
    return seqGetSeq() == SEQ_GAME || seqGetSeq() == SEQ_BATTLE;
}

int portApSellPrice(int item) { return itemDataTable[item].sell_price; }

int portApBuyPrice(int item) { return item > 0 && item < PORT_ITEM_END ? itemDataTable[item].buy_price : 0; }

void portApSetSellPrice(int item, int price) { itemDataTable[item].sell_price = (u16)price; }

void* portApReadDiscFile(const char* path, int* size) {
    DVDFileInfo info;
    void* data;
    if (!DVDOpen(path, &info)) {
        return NULL;
    }
    *size = (int)info.length;
    data = malloc((size_t)((*size + 31) & ~31));
    if (data != NULL && DVDReadPrio(&info, data, (*size + 31) & ~31, 0, 2) < 0) {
        free(data);
        data = NULL;
    }
    DVDClose(&info);
    return data;
}
