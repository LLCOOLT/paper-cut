/* The trees and bushes in the modes' rooms (port/include/port/room_shakes.h): the Roguelike's chapter areas and the
 * Paper Tower's floors.
 *
 * Such a room is one of the game's under a host map of the mode's, so its own init script never runs, and with it
 * went the reactions it registers: a hammered tree stood still. The tables are those rooms' own (rels/<area>/src/
 * <room>.c: the kind, which picks the leaves; the hit object; the models that sway) with the last word, the script
 * that drops an item, always 0: nothing falls out, no flag is read or set. The sway itself is the game's (evt_sub.c's
 * tree_evt and kusa_evt), in the picture only. Bushes shake when looked at with A, as in the story, and at a blow too.
 * muj_05's great palm has a script of its own there (hammer_sub), done here the same. */
#include "port/room_shakes.h"
#include "data_tables.h"
#include "driver/casedrv.h"
#include "evt/evt_case.h"
#include "evt/evt_cmd.h"
#include "evt/evt_map.h"
#include "evt/evt_snd.h"
#include "evt/evt_sub.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mariost.h"
#include <stdio.h>
#include <string.h>

/* (the log's: tests count the blows) */
static USER_FUNC(evt_shake_said) {
    (void)isFirstCall;
    printf("[shake] %s: %s\n", gp->currentMapName, (const char*)evtGetValue(event, event->args[0]));
    fflush(stdout);
    return EVT_RETURN_DONE;
}

/* (LW(0)-LW(5): the table's row, the game's own scripts' arguments) */
static EVT_BEGIN(shake_tree)
    CALL(evt_shake_said, LW(1))
    CALL_CHILD(tree_evt)
    RETURN
EVT_END()

static EVT_BEGIN(shake_bush)
    CALL(evt_shake_said, LW(1))
    CALL_CHILD(kusa_evt)
    RETURN
EVT_END()

/* evt_sub_tree_access_entry and evt_sub_kusa_access_entry with those: LW(0) the table */
static EVT_BEGIN(shake_trees)
    SET_INT_READ_ADDR(LW(0))
    LOOP(0)
        READ_INT3(LW(0), LW(1), LW(2))
        READ_INT3(LW(3), LW(4), LW(5))
        IF_INT_EQUAL(LW(0), 7)
            BREAK_LOOP
        END_IF
        CALL(evt_run_case_evt, CASE_COND_HAMMER, 1, LW(1), 0, PTR(shake_tree), 0)
    END_LOOP
    RETURN
EVT_END()

static EVT_BEGIN(shake_bushes)
    SET_INT_READ_ADDR(LW(0))
    LOOP(0)
        READ_INT3(LW(0), LW(1), LW(2))
        READ_INT(LW(3))
        IF_INT_EQUAL(LW(0), 4)
            BREAK_LOOP
        END_IF
        CALL(evt_run_case_evt, CASE_COND_FRONT_A, 1, LW(1), 0, PTR(shake_bush), 0)
        CALL(evt_run_case_evt, CASE_COND_HAMMER, 1, LW(1), 0, PTR(shake_bush), 0)
    END_LOOP
    RETURN
EVT_END()

/* muj_05's great palm (hammer_sub) */
static EVT_BEGIN(shake_palm)
    CALL(evt_shake_said, STRING("A_ki_02_01"))
    CALL(evt_mapobj_get_position, STRING("S_treeA_05"), LW(0), LW(1), LW(2))
    CALL(evt_snd_sfxon_3d, STRING("SFX_STG5_OBJ_TREE_SHAKE1"), LW(0), LW(1), LW(2), 0)
    CALL(evt_snd_sfxon_3d, STRING("SFX_STG5_OBJ_LEAF_SHAKE1"), LW(0), LW(1), LW(2), 0)
    CALL(evt_map_playanim, STRING("S_ki"), 0, 0)
    RETURN
EVT_END()

