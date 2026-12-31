/* Paper Mario 64's badges on Aurora (port/include/port/pm64_media.h, port/src/common/pm64_badges_pc.c):
 * their names and descriptions (the linked ROM's, else ours: port/pm64_text.h) as the game's messages, Dizzy Stomp's, and Rowf, who
 * sells them at the Star Haven corner of Rogueport's plaza (gor_01, beside Goombario's spot), drawn as his
 * Paper Mario sprite over a Toad (gPortPm64RowfPose). With "pm64_badges" on and a ROM linked. */
#include "port/open_world.h"
#include "port/world_npc_clear.h"
#include "port/battlex.h"
#include "port/hook_list.h"
#include "port/mod_host.h"
#include "port/pm64.h"
#include "port/pm64_gift.h"
#include "port/pm64_media.h"
#include "port/pm64_sfx.h"
#include "port/pm64_text.h"
#include "port/postgame_extra.h"
#include "port/tr.h"
#include "port/who_speaks.h"
#include "data/item_data.h"
#include "driver/npcdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_cmd.h"
#include "evt/evt_msg.h"
#include "evt/evt_npc.h"
#include "evt/evt_pouch.h"
#include "evt/evt_story.h"
#include "evt/evt_window.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "pmario_sound.h"
#include <stdio.h>
#include <string.h>

#define PORT_HOOK(index, name) static const int kSlot_##name = index;
PORT_HOOK_LIST
#undef PORT_HOOK

/* --- texts --- */

/* name and description as item id's messages: the description in the game's lines (30 columns; the help boxes break a
 * line still too wide by the font). A Japanese ROM's Shift-JIS keeps its own lines: the layout reads UTF-8 */
static void setItem(int id, const char* name, const char* desc) {
    portModsSetMessage(itemDataTable[id].name, name);
    portModsSetMessage(itemDataTable[id].description, portPm64Utf8(desc) ? portGameLayout(desc, 30, 0) : desc);
}

/* a line of Rowf's, for portModsSetMessage (UTF-8; the pick's name is put in once, by msgSearch as the message is
 * looked up) */
static const char* msgTr(const char* english) {
    return portTrMessage(english);
}

/* The badges' names and descriptions: the ROM's where it has the game's text language, else ours (pm64_badges_pc.c
 * portPm64BadgeText). The ROM unlinked (a save made with it, played on): the badges it holds keep their effects and
 * our names, with a note, their icons their TTYD look-alikes' (portPm64BadgesFill) */
static void setTexts(void) {
    const int linked = portPm64Linked() != PM64_NONE;
    const int silent = portPm64SfxFailed(); /* (linked, its sounds unread: Attack FX A-E play TTYD's, and say so) */
    char name[96], desc[640];
    int i;
    for (i = 0; i < portPm64BadgeCount(); i++) {
        const int id = portPm64BadgeId(i);
        portPm64BadgeText(id, name, sizeof(name), desc, sizeof(desc));
        if (!linked || (silent && portPm64AttackFxDesc(id) != NULL)) {
            /* (Attack FX A-E: what they still do: their TTYD Attack FX's sound plays) */
            snprintf(desc, sizeof(desc), "%s",
                     msgTr(portPm64AttackFxDesc(id) != NULL
                               ? "Changes the sound of Mario's attacks. Link your Paper Mario ROM again to hear its own."
                               : "A Paper Mario badge. Link your Paper Mario ROM again to see it as it is."));
        }
        setItem(id, name, desc);
    }
    /* Dizzy Stomp in Sleepy Stomp's place in the battle menu: the move's battle description */
    portPm64DizzyStompText(name, sizeof(name), desc, sizeof(desc));
    portModsSetMessage("pc_pm64_dizzy_stomp", name);
    portModsSetMessage("pc_pm64_dizzy_stomp_desc", portPm64Utf8(desc) ? portGameLayout(desc, 30, 0) : desc);
    if (!linked) {
        return;
    }
    /* Rowf's lines (Paper Cut's own: the ROM's are his Toad Town shop's) */
    portModsSetMessage("pc_pm64_rowf_00", msgTr("Hello there! I'm Rowf. I've come\nall the way from Toad Town\nwith my badges.<p>"
                                                     "Badges like these you won't\nfind anywhere around here!\nHave a look!<k>"));
    portModsSetMessage("pc_pm64_rowf_01", msgTr("Come again!<k>"));
    portModsSetMessage("pc_pm64_rowf_02", msgTr("Oh, you don't have\nenough coins.<k>"));
    portModsSetMessage("pc_pm64_rowf_03", msgTr("You can't carry\nany more badges!<k>"));
    portModsSetMessage("pc_pm64_rowf_04", msgTr("Thank you! Anything else?<k>"));
    portModsSetMessage("pc_pm64_rowf_05", msgTr("You can't carry\nany more items!<k>"));
    /* Rowf's parcel (port/include/port/pm64_gift.h) */
    portModsSetMessage("pc_pm64_rowf_gift", msgTr("Oh, and a parcel came for you\nfrom Toad Town: the badges\nyou had back home!<p>"
                                                  "I've put them with your\nbadges. One of each, on me!<k>"));
}

