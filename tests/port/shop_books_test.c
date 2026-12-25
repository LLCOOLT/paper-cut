/* shop_books_test: Rogueport's shop beside a Super Luigi book (shop_books_pc.c): the shelves a seed wrote are on the
 * book's list too and are bought as their usual shelf's, a file that wrote none keeps the game's own, the book waits
 * for a first shelf still to be sold, and a daily special never takes a needed shelf. Run by CTest. */
#include "../../port/src/common/shop_books_pc.c"
#include <string.h>

static ShopItem sUsual[7], sBooks[7];
static const s32* sOnceWord; /* a shelf sold once */
static int sSold, sBad;
static const void *sShown, *sOf;
static int sBytes;

int portApOnceIs(const void* word, int item) { return word == sOnceWord && *sOnceWord == item; }
int portApOnceSoldOut(const void* word, int item) { return portApOnceIs(word, item) && sSold; }
void portApShelfAlias(const void* shown, const void* of, int bytes) { sShown = shown; sOf = of; sBytes = bytes; }
EvtWord evtGetValue(EventEntry* e, EvtWord v) { (void)e; return v; }
EvtWord evtSetValue(EventEntry* e, EvtWord v, EvtWord w) { (void)e; (void)v; return w; }

static void check(int ok, const char* what) {
    if (!ok) {
        sBad++;
    }
    printf("%s: %s\n", ok ? "ok" : "FAILED", what);
}

static void fresh(void) {
    memcpy(sUsual, kDisc, sizeof(kDisc));
    memcpy(sBooks, kDisc, sizeof(kDisc));
    sBooks[0].id = ITEM_SUPER_LUIGI1;
    sBooks[0].price = 64;
    sOnceWord = NULL;
    sSold = 0;
    portApShelfAlias(NULL, NULL, 0);
}

int main(void) {
    fresh();
    check(portShopBookShelves(sUsual, sBooks) == sBooks && sBooks[0].id == ITEM_SUPER_LUIGI1 &&
              memcmp(&sBooks[1], &kDisc[1], sizeof(ShopItem) * 5) == 0,
          "nothing shuffled: the game's own list");

    fresh();
    sUsual[3].id = ITEM_STEEPLE_KEY_0x17;
    sUsual[3].price = 30;
    sOnceWord = &sUsual[3].id;
    check(portShopBookShelves(sUsual, sBooks) == sBooks && sBooks[3].id == ITEM_STEEPLE_KEY_0x17 && sBooks[3].price == 30 &&
              sBooks[0].id == ITEM_SUPER_LUIGI1 && sBooks[2].id == kDisc[2].id,
          "a needed item on the fourth shelf is there beside the book");
    check(sShown == &sBooks[1] && sOf == &sUsual[1] && sBytes == (int)sizeof(ShopItem) * 5,
          "the five shelves are bought as the usual list's");

    fresh();
    sUsual[0].id = ITEM_STEEPLE_KEY_0x17;
    sOnceWord = &sUsual[0].id;
    check(portShopBookShelves(sUsual, sBooks) == sUsual, "the first shelf's needed item: the book waits");
    sSold = 1;
    check(portShopBookShelves(sUsual, sBooks) == sBooks, "and comes once it is sold");

    fresh();
    check(portShopShelfKept(&sBooks[0]) && !portShopShelfKept(&sUsual[2]), "a daily special leaves the book's shelf alone");
    sOnceWord = &sUsual[2].id;
    check(portShopShelfKept(&sUsual[2]), "and a needed item's");
    sSold = 1;
    check(!portShopShelfKept(&sUsual[2]), "until it is sold");
    sUsual[4].id = ITEM_CONTACT_LENS;
    check(portShopShelfKept(&sUsual[4]), "and the Contact Lens's");
    printf("%s\n", sBad ? "shop_books_test: FAILED" : "shop_books_test: ok");
    return sBad != 0;
}
