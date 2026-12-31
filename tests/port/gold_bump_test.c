/* Unit test for the golden Whacka Bump's row in the item table (port/src/common/gold_bump_pc.c): its words are the
 * linked remake's again after a save state from before the link, and the state's own once nothing is linked. */
#include <stdio.h>
#include <string.h>

#include "data/item_data.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "port/gold_bump.h"

static GlobalWork sGp;
GlobalWork* gp = &sGp;
ItemData itemDataTable[0x200] = {[ITEM_WHACKA_BUMP] = {.name = "in_whacka", .description = "msg_whacka", .icon_id = 7}};

static int sBad;

static void is(const char* when, const char* name, const char* desc) {
    const ItemData* d = &itemDataTable[PORT_ITEM_GOLD_BUMP];
    const int ok = strcmp(d->name, name) == 0 && strcmp(d->description, desc) == 0 && strcmp(d->menu_description, desc) == 0;
    printf("  %s: %s, %s%s\n", when, d->name, d->description, ok ? "" : ": FAIL");
    sBad |= !ok;
}

int main(void) {
    static ItemData state[0x200];
    portGoldBumpFill();
    is("nothing linked", "in_whacka", "msg_whacka");
    memcpy(state, itemDataTable, sizeof(state)); /* a save state made now */
    portGoldBumpKeep();
    is("a frame later", "in_whacka", "msg_whacka");
    portGoldBumpSetLinked("gold_name", "gold_desc");
    is("the remake linked", "gold_name", "gold_desc");
    memcpy(itemDataTable, state, sizeof(state));
    portGoldBumpKeep();
    is("the state loaded, a frame later", "gold_name", "gold_desc");
    portGoldBumpSetLinked(NULL, NULL);
    memcpy(itemDataTable, state, sizeof(state));
    portGoldBumpKeep();
    is("the state loaded with nothing linked", "in_whacka", "msg_whacka");
    printf("gold_bump_test: %s\n", sBad ? "FAIL" : "ok");
    return sBad;
}
