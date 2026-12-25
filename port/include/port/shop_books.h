/* A shop's shelves that mustn't lose what they hold (port/src/common/shop_books_pc.c). */
#pragma once

#include "evt/evt_shop.h"

/* The list Rogueport's shop (gor_01) shows while it has a Super Luigi book to offer: `books` (the book, then the usual
 * five things) with the shelves of `usual` that a seed wrote, or `usual` while its first shelf's one-off item is unsold */
ShopItem* portShopBookShelves(ShopItem* usual, ShopItem* books);
/* 1: something else must not take this shelf, not even for a day (daily_shop_aurora.c): the Contact Lens, a Super Luigi
 * book, or a seed's one-off item not bought yet */
int portShopShelfKept(const ShopItem* shelf);
USER_FUNC(port_shop_book_shelves);
