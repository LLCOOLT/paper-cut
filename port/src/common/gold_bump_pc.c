/* The golden Whacka Bump (port/include/port/gold_bump.h): its row in the item table and who has it. Nothing here writes
 * the save: the win's own flag says it. */
#include "port/gold_bump.h"
#include "port/postgame_extra.h"
#include "data/item_data.h"
#include "driver/swdrv.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"

static int sLinked;
static const char *sName, *sDesc; /* its words in the remake (their tags) */

void portGoldBumpFill(void) {
    ItemData* d = &itemDataTable[PORT_ITEM_GOLD_BUMP];
    const ItemData* look = &itemDataTable[ITEM_WHACKA_BUMP];
    d->name = look->name; /* (the remake's words take over in portGoldBumpSetLinked) */
    d->description = d->menu_description = look->description;
    d->icon_id = PORT_ICON_GOLD_BUMP;
    d->type_sort_order = look->type_sort_order;
    d->usable_locations = 0; /* (a keepsake: used nowhere, sold nowhere) */
    d->battle_params = NULL;
}

void portGoldBumpSetLinked(const char* nameTag, const char* descTag) {
    sLinked = nameTag != NULL && descTag != NULL;
    sName = nameTag, sDesc = descTag;
    portGoldBumpKeep();
    /* (unlinked again: the words stay, for an Important Things page still open) */
}

/* the row is a save state's: one made before the remake was linked puts the plain bump's words back */
void portGoldBumpKeep(void) {
    ItemData* d = &itemDataTable[PORT_ITEM_GOLD_BUMP];
    if (sLinked && d->name != sName) {
        d->name = sName;
        d->description = d->menu_description = sDesc;
    }
}

int portGoldBumpLinked(void) {
    return sLinked;
}

int portGoldBumpOwned(void) {
    return sLinked && gp != NULL && swGet(PORT_GSWF_PG_WHACKA_BEATEN);
}

unsigned portGoldBumpIconBin(unsigned iconId) {
    return iconId == PORT_ICON_GOLD_BUMP ? (unsigned)itemDataTable[ITEM_WHACKA_BUMP].icon_id : iconId;
}