static TreeAccess trees_hei_02[] = {
    {0, "a_ki_1", "miki_1", "ha_temae_1", "ha_usiro_1", NULL},
    {0, "a_ki_2", "miki_2", "ha_temae_2", "ha_usiro_2", NULL},
    {0, "a_ki_3", "miki_3", "ha_temae_3", "ha_usiro_3", NULL},
    {0, "a_ki_4", "miki_4", "ha_temae_4", "ha_usiro_4", NULL},
    {0, "a_ki_5", "miki_5", "ha_temae_5", "ha_usiro_5", NULL},
    {0, "a_ki_6", "miki_6", "ha_temae_6", "ha_usiro_6", NULL},
    {0, "a_ki_7", "miki_7", "ha_temae_7", "ha_usiro_7", NULL},
    {7, NULL, NULL, NULL, 0, NULL},
};
static KusaAccess bushes_hei_02[] = {
    {0, "a_kusa_1", "kusa_1", NULL},
    {0, "a_kusa_2", "kusa_2", NULL},
    {0, "a_kusa_3", "kusa_3", NULL},
    {0, "a_kusa_4", "kusa_4", NULL},
    {0, "a_kusa_5", "kusa_5", NULL},
    {0, "a_kusa_6", "kusa_6", NULL},
    {0, "a_kusa_7", "kusa_7", NULL},
    {0, "a_kusa_8", "kusa_8", NULL},
    {0, "a_kusa_9", "kusa_9", NULL},
    {0, "a_kusa_10", "kusa_10", NULL},
    {0, "a_kusa_11", "kusa_11", NULL},
    {0, "a_kusa_12", "kusa_12", NULL},
    {0, "a_kusa_13", "kusa_13", NULL},
    {0, "a_kusa_14", "kusa_14", NULL},
    {0, "a_ku_15", "kusa_15", NULL},
    {4, NULL, NULL, NULL},
};
static EVT_BEGIN(shakes_hei_02)
    SET_VALUE(LW(0), PTR(trees_hei_02))
    CALL_CHILD(shake_trees)
    SET_VALUE(LW(0), PTR(bushes_hei_02))
    CALL_CHILD(shake_bushes)
    RETURN
EVT_END()

static TreeAccess trees_hei_04[] = {
    {0, "a_ki_1", "miki_1", "ha_temae", "ha_usiro", NULL},
    {0, "a_ki_2", "miki_2", "ha_temae_2", "ha_usiro_2", NULL},
    {0, "a_ki_3", "miki_3", "ha_temae_3", "ha_usiro_3", NULL},
    {7, NULL, NULL, NULL, 0, NULL},
};
static KusaAccess bushes_hei_04[] = {
    {0, "a_kusa_1", "kusa_1", NULL},
    {0, "a_kusa_2", "kusa_2", NULL},
    {0, "a_kusa_3", "kusa_3", NULL},
    {0, "a_kusa_4", "kusa_4", NULL},
    {0, "a_kisa_5", "kusa_5", NULL},
    {0, "a_kusa_6", "kusa_6", NULL},
    {0, "a_kusa_7", "kusa_7", NULL},
    {0, "a_kusa_9", "kusa_9", NULL},
    {0, "a_kusa_10", "kusa_10", NULL},
    {0, "a_kusa_11", "kusa_11", NULL},
    {0, "a_kusa_12", "kusa_12", NULL},
    {4, NULL, NULL, NULL},
};
static EVT_BEGIN(shakes_hei_04)
    SET_VALUE(LW(0), PTR(trees_hei_04))
    CALL_CHILD(shake_trees)
    SET_VALUE(LW(0), PTR(bushes_hei_04))
    CALL_CHILD(shake_bushes)
    RETURN
EVT_END()