/* Tayce T.'s recipes' names and descriptions (pm64_food_pc.c portPm64FoodText), with a ROM linked or not (a save
 * holding them) */
static void setFoodTexts(void) {
    char name[96], desc[640];
    int i;
    for (i = 0; i < portPm64FoodCount(); i++) {
        const int id = PORT_PM64_FOOD_MIN + i;
        portPm64FoodText(id, name, sizeof(name), desc, sizeof(desc));
        setItem(id, name, desc);
    }
}

/* --- Rowf --- */

#define ROWF "pc_pm64_rowf"

USER_FUNC(evt_pc_rowf_list) {
    (void)isFirstCall;
    gPortMerchantStockHook = evtGetValue(event, event->args[0]) ? portPm64MerchantStock : NULL;
    return EVT_RETURN_DONE;
}

USER_FUNC(evt_pc_rowf_stock) {
    int stock[PORT_PM64_BADGE_COUNT + PORT_PM64_BADGE2_COUNT + PORT_PM64_FOOD_COUNT];
    (void)isFirstCall;
    evtSetValue(event, event->args[0], portPm64MerchantStock(stock, PORT_PM64_BADGE_COUNT + PORT_PM64_BADGE2_COUNT + PORT_PM64_FOOD_COUNT));
    return EVT_RETURN_DONE;
}

/* the item bought is one of Tayce T.'s ingredients (with the bag full: "items", not "badges") */
USER_FUNC(evt_pc_rowf_is_food) {
    (void)isFirstCall;
    evtSetValue(event, event->args[1], portPm64FoodIs(evtGetValue(event, event->args[0])));
    return EVT_RETURN_DONE;
}

/* The parcel's "You got" moment (the UI vet: the badges came in talk only, "I've put them with your badges", no
 * count, no names, no fanfare): after Rowf's line, a window of its own (no tail, as the game's item-get windows)
 * with how many and each badge's name, to the game's badge fanfare, the place's music dipped under it and back
 * after, as itemdrv.c's item get does. In: LW n the badges given */
USER_FUNC(evt_pc_rowf_parcel) {
    static char sText[1200];
    int ids[32], n, i, at;
    char name[96], shown[192], desc[640];
    (void)isFirstCall;
    n = portPm64GiftLast(ids, (int)(sizeof(ids) / sizeof(ids[0])));
    if (n == 1) {
        at = snprintf(sText, sizeof(sText), "%s", msgTr("You got a badge from the parcel!"));
    } else {
        at = snprintf(sText, sizeof(sText), msgTr("You got %d badges\nfrom the parcel!"), n);
    }
    for (i = 0; i < n && at > 0 && at < (int)sizeof(sText); i++) {
        portPm64BadgeText(ids[i], name, sizeof(name), desc, sizeof(desc));
        if (portPm64Utf8(name)) {
            snprintf(shown, sizeof(shown), "%s", name);
        } else {
            portTextFromGame(name, shown, sizeof(shown)); /* (one message, one encoding: a Japanese ROM's Shift-JIS) */
        }
        /* (three names to a page, a name a line: a page break between) */
        at += snprintf(sText + at, sizeof(sText) - (size_t)at, "%s%s", i % 3 == 0 ? "\n<k>\n<p>\n" : "\n", shown);
    }
    if (at > 0 && at < (int)sizeof(sText)) {
        snprintf(sText + at, sizeof(sText) - (size_t)at, "<k>");
    }
    portModsSetMessage("pc_pm64_rowf_parcel", sText);
    if (n > 0) {
        if (!psndBGMChkSilent(0)) {
            psndBGMOff(PSND_FADE_DIP_TO(40));
        }
        psndBGMOn(PSND_FADE_RESTART | PSND_FADE_OUT | PSND_CH(1), "BGM_FF_GET_BADGE1");
    }
    printf("[pm64] Rowf's parcel: the You got window, %d badge%s\n", n, n == 1 ? "" : "s");
    fflush(stdout);
    return EVT_RETURN_DONE;
}

