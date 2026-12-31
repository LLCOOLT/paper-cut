#ifndef PORT_SHOPS_KEPT_H
#define PORT_SHOPS_KEPT_H

/* What a file has of its own beside its words and its pouch: the badge shops' stock (finite: a badge bought is out of
 * the shop for good), the Pianta Parlor's tokens and records, and the rumours heard. Whatever lends the file's pouch
 * and lets Mario walk in the game's own rooms with it (a chapter on the Stage kit, a level, a special place, a scene
 * watched) keeps and puts back these too, or a badge bought meanwhile goes with the lent pouch and is gone from the
 * shop as well, and stock a later story brought stays (tools/port/mode_holds_lint.py looks for both). */
#include "evt/evt_badgeshop.h"
#include "evt/evt_johoya.h"
#include "evt/evt_yuugijou.h"
#include <string.h>

typedef struct PortShopsKept {
    BadgeShopWork badges;
    PiantaParlorWork parlor;
    InformantUnknown rumours;
} PortShopsKept;

static inline void portShopsKeep(PortShopsKept* k) {
    memcpy(&k->badges, bdsw, sizeof(k->badges));
    memcpy(&k->parlor, yuwp, sizeof(k->parlor));
    memcpy(&k->rumours, &_jdt.readFlags, sizeof(k->rumours));
}

static inline void portShopsPut(const PortShopsKept* k) {
    memcpy(bdsw, &k->badges, sizeof(k->badges));
    memcpy(yuwp, &k->parlor, sizeof(k->parlor));
    memcpy(&_jdt.readFlags, &k->rumours, sizeof(k->rumours));
}

#endif
