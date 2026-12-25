/* Rogueport's shop while it has a Super Luigi book to offer, in a file whose shelves are a seed's.
 *
 * gor_01's setup keeps five more goods lists for that time (goods_luigi1 to goods_luigi5: the next book on the first
 * shelf, the shop's usual five things on the others). Only the usual lists' words are places a seed writes, so from
 * chapter 4's end on, once Zess T. has her lens, the shelves showed the game's own things until the book was bought
 * (64 to 256 coins each), and what the seed keeps there wasn't sold. The other shops have one list each. */
#include "port/ap_native.h"
#include "port/shop_books.h"
#include "mario/mario_pouch.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include <stdio.h>

#define SHELVES 6

/* the usual list's shelves as the disc has them (the same in every region; the first holds the book) */
static const ShopItem kDisc[SHELVES] = {
    {ITEM_MUSHROOM, 5},     {ITEM_HONEY_SYRUP, 5}, {ITEM_TASTY_TONIC, 3},
    {ITEM_FIRE_FLOWER, 10}, {ITEM_SLEEPY_SHEEP, 8}, {ITEM_FRIGHT_MASK, 5},
};

ShopItem* portShopBookShelves(ShopItem* usual, ShopItem* books) {
    int i, moved = 0;
    if (usual == NULL || books == NULL) {
        return books;
    }
    if (portApOnceIs(&usual[0].id, usual[0].id) && !portApOnceSoldOut(&usual[0].id, usual[0].id)) {
        /* (an Archipelago seed's one-off item on the first shelf, not bought yet: the book waits for it) */
        printf("[shop] the book waits: shelf 0's item %d is still to be bought\n", (int)usual[0].id);
        fflush(stdout);
        return usual;
    }
    for (i = 1; i < SHELVES; i++) {
        if (usual[i].id != kDisc[i].id || usual[i].price != kDisc[i].price) {
            books[i] = usual[i];
            moved++;
        }
    }
    /* bought there, a thing is its usual shelf's: the same place found, sold once, then the same stock */
    portApShelfAlias(&books[1], &usual[1], (int)sizeof(ShopItem) * (SHELVES - 1));
    if (moved != 0) {
        printf("[shop] beside the book: %d shelves as the file has them\n", moved);
        fflush(stdout);
    }
    return books;
}

int portShopShelfKept(const ShopItem* shelf) {
    if (shelf->id == ITEM_CONTACT_LENS || (shelf->id >= ITEM_SUPER_LUIGI1 && shelf->id <= ITEM_SUPER_LUIGI5)) {
        return 1;
    }
    return portApOnceIs(&shelf->id, shelf->id) && !portApOnceSoldOut(&shelf->id, shelf->id);
}

/* args: the usual list, a variable holding the list with the book (in and out) */
USER_FUNC(port_shop_book_shelves) {
    EvtWord* args = event->args;
    (void)isFirstCall;
    evtSetValue(event, args[1],
                (EvtWord)portShopBookShelves((ShopItem*)evtGetValue(event, args[0]), (ShopItem*)evtGetValue(event, args[1])));
    return EVT_RETURN_DONE;
}