/* the fanfare done with: the place's music back up (itemdrv.c's) */
USER_FUNC(evt_pc_rowf_parcel_end) {
    (void)event;
    (void)isFirstCall;
    if (psndBGMChk(1)) {
        psndBGMOff(PSND_FADE_OUT | PSND_CH(1));
    }
    psndBGMOn(PSND_FADE_RESUME | PSND_FADE_UNDIP, NULL);
    return EVT_RETURN_DONE;
}

/* Rowf comes for his badges or Tayce T.'s ingredients */
static int rowfOn(void) {
    return portPm64BadgesActive() || portPm64FoodActive();
}

static EVT_BEGIN(rowf_talk)
    CALL(evt_msg_print, 0, STRING("pc_pm64_rowf_00"), 0, STRING(ROWF))
    /* Rowf's parcel: the badges the player's own Paper Mario 64 save owned (port/include/port/pm64_gift.h) */
    CALL(portEvtPm64Gift, LW(0))
    IF_INT_GREATER(LW(0), 0)
        CALL(evt_msg_print, 0, STRING("pc_pm64_rowf_gift"), 0, STRING(ROWF))
        CALL(evt_pc_rowf_parcel, LW(0))
        CALL(evt_msg_toge, 1, 0, 0, 0) /* (no tail: the game's item-get windows have none) */
        CALL(evt_msg_print, 0, STRING("pc_pm64_rowf_parcel"), 0, 0)
        CALL(evt_pc_rowf_parcel_end)
    END_IF
    CALL(evt_win_coin_on, 0, LW(8))
    LABEL(0)
    CALL(evt_pc_rowf_stock, LW(0))
    IF_INT_EQUAL(LW(0), 0)
        CALL(evt_win_coin_off, LW(8))
        CALL(evt_msg_print, 0, STRING("pc_pm64_rowf_01"), 0, STRING(ROWF))
        RETURN
    END_IF
    CALL(evt_pc_rowf_list, 1)
    CALL(evt_win_other_select, PORT_SELECT_MERCHANT)
    CALL(evt_pc_rowf_list, 0)
    IF_INT_EQUAL(LW(0), 0)
        CALL(evt_win_coin_off, LW(8))
        CALL(evt_msg_print, 0, STRING("pc_pm64_rowf_01"), 0, STRING(ROWF))
        RETURN
    END_IF
    CALL(evt_pouch_get_coin, LW(0))
    IF_INT_LESS(LW(0), LW(3))
        CALL(evt_msg_print, 0, STRING("pc_pm64_rowf_02"), 0, STRING(ROWF))
        GOTO(0)
    END_IF
    CALL(evt_pouch_add_item, LW(1), LW(0))
    IF_INT_EQUAL(LW(0), -1)
        CALL(evt_win_coin_off, LW(8))
        CALL(evt_pc_rowf_is_food, LW(1), LW(0))
        IF_INT_EQUAL(LW(0), 1)
            CALL(evt_msg_print, 0, STRING("pc_pm64_rowf_05"), 0, STRING(ROWF))
        ELSE
            CALL(evt_msg_print, 0, STRING("pc_pm64_rowf_03"), 0, STRING(ROWF))
        END_IF
        RETURN
    END_IF
    MULTIPLY(LW(3), -1)
    CALL(evt_pouch_add_coin, LW(3))
    CALL(evt_win_coin_wait, LW(8))
    CALL(evt_msg_print, 0, STRING("pc_pm64_rowf_04"), 0, STRING(ROWF))
    GOTO(0)
    RETURN
EVT_END()

static NpcSetupInfo sRowfSetup[] = {
    {
        ROWF,                                                                    // name
        NPC_FLAG_SHADOW_NO_COLLISION | NPC_FLAG_MOVE_ANIM | NPC_FLAG_TALK_ANIM, // flags
        0,                                                                       // reactionFlags
        NULL,                                                                    // initEvent
        NULL,                                                                    // regularEvent
        rowf_talk,                                                               // talkEvent
    },
    {NULL},
};

/* (a Toad's model underneath, drawn as Rowf: gPortPm64RowfPose) LW(0..3) his place and his turn: the east end of the
 * plaza corner's back row (pm64_aurora.c), or in Star Haven (the Lab pm64_integration, pm64_haven_aurora.c) */
static EVT_BEGIN(rowf_spawn)
    CALL(evt_npc_entry, STRING(ROWF), STRING("c_kinopio"))
    CALL(evt_npc_set_tribe, STRING(ROWF), STRING("\x83\x4C\x83\x6D\x83\x73\x83\x49"))
    CALL(evt_npc_set_position, STRING(ROWF), LW(0), LW(1), LW(2))
    CALL(evt_npc_set_ry, STRING(ROWF), LW(3))
    CALL(evt_npc_setup, PTR(sRowfSetup))
    CALL(evt_npc_set_anim, STRING(ROWF), STRING("S_1"))
    RETURN