static TreeAccess trees_win_00[] = {
    {4, "A_tree_01", "S_tree_mki_01", "S_tree_ha01", 0, NULL},
    {4, "A_tree_02", "S_tree_mki_02", "S_tree_ha02", 0, NULL},
    {4, "A_tree_03", "S_tree_mki_03", "S_tree_ha03", 0, NULL},
    {4, "A_tree_04", "S_tree_mki_04", "S_tree_ha04", 0, NULL},
    {4, "A_tree_05", "S_tree_mki_05", "S_tree_ha05", 0, NULL},
    {4, "A_tree_06", "S_tree_mki_06", "S_tree_ha06", 0, NULL},
    {4, "A_tree_07", "S_tree_mki_07", "S_tree_ha07", 0, NULL},
    {4, "A_tree_08", "S_tree_mki_08", "S_tree_ha08", 0, NULL},
    {4, "A_tree_09", "S_tree_mki_09", "S_tree_ha09", 0, NULL},
    {7, NULL, NULL, NULL, 0, NULL},
};
static EVT_BEGIN(shakes_win_00)
    SET_VALUE(LW(0), PTR(trees_win_00))
    CALL_CHILD(shake_trees)
    RETURN
EVT_END()

static KusaAccess bushes_mri_08[] = {
    {1, "A_ueki01", "S_ueki01", NULL},
    {1, "A_ueki02", "S_ueki02", NULL},
    {1, "A_ueki03", "S_ueki03", NULL},
    {1, "A_ueki04", "S_ueki04", NULL},
    {1, "A_ueki05", "S_ueki05", NULL},
    {4, NULL, NULL, NULL},
};
static EVT_BEGIN(shakes_mri_08)
    SET_VALUE(LW(0), PTR(bushes_mri_08))
    CALL_CHILD(shake_bushes)
    RETURN
EVT_END()

static KusaAccess bushes_mri_11[] = {
    {1, "A_ueki03", "S_ueki_03", NULL},
    {1, "A_ueki04", "S_ueki_04", NULL},
    {1, "A_ueki05", "S_ueki_05", NULL},
    {4, NULL, NULL, NULL},
};
static EVT_BEGIN(shakes_mri_11)
    SET_VALUE(LW(0), PTR(bushes_mri_11))
    CALL_CHILD(shake_bushes)
    RETURN
EVT_END()

static TreeAccess trees_muj_03[] = {
    {5, "A_treeA_01", "treeA_01_m", "treeA_01_ha", 0, NULL},
    {5, "A_treeA_02", "treeA_02_m", "treeA_02_ha", 0, NULL},
    {5, "A_treeA_03", "treeA_03_m", "treeA_03_ha", 0, NULL},
    {5, "A_treeA_04", "treeA_04_m", "treeA_04_ha", 0, NULL},
    {7, NULL, NULL, NULL, 0, NULL},
};
static KusaAccess bushes_muj_03[] = {
    {1, "A_kuwa_move_01", "S_kuwa_move_01", NULL},
    {1, "A_kuwa_move_02", "S_kuwa_move_02", NULL},
    {1, "A_kuwa_move_03", "S_kuwa_move_03", NULL},
    {1, "A_kuwa_move_04", "S_kuwa_move_04", NULL},
    {1, "A_kuwa_move_05", "S_kuwa_move_05", NULL},
    {1, "A_kuwa_move_06", "S_kuwa_move_06", NULL},
    {1, "A_kuwa_move_07", "S_kuwa_move_07", NULL},
    {1, "A_kuwa_move_08", "S_kuwa_move_08", NULL},
    {4, NULL, NULL, NULL},
};
static EVT_BEGIN(shakes_muj_03)
    SET_VALUE(LW(0), PTR(trees_muj_03))
    CALL_CHILD(shake_trees)
    SET_VALUE(LW(0), PTR(bushes_muj_03))
    CALL_CHILD(shake_bushes)
    RETURN
EVT_END()

