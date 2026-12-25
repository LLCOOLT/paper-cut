"""What the scripts don't say and a drive needs to know: which move a thing in a room answers to (from the C code that
places it), and rooms whose parts aren't joined for a Mario without the way between them (from the rooms themselves, by
hand: the collision is on the disc). Each line added here is one a drive stumbled over; the reason stands beside it."""

# a script started by evt_run_case_evt: its condition (casedrv.h)
CASE = {14: ("Progressive Hammer", 1), 15: ("Bobbery", 1)}
# things placed by a C function
THING = {
    "evt_mobj_tornadoswitch_blue": ("Progressive Boots", 1), "evt_mobj_breaking_floor": ("Progressive Boots", 1),
    "evt_mobj_breaking_rock": ("Bobbery", 1), "evt_cloud_ent": ("Flurrie", 1), "evt_mri_cloud_ent": ("Flurrie", 1),
    "evt_las_cloud_ent": ("Flurrie", 1), "evt_iri_16_cloud_ent": ("Flurrie", 1),
}
# the big blocks by the model they are placed with: yellow, stone and metal
BLOCK = {"MOBJ_Lv1": ("Progressive Hammer", 1), "MOBJ_Lv2": ("Progressive Hammer", 2), "MOBJ_Lv3": ("Progressive Hammer", 2)}

# room: {door or thing: the entrances it can be reached from}
PARTS = {
    # the peep hole is in the ceiling's duct: only a Mario who fell in from the storage room is there (tou_05.c 1425-1497)
    "tou_05": {"a_nozoki": {"fall"}, "w_bero": {"w_bero"}, "n_bero": {"n_bero", "w_bero", ""}},
    # the restroom's pipe is behind its stall's door, "OCCUPIED!" before the title match (tou_08.c evt_toile_door). From 157
    # until the title is won Mario could go in from the room as well: not walked, only the back rooms he came from are there
    "tou_08": {"dokan": {"dokan"}},
    # the top floor's two bridges (y 900) between gon_08's door and the stairwell's top
    "gon_04": {"mobj_hashi0": {"e_bero_3", "w_bero_2"}, "mobj_hashi1": {"e_bero_3", "w_bero_2"},
               "e_bero_3": {"e_bero_3", "w_bero_2"}, "w_bero_2": {"e_bero_3", "w_bero_2"}},
    # the stairwell's upper half (y 1900) is joined to the lower one only through gon_08 and gon_09
    "gon_05": {k: {"w_bero_4", "w_bero_5"} for k in ("w_bero_4", "w_bero_5", "mobj_lock01")},
}

# People the room's data on the disc keeps out of sight until a script places them: (room, name). Read by hand; a talk that
# lowers the story is how the drive shows one is missing here (it lists those).
AWAY = {
    ("hei_01", "ノコタロウ"),  # Koops: nokotaro_nakama places him, at 32 with both stones used
}

# things that stand behind something another script opens: (room, thing) -> the saved flag that says it is open
BEHIND = {
    ("muj_05", "A_dkr_iwa_02_oku_01"): "GSWF_MUJ05_SKULL_GEM_PLACED",  # the crack lies under Skull Rock's stone lids
}
