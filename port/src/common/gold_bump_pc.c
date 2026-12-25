/* The golden Whacka Bump (port/include/port/gold_bump.h): its row in the item table and who has it. Nothing here writes
 * the save: the win's own flag says it. */
#include "port/gold_bump.h"
#include "port/postgame_extra.h"
#include "data/item_data.h"
#include "driver/swdrv.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"

static int sLinked;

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
    ItemData* d = &itemDataTable[PORT_ITEM_GOLD_BUMP];
    sLinked = nameTag != NULL && descTag != NULL;
    if (sLinked) {
        d->name = nameTag;
        d->description = d->menu_description = descTag;
    }
    /* (unlinked again: the words stay, for an Important Things page still open) */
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