EVT_END()

static int sRowfAsked;

/* Before the frame (marioStMain's pre hook): the badges turned off or the ROM unlinked in the room, Rowf gone (a
 * Toad, his model, stood there). Not after the frame's npcMain: his draw is queued by then, and a deleted NPC's
 * pose drawn is a crash. Hidden while Mario isn't free to move, deleted once he is. */
static int rowfGone(void) {
    NpcEntry* npc;
    if (gp == NULL || seqGetSeq() != SEQ_GAME || gp->inBattle || strcmp(gp->currentMapName, portPm64HavenMap()) != 0 ||
        rowfOn() || (npc = npcNameToPtr_NoAssert(ROWF)) == NULL) {
        return 0;
    }
    if (marioChkCtrl()) {
        npcDeleteGroup(npc);
    } else {
        npc->flags |= NPC_FLAG_HIDDEN | NPC_FLAG_NO_SHADOW;
    }
    return 0; /* (a pre hook: nonzero would skip marioStMain) */
}

static void rowfFrame(void) {
    NpcEntry* npc;
    gPortPm64RowfPose = -1;
    if (gp->inBattle || strcmp(gp->currentMapName, portPm64HavenMap()) != 0) {
        sRowfAsked = 0;
        return;
    }
    if ((npc = npcNameToPtr_NoAssert(ROWF)) != NULL) {
        /* his pose drawn as him for as long as he stands, whatever the sequence: a battle's start before it
           loads, its end, a scene change's last frames (once only in the field: the Toad underneath showed then);
           without a ROM, nothing until he is gone (portPm64MediaDrawPose) */
        gPortPm64RowfPose = npc->poseId;
        if (seqGetSeq() != SEQ_GAME || !rowfOn()) {
            sRowfAsked = 0;
            return; /* (turned off: gone at the next frame's start, rowfGone) */
        }
        return;
    }
    if (seqGetSeq() != SEQ_GAME) {
        sRowfAsked = 0;
        return;
    }
    if (!rowfOn()) {
        sRowfAsked = 0; /* (on again in the room: he comes) */
    }
    if (sRowfAsked || !rowfOn() || !portStoryReached(STORY_STG1_00_PETAL_MEADOWS)) {
        return;
    }
    {
        float at[3] = {358.0f, 0.0f, 415.0f}, ry = 270.0f;
        EventEntry* e;
        if (strcmp(portPm64HavenMap(), "gor_01") != 0) {
            portPm64HavenRowfAt(&at[0], &at[1], &at[2], &ry);
        } else {
            (void)portWorldSpotOffEdits(ROWF, at); /* (the pipe room's pipe, where the linked remake has it) */
        }
        if ((e = evtEntry(rowf_spawn, 10, 0)) != NULL) {
            e->lwData[0] = (EvtWord)(int)at[0];
            e->lwData[1] = (EvtWord)(int)at[1];
            e->lwData[2] = (EvtWord)(int)at[2];
            e->lwData[3] = (EvtWord)(int)ry;
        }
    }
    sRowfAsked = 1;
}

/* --- the frame --- */

static void frameHook(void) {
    static unsigned sKey = ~0u;
    const unsigned key = portPm64WordsKey() * 2 + (portPm64SfxFailed() != 0);
    portPm64BadgesFill(); /* (the icons: the game's again once the ROM is unlinked) */
    portPm64FoodFill();
    if (sKey != key) { /* (a ROM linked or unlinked, another game or menu language) */
        sKey = key;
        setTexts();
        setFoodTexts();
    }
    portPm64BadgesBattleFrame(); /* (unlinked: Sleepy Stomp's weapon back) */
    if (portPm64Linked() != PM64_NONE) {
        portPm64FoodBattleFrame();
    }
    if (gp != NULL) {
        rowfFrame(); /* (unlinked: Rowf gone if he's here; drawn as nothing till then, never the Toad) */
    }
}

/* the speaker tag's name for Rowf (who_speaks.h), NULL another NPC */
static const char* speakerName(const char* npc) {
    return strcmp(npc, ROWF) == 0 ? portTrGame("Rowf") : NULL;
}

void portPm64BadgesInit(void) {
    portWhoSpeaksAddNamer(speakerName);
    portModHostAddHook(1, kSlot_marioStMain, (void*)frameHook);
    portModHostAddHook(0, kSlot_marioStMain, (void*)rowfGone);
}