static TreeAccess trees_muj_05[] = {
    {5, "A_treeA_01", "treeA_01_m", "treeA_01_ha", 0, NULL},
    {5, "A_treeA_02", "treeA_02_m", "treeA_02_ha", 0, NULL},
    {5, "A_treeA_03", "treeA_03_m", "treeA_03_ha", 0, NULL},
    {5, "A_treeA_04", "treeA_04_m", "treeA_04_ha", 0, NULL},
    {5, "A_treeB_03", "treeB_03_m", "treeB_03_ha", 0, NULL},
    {7, NULL, NULL, NULL, 0, NULL},
};
static KusaAccess bushes_muj_05[] = {
    {1, "A_kuwa_move_01", "S_kuwa_move_01", NULL},
    {1, "A_kuwa_move_02", "S_kuwa_move_02", NULL},
    {1, "A_kuwa_move_03", "S_kuwa_move_03", NULL},
    {1, "A_kuwa_move_04", "S_kuwa_move_04", NULL},
    {1, "A_kuwa_move_05", "S_kuwa_move_05", NULL},
    {1, "A_kuwa_move_06", "S_kuwa_move_06", NULL},
    {1, "A_kuwa_move_07", "S_kuwa_move_07", NULL},
    {4, NULL, NULL, NULL},
};
static EVT_BEGIN(shakes_muj_05)
    SET_VALUE(LW(0), PTR(trees_muj_05))
    CALL_CHILD(shake_trees)
    SET_VALUE(LW(0), PTR(bushes_muj_05))
    CALL_CHILD(shake_bushes)
    CALL(evt_run_case_evt, CASE_COND_HAMMER, 1, STRING("A_ki_02_01"), 0, PTR(shake_palm), 0)
    RETURN
EVT_END()

static TreeAccess trees_gra_00[] = {
    {2, "A_ki_1", "S_gra00_ki", NULL, 0, NULL},
    {7, NULL, NULL, NULL, 0, NULL},
};
static EVT_BEGIN(shakes_gra_00)
    SET_VALUE(LW(0), PTR(trees_gra_00))
    CALL_CHILD(shake_trees)
    RETURN
EVT_END()

static TreeAccess trees_usu_01[] = {
    {2, "A_ki_1", "S_usu01_ki01", NULL, 0, NULL},
    {2, "A_ki_2", "S_usu01_ki02", NULL, 0, NULL},
    {2, "A_ki_3", "S_usu01_ki03", NULL, 0, NULL},
    {2, "A_ki_4", "S_usu01_ki05", NULL, 0, NULL},
    {7, NULL, NULL, NULL, 0, NULL},
};
static EVT_BEGIN(shakes_usu_01)
    SET_VALUE(LW(0), PTR(trees_usu_01))
    CALL_CHILD(shake_trees)
    RETURN
EVT_END()

static TreeAccess trees_bom_03[] = {
    {3, "A_ki1", "S_ki_1", "S_ha_1", 0, NULL},
    {3, "A_ki2", "S_ki_2", "S_ha_2", 0, NULL},
    {3, "A_ki3", "S_ki_3", "S_ha_3", 0, NULL},
    {7, NULL, NULL, NULL, 0, NULL},
};
static EVT_BEGIN(shakes_bom_03)
    SET_VALUE(LW(0), PTR(trees_bom_03))
    CALL_CHILD(shake_trees)
    RETURN
EVT_END()

static const struct {
    const char* room;
    const EvtWord* shakes;
} kRooms[] = {
    {"hei_02", shakes_hei_02},
    {"hei_04", shakes_hei_04},
    {"win_00", shakes_win_00},
    {"mri_08", shakes_mri_08},
    {"mri_11", shakes_mri_11},
    {"muj_03", shakes_muj_03},
    {"muj_05", shakes_muj_05},
    {"gra_00", shakes_gra_00},
    {"usu_01", shakes_usu_01},
    {"bom_03", shakes_bom_03},
};

const void* portRoomShakes(const char* room) {
    size_t i;
    for (i = 0; room != NULL && i < sizeof(kRooms) / sizeof(kRooms[0]); i++) {
        if (strcmp(kRooms[i].room, room) == 0) {
            return kRooms[i].shakes;
        }
    }
    return NULL;
}
