#!/usr/bin/env python3
"""Writes the upgrade test's scenarios (tests/port/testpass/upgrade_*.json, group "upgrade"): a player on 0.5.1
who installs this release keeps everything, and can go back.

  python tools/port/gen_upgrade_rows.py

The rows, in run order (each starts from the one before's user folder, "user_from"):
  upgrade_051_make_1..5   on the 0.5.1 reference build (tree "ref051": $TTYD_REF051_TREE, else ttyd-port-ref051
                          beside this checkout): a player's folder as 0.5.1 writes it. A new file (file 1, saved at
                          Rogueport's plaza Save Block), three later story points (files 2-4, each a full-run
                          checkpoint loaded and saved by 0.5.1), settings changed across every tab (keys, pad
                          buttons, look, sound, rules, the remake's changes, two settings 0.6.0 cut), mods (a
                          disc-tree mod, a texture pack mod, a text mod, a Lua mod turned off with its options, a
                          language pack in use, loose textures), online's name and server, Archipelago and
                          randomizer files, a photo, and whatever 0.5.1 keeps of its own (stats, achievements,
                          the save library, backups)
  upgrade_060_files       this release on that folder, as a player starts it (no house Labs): the file select,
                          file 1 loaded at its place and saved again; the settings as read (settings_dump.txt)
  upgrade_060_slot2..4    this release loads files 2-4 from the 0.5.1 card: each at its place and story (load only:
                          chained so that upgrade_check runs after them)
  upgrade_051_back        the 0.5.1 build again on the folder this release wrote (going back): file 1 loads
  upgrade_check           tools/port/upgrade_compare.py over every row above: nothing lost (files, mods, their
                          order and switches, settings by value), each file where 0.5.1 left it, and back again

tests/port/upgrade/0.5.1/user is the planted part (mods, online.txt, archipelago.json, randomizer.json): files
in the form 0.5.1 writes them, which its runs here then read and keep. Everything else is 0.5.1's own writing.

The same from 0.7.0 (rows_070; the released zip, tree "ref070": $TTYD_REF070_TREE), on upgrade070_make's folder:
  upgrade070_story, _file2     0.7.0 saves a chapter 7 file (badges worn, partner ranks, stored items) and a chapter 2
                               file, and two Wardrobe looks, one as Luigi
  upgrade070_open, _open2      this release opens both files and saves
  upgrade070_new               its own things used there: Legend, Merluvlee's hints, the Star Finder badge
  upgrade070_back, _again      0.7.0 again (a fight, a save), then this release again
  upgrade070_check             tools/port/upgrade070_compare.py: files, settings, saves, looks, achievements, online
  upgrade070_legend_*          a file begun on Legend, opened by 0.7.0 and then here
  upgrade070_classic*          0.7.0's default setup, nothing changed, opened here
  upgrade070_story_setup*, _console*   the same on the Story rules, and with Console-accurate mode on
  upgrade070_playtest_open     a 0.7.1 playtest's folder: nothing put in place
  (setup_update_070: every setup, against the settings 0.7.0 had, without the 0.7.0 build)
"""
import json
import os

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "tests", "port", "testpass")
GROUPS = ["upgrade"]

# Settings changed from 0.5.1's defaults in every part of the page (0.5.1's table: settings_table on the ref051
# tree). Values a later row checks by value in this release and back in 0.5.1. Left out: those that move Mario
# or time the scripted menus (walk boost, run speed, skip scenes, text speed), the window and the backend.
SETTINGS = {
    # the fixed fields
    "ff_speed": 5, "volume": 80, "rumble_strength": 60, "overlay_clock": 1, "tex_filter": 1, "ac_cue": 1,
    "touch_opacity": 70, "touch_size": 130, "mute_unfocused": 1,
    # keys and buttons
    "bind_photo_key": 21, "bind_photo_key2": 30, "bind_quick_swap_pad": 9, "bind_screenshot_key": 70,
    "bind_rewind_pad": 12, "key2_a": 4, "pad2_b_p1": 3, "bind_digital_triggers_p1": 1, "menu_swap_confirm": 1,
    # look
    "colorblind": 2, "colorblind_strength": 70, "bloom": 2, "button_prompts": 3, "hud_theme": 3, "aspect_ratio": 2,
    "hud_scale": 110, "text_scale": 120, "paper_shadows": 1, "paper_edges": 1, "cosmetic_cap": 3,
    "cosmetic_cap_rgb": 1193046, "cosmetic_partner": 5, "costume": 2, "page_turn": 2, "input_display": 1,
    "supersample": 1, "lod_bias": 2, "texture_pack_memory": 2,
    # sound
    "sfx_volume": 70, "music_volume": 60, "ambience_volume": 40, "pm64_music": 1, "music_shuffle": 1,
    # play and rules
    "captions": 1, "speedrun_timer": 2, "autosave": 2, "battle_speed": 1, "battle_grades": 1, "enemy_variants": 1,
    "battle_recap": 2, "quick_swap": 1, "bigger_bag": 1, "partner_revive": 1, "difficulty": 2,
    "difficulty_enemy_hp": 150, "ac_attack_assist": 2, "fast_battle_menus": 1, "fast_travel": 1, "coin_multiplier": 2,
    "walk_boost_speed": 177, "collectible_tracker": 2, "jukebox": 1, "rules_lottery": 1, "less_flashing": 1,
    "remake_pipe_a": 1, "remake_warp_pipes": 1, "rewind": 1, "rewind_seconds": 20, "save_backups": 8,
    "remix_seed": 4242, "paper_tower_seed": 777, "new_game_plus_from": 2, "crowd_cooldown": 40, "directors_cut": 1,
    "tts": 1, "tts_rate": 2, "fun_big_heads": 1, "mouse_camera_speed": 7, "menu_speed": 2, "launcher_style": 1,
    "interp_replay": 1, "luigi_high_jump": 0,
    # online (Direct connection: a 0.5.1 setting that 0.6.0 put behind an Experimental switch)
    "online_direct": 1,
    # cut in 0.6.0 (Paper-thin, Luigi's voice for Mario): kept in the file for a player who goes back
    "fun_paper_thin": 1, "fun_luigi_voice": 1,
    # the menus in a language pack's language (pseudo_ru; Russian is built in from 0.6.0): 1 + 6 built-in
    # languages + the first pack, and the pack by its code ("ru", tr.cpp's codeKey)
    "menu_language": 7, "menu_language_pack": 1213488161,
}
# set by the last 0.5.1 row: they change how Mario looks and moves, so not before the scripted saves
LATE_SETTINGS = {"playable_luigi": 1}

CARD = "USA/Card A/01-G8ME-mariost_save_file.gci"
# files 2-4: full-run checkpoints (tests/port/full_run/checkpoints), each loaded and saved by 0.5.1
STORY_FILES = [(2, "06_petalburg"), (3, "40_glitzville"), (4, "77_station")]
WHERE = r"^\[input\] where: map '\w+', Mario at"
SAVE_BLOCK = ["wait 60", "hold right 90", "hold up 45", "press a", "wait 300", "press a", "wait 200", "press a",
              "wait 200", "press a", "wait 200", "shot b1_prompt", "press a", "wait 200", "press a", "wait 300",
              "shot b2_saving", "press a", "wait 400", "shot b3_saved", "press a", "wait 200", "press a", "wait 200",
              "shot b4_done"]


def row(name, desc, **kw):
    s = {"desc": desc, "groups": GROUPS, "versions": ["us"]}
    s.update(kw)
    return name, s


def rows():
    out = []
    out.append(row(
        "upgrade_051_make_1",
        "upgrade, 0.5.1 side: the 0.5.1 reference build (tree ref051) on a fresh folder with the planted mods, "
        "online, Archipelago and randomizer files (tests/port/upgrade/0.5.1/user) and settings changed across "
        "every tab: creates the card and a new file 1, saved at name entry (save_new_file.txt)",
        tree="ref051",
        user_files=["tests/port/upgrade/0.5.1/user/", "examples/mods/hello-text>mods/hello-text",
                    "examples/mods/lua-crowded-fields>mods/lua-crowded-fields",
                    "tests/port/langpack/pseudo_ru>mods/pseudo_ru"],
        settings=SETTINGS,
        env={"TTYD_LABS": None},
        input="tests/port/input/save_new_file.txt",
        expect_shots=["s2_created", "s5_saved", "s5_prologue"],
        log_must=[r"mods: test\.upgrade-overlay 1\.0: 1 files", r"mods: test\.upgrade-texpack 1\.0: 0 files, 1 textures",
                  r"mods: dev\.ttyd\.hello-text 1\.0: "],
        log_must_not=[r"mods: dev\.ttyd\.lua-crowded-fields 1\.0: "],
        timeout=300))
    out.append(row(
        "upgrade_051_make_2",
        "upgrade, 0.5.1 side: file 1 taken to Rogueport's plaza and saved at its Save Block; a photo taken "
        "(the player's screenshot, Photos)",
        tree="ref051", user_from="upgrade_051_make_1",
        env={"TTYD_LABS": None, "TTYD_MAP": "gor_01", "TTYD_EXIT_FRAMES": 60, "TTYD_USER_SHOT": "200"},
        input=SAVE_BLOCK + ["wait 60", "where", "end"],
        expect_shots=["b3_saved", "b4_done"],
        log_must=[WHERE.replace(r"\w+", "gor_01", 1)],
        timeout=300))
    prev = "upgrade_051_make_2"
    for slot, seg in STORY_FILES:
        name = f"upgrade_051_make_{slot + 1}"
        last = slot == STORY_FILES[-1][0]
        s = dict(
            tree="ref051", user_from=prev,
            user_gen=[{"script": "tools/port/full_run_card.py", "args": [seg], "dest": "start.gci"}],
            env={"TTYD_LABS": None, "TTYD_LOAD_SAVE": "{out}/user/start.gci", "TTYD_LOAD_SAVE_SLOT": str(slot - 1),
                 "TTYD_AUTO_TEXT": "1", "TTYD_EXIT_FRAMES": 3000},
            input=["wait_seq 2 3000", "press_until_control b 1500", "wait 60", "where", "save", "wait 60",
                   "shot saved", "end"],
            expect_shots=["saved"],
            log_must=[r"\[warp\] save start\.gci", WHERE],
            timeout=300)
        if last:
            s["settings"] = LATE_SETTINGS
        out.append(row(name, f"upgrade, 0.5.1 side: the full run's {seg} checkpoint loaded as file {slot} and saved "
                       "there by 0.5.1 (input save: as a Save Block does)" + ("; Play as Luigi set" if last else ""),
                       **s))
        prev = name
    made = prev
    out.append(row(
        "upgrade_060_files",
        "upgrade: this release starts on the folder 0.5.1 wrote (no house Labs: as a player's), the title, the file "
        "select with 0.5.1's four files, file 1 loaded at Rogueport's plaza and saved again; the settings as this "
        "release reads them (settings_dump.txt) for upgrade_check",
        user_from=made,
        env={"TTYD_LABS": None, "TTYD_SETTINGS_DUMP": "{out}/settings_dump.txt", "TTYD_SETTINGS_SAVE_AT_END": "1"},
        input=["press_until_seq a 1 4800", "press_until_seq start 6 1200", "wait 600", "shot l1_files",
               "press a", "wait 300", "shot l1_list", "press_until_map a gor_01 3000", "wait 300", "shot l2_loaded", "where", "save", "wait 120", "end"],
        expect_shots=["l1_files", "l1_list", "l2_loaded"],
        log_must=[WHERE.replace(r"\w+", "gor_01", 1), r"mods: test\.upgrade-overlay 1\.0: 1 files",
                  r"mods: test\.upgrade-texpack 1\.0: 0 files, 1 textures", r"mods: dev\.ttyd\.hello-text 1\.0: "],
        log_must_not=[r"mods: dev\.ttyd\.lua-crowded-fields 1\.0: "],
        file_must={"settings_dump.txt": [r"^\w+\tonline_direct\t1\t"]},
        timeout=300))
    prev = "upgrade_060_files"
    for slot, seg in STORY_FILES:
        out.append(row(
            f"upgrade_060_slot{slot}",
            f"upgrade: this release loads file {slot} of 0.5.1's card ({seg}, saved by 0.5.1): at the place and "
            "story 0.5.1 saved it (upgrade_check compares the where lines)",
            user_from=prev,
            # (the save warp loads a card's first valid file: file N taken out of 0.5.1's card on its own)
            user_gen=[{"script": "tools/port/mp_card.py", "dest": f"file{slot}.gci",
                       "args": ["@" + CARD, "--slot", str(slot - 1), "--region", "{version}"]}],
            env={"TTYD_LABS": None, "TTYD_LOAD_SAVE": f"{{out}}/user/file{slot}.gci", "TTYD_LOAD_SAVE_SLOT": str(slot - 1),
                 "TTYD_AUTO_TEXT": "1", "TTYD_EXIT_FRAMES": 3000},
            input=["wait_seq 2 3000", "press_until_control b 1500", "wait 60", "where", "shot loaded", "end"],
            expect_shots=["loaded"],
            log_must=[WHERE, rf"\[warp\] save file{slot}\.gci"],
            timeout=300))
        prev = f"upgrade_060_slot{slot}"
    out.append(row(
        "upgrade_051_back",
        "upgrade, going back: the 0.5.1 build on the folder this release wrote (upgrade_060_files: its settings, "
        "file 1 saved again by it): the file select, file 1 loads at Rogueport's plaza; the settings as 0.5.1 reads "
        "them (settings_dump.txt) for upgrade_check",
        tree="ref051", user_from=prev,
        env={"TTYD_LABS": None, "TTYD_SETTINGS_DUMP": "{out}/settings_dump.txt"},
        input=["press_until_seq a 1 4800", "press_until_seq start 6 1200", "wait 600", "shot l1_files",
               "press a", "wait 300", "shot l1_list", "press_until_map a gor_01 3000", "wait 300", "shot l2_loaded", "where", "end"],
        expect_shots=["l1_files", "l1_list", "l2_loaded"],
        log_must=[WHERE.replace(r"\w+", "gor_01", 1)],
        timeout=300))
    after = ["upgrade_051_make_%d" % (s + 1) for s, _ in STORY_FILES] + \
            ["upgrade_060_slot%d" % s for s, _ in STORY_FILES] + ["upgrade_051_back"]
    out.append(row(
        "upgrade_check",
        "upgrade: tools/port/upgrade_compare.py over the rows above (upgrade_compare.txt): every file 0.5.1 wrote is "
        "still there after this release ran (mods, their order, switches and options, online, Archipelago, the "
        "randomizer, photos, stats, achievements, the card), every setting kept by value (or migrated), files 1-4 "
        "where 0.5.1 saved them, and 0.5.1 again reads what this release wrote",
        backend="headless", user_from="upgrade_051_back",
        user_gen=[{"script": "tools/port/upgrade_compare.py", "dest": "upgrade_compare.txt",
                   "args": ["{repo}/local-docs/testpass/{run}", "{version}", "{tree}"]}],
        env={"TTYD_MAP": "gor_01", "TTYD_EXIT_FRAMES": 30},
        file_must={"user/upgrade_compare.txt": [r"^RESULT ok$"]},
        file_must_not={"user/upgrade_compare.txt": [r"^FAIL "]},
        timeout=120))
    return out


# --- from 0.7.0 ---------------------------------------------------------------------------------------------------

# the same for a player on 0.7.0 (tree "ref070": the released Windows zip, so offscreen only), from the folder of
# upgrade070_make (0.7.0 with the planted files and settings on every tab, a new file 1; upgrade070_files opens it).
# Its online settings changed too, and its menus back in English (the scripts go by the Wardrobe rows' names)
SETTINGS_070 = {"online_lan_show": 1, "online_quality_icon": 2, "coop_pings": 0, "coop_camera": 1, "menu_language": 0,
                "menu_language_pack": 0,
                # (the house's mark of this release's own step: not in a folder 0.7.0 made)
                "pm64_boss_music_071": None}
LOOK_CLOSE = ["dev wait 16", "dev ifnot menu closed then key b 4"] * 4 + ["dev wait 30", "dev expect menu closed"]


def wardrobe(*steps):
    """the Start menu's Wardrobe opened, steps, closed"""
    return ["dev until settled 3000", "dev key start 4", "dev until menu 120", "dev wait 40"] + \
           ["dev ifnot tab=wardrobe then key right 4", "dev wait 16"] * 10 + \
           ["dev expect tab=wardrobe", "dev key a 4", "dev wait 60"] + list(steps) + LOOK_CLOSE


def to_row(name, key="down"):
    return [f"dev ifnot wrow={name} then key {key} 4", "dev wait 8"] * 24 + [f"dev expect wrow={name}"]


# this release's own choices, set on 0.7.0's folder before going back: 0.7.0 keeps the ones it doesn't know in the file
# (Difficulty is each file's own: set from its row, in play)
SETTINGS_071 = {"rules_legend_rank": 1, "tattle_counts": 0, "shop_ledger": 0, "battle_speed_guard": 0}
OPEN_FILE_1 = ["press_until_seq a 1 4800", "press_until_seq start 6 1200", "wait 600", "shot l1_files", "press a",
               "wait 300", "shot l1_list", "press_until_map a gor_04 3000", "wait 300", "press_until_control b 1500",
               "wait 30"]
AT_GOR_04 = WHERE.replace(r"\w+", "gor_04", 1)


def rows_070():
    out = []

    def add(name, desc, **kw):
        name, s = row(name, desc, **kw)
        s["groups"] = GROUPS + ["upgrade070"]
        s.setdefault("timeout", 500)
        s["env"] = {"TTYD_LABS": None, **s.get("env", {})}
        out.append((name, s))

    dump = {"TTYD_SETTINGS_DUMP": "{out}/settings_dump.txt"}
    play = {"TTYD_AUTO_TEXT": "1", "TTYD_EXIT_FRAMES": 14000}
    add("upgrade070_story",
        "upgrade, 0.7.0 side: a chapter 7 file (77e_ultra_hammer with a normal player's badges worn, partners at "
        "Super and Ultra rank and items) loaded as file 1; badges given, items stored, a badge loadout kept, a look "
        "saved in the Wardrobe; saved there by 0.7.0",
        tree="ref070", user_from="upgrade070_make", settings=SETTINGS_070,
        user_gen=[{"script": "tools/port/full_run_card.py", "args": ["77e_ultra_hammer", "--kit"], "dest": "start.gci"}],
        env=dict(play, TTYD_LOAD_SAVE="{out}/user/start.gci", TTYD_LOAD_SAVE_SLOT="0"),
        input=["wait_seq 2 3000", "press_until_control b 1500", "wait 60", "give 265", "give 270", "keep 130",
               "keep 131", "coins 777", "loadout_store 1"] +
        wardrobe(*to_row("Save_this_look"), "dev key a 4", "dev wait 40", "shot look_saved") +
        ["dev until settled 600", "wait 60", "where", "save", "wait 200", "shot saved", "end"],
        expect_shots=["look_saved", "saved"],
        log_must=[AT_GOR_04, r"^\[wardrobe\] look 1 saved: Look 1 "])
    add("upgrade070_file2",
        "upgrade, 0.7.0 side: the full run's 23_great_tree checkpoint loaded as file 2 and saved there by 0.7.0; "
        "Play as Luigi set, a second look saved with him; the settings as 0.7.0 has them (settings_dump.txt)",
        tree="ref070", user_from="upgrade070_story", settings=LATE_SETTINGS,
        user_gen=[{"script": "tools/port/full_run_card.py", "args": ["23_great_tree"], "dest": "start.gci"}],
        env=dict(play, TTYD_LOAD_SAVE="{out}/user/start.gci", TTYD_LOAD_SAVE_SLOT="1", **dump),
        input=["wait_seq 2 3000", "press_until_control b 1500", "wait 60"] +
        wardrobe(*to_row("Save_this_look"), "dev key a 4", "dev wait 40", "shot look_saved") +
        ["dev until settled 600", "wait 60", "where", "save", "wait 200", "shot saved", "end"],
        expect_shots=["look_saved", "saved"],
        log_must=[WHERE, r"^\[wardrobe\] look 2 saved: Look 2 \(pick 1"])
    add("upgrade070_open",
        "upgrade: this release starts on the folder 0.7.0 wrote (as a player's: no house Labs): the title, the file "
        "select, file 1 loaded where 0.7.0 saved it and saved again; the settings as this release reads them "
        "(settings_dump.txt) for upgrade070_check",
        user_from="upgrade070_file2",
        env=dict(play, TTYD_SETTINGS_SAVE_AT_END="1", **dump),
        input=OPEN_FILE_1 + ["shot l2_loaded", "where", "save", "wait 200", "end"],
        expect_shots=["l1_files", "l1_list", "l2_loaded"],
        log_must=[AT_GOR_04])
    add("upgrade070_open2",
        "upgrade: this release loads file 2 of 0.7.0's card where 0.7.0 saved it",
        user_from="upgrade070_open",
        user_gen=[{"script": "tools/port/mp_card.py", "dest": "file2.gci",
                   "args": ["@" + CARD, "--slot", "1", "--region", "{version}"]}],
        env=dict(play, TTYD_LOAD_SAVE="{out}/user/file2.gci", TTYD_LOAD_SAVE_SLOT="1"),
        input=["wait_seq 2 3000", "press_until_control b 1500", "wait 60", "where", "shot loaded", "end"],
        expect_shots=["loaded"], log_must=[WHERE, r"\[warp\] save file2\.gci"])
    add("upgrade070_new",
        "upgrade: what only this release has, used on 0.7.0's folder: file 1 with both of 0.7.0's looks worn from "
        "the Wardrobe, Difficulty at Legend, a partner at Legend rank, Merluvlee's hints told, the Star Finder badge "
        "worn; saved",
        user_from="upgrade070_open2", settings=SETTINGS_071,
        env=dict(play, TTYD_STAR_FINDER="wear", TTYD_HINT_LOG="sp:0,1,2;sh:0",
                 TTYD_PAUSE_ROW="Adventure/Difficulty and battle rules/Difficulty", TTYD_SETTINGS_SAVE_AT_END="1", **dump),
        input=OPEN_FILE_1 +
        wardrobe(*to_row("Look"), "dev key right 4", "dev wait 60", "shot look_a", "dev key right 4",
                 "dev wait 60", "shot look_b", "dev key left 4", "dev wait 60") +
        ["dev until settled 600", "wait 60", "press start", "wait 60", "press_until_tab right settings 600", "wait 20",
         "press a", "wait 90", "press a", "wait 40", "press right", "wait 12", "press right", "wait 40",
         "shot difficulty", "back", "wait 30", "back", "wait 30", "back", "wait 30", "back", "wait 90",
         "press_until_control b 600", "wait 30", "flag 8162", "shot field", "where", "save", "wait 200", "end"],
        expect_shots=["look_a", "look_b", "difficulty", "field"],
        log_must=[AT_GOR_04, r"^\[wardrobe\] look 1 worn: Look 1", r"^\[wardrobe\] look 2 worn: Look 2",
                  r"^\[star finder\] test: the badge put on$", r"^\[hints\] saved: 3 star piece, 1 shine sprite hints$",
                  r"^\[undo\] noted: difficulty 3 -> 4$"])
    add("upgrade070_back",
        "upgrade, going back: 0.7.0 on the folder this release wrote (a Legend setting, a Legend rank, hints, the "
        "Star Finder badge worn): the file select, file 1 loads where it was saved, its badge page opens, a fight is "
        "won and it saves again; the settings as 0.7.0 reads them",
        tree="ref070", user_from="upgrade070_new",
        env=dict(play, TTYD_AUTO_BATTLE="1", TTYD_GOD="1", TTYD_SETTINGS_SAVE_AT_END="1", **dump),
        input=OPEN_FILE_1 + ["shot l2_loaded", "where", "press_until_menu start 600", "press_until_tab right badges 600",
                             "press a", "wait 60", "shot badges", "press b", "wait 40", "press b", "wait 40", "press b",
                             "press_until_control b 600", "wait 30", "battle 1", "wait 120", "wait_battle 9000",
                             "press_until_control b 1500", "wait 60", "shot after_battle", "save", "wait 200", "end"],
        expect_shots=["l1_files", "l1_list", "l2_loaded", "badges", "after_battle"],
        log_must=[AT_GOR_04])
    add("upgrade070_again",
        "upgrade: and this release again on what 0.7.0 saved over it: file 1 loads",
        user_from="upgrade070_back",
        env=dict(play, TTYD_SETTINGS_SAVE_AT_END="1", **dump),
        input=OPEN_FILE_1 + ["shot l2_loaded", "where", "save", "wait 200", "end"],
        expect_shots=["l2_loaded"], log_must=[AT_GOR_04])
    add("upgrade070_legend_back",
        "upgrade, going back: 0.7.0 on a file begun on Legend by this release (legend_mark_begin): file 1 loads at the "
        "prologue and saves; Difficulty reads Custom (3)",
        tree="ref070", user_from="legend_mark_begin", env=dict(play, TTYD_SETTINGS_SAVE_AT_END="1", **dump),
        input=OPEN_FILE_1[:7] + ["press_until_map a aaa_00 3000", "wait 600", "shot l2_loaded", "where", "save",
                                 "wait 200", "end"],
        expect_shots=["l1_files", "l2_loaded"], log_must=[WHERE.replace(r"\w+", "aaa_00", 1)],
        file_must={"settings_dump.txt": [r"^\w+\tdifficulty\t3\t"]})
    add("upgrade070_legend_again",
        "upgrade: and this release again on it: file 1 loads; 0.7.0 dropped its Legend mark, Difficulty stays Custom",
        user_from="upgrade070_legend_back", env=dict(play, **dump),
        input=OPEN_FILE_1[:7] + ["press_until_map a aaa_00 3000", "wait 600", "shot l2_loaded", "where", "end"],
        expect_shots=["l1_files", "l2_loaded"],
        log_must=[WHERE.replace(r"\w+", "aaa_00", 1), r"^\[legend\] file 1 at story \d+: Legend off, the mark 0$"],
        file_must={"settings_dump.txt": [r"^\w+\tdifficulty\t3\t"]})
    add("upgrade070_classic",
        "upgrade, 0.7.0 side: a new player's first start of 0.7.0, its default setup (Classic+: Faster text outside "
        "battle on) and nothing changed: a new file 1, saved at name entry",
        tree="ref070", fresh_install=True, env=dict(TTYD_SETUP_BASELINE=None, **dump),
        input="tests/port/input/save_new_file.txt", expect_shots=["s2_created", "s5_saved", "s5_prologue"],
        log_must=[r"^\[setup\] new install: the default setup"])
    add("upgrade070_classic_open",
        "upgrade: this release on that folder: file 1 loads; the setup still reads Classic+, the Champion's pass (new, on "
        "by default, off in Classic+) is off, and Faster text outside battle is back to the game's speed, once (#136)",
        # (Pixls join from their bosses, a player's default: the house's 0 is for the older rows)
        user_from="upgrade070_classic", settings={"spm_pixl_join": 1}, env=dict(play, TTYD_SETUP_BASELINE=None, TTYD_SETTINGS_SAVE_AT_END="1", TTYD_PRESETS_TEST="show", **dump),
        input=OPEN_FILE_1[:7] + ["press_until_map a aaa_00 3000", "wait 600", "shot l2_loaded", "where", "save",
                                 "wait 200", "end"],
        expect_shots=["l1_files", "l2_loaded"],
        log_must=[WHERE.replace(r"\w+", "aaa_00", 1), r"^\[setup\] 0\.7\.0's Classic\+: Faster text outside battle off",
                  r"^\[setup\] 0\.7\.0's Classic\+, Original: new settings as it has them: glitz_champ_pass=0$",
                  r"^\[setup\] shown: Classic\+, Original \(0 differ"],
        file_must={"settings_dump.txt": [r"^\w+\tfast_field_text\t0\t", r"^\w+\tglitz_champ_pass\t0\t"]})
    start = dict(TTYD_SETUP_BASELINE=None, TTYD_PRESETS_TEST="show", TTYD_MAP="gor_01", TTYD_STORY="405",
                 TTYD_EXIT_FRAMES=400)
    add("upgrade070_story_setup",
        "upgrade, 0.7.0 side: a first start of 0.7.0 with its Story setup put in place (Classic+, Story rules)",
        tree="ref070", fresh_install=True, env=dict(start, TTYD_SETUP_USE="plus,story,", **dump),
        log_must=[r"^\[setup\] shown: Classic\+, Story \(0 differ"], timeout=300)
    add("upgrade070_story_setup_open",
        "upgrade: this release on that folder: it still reads Classic+, Story, with the Champion's pass off and the "
        "remake's rules new in 0.7.1 on with the rest",
        user_from="upgrade070_story_setup", settings={"spm_pixl_join": 1}, env=dict(start, **dump),
        log_must=[r"^\[setup\] shown: Classic\+, Story \(0 differ"],
        file_must={"settings_dump.txt": [r"^\w+\tglitz_champ_pass\t0\t", r"^\w+\trules_hints_once\t1\t"]}, timeout=300)
    add("upgrade070_playtest_open",
        "upgrade: the folder 0.7.0 left on Classic+, started since by a 0.7.1 playtest (its marks) with the Champion's "
        "pass on: left on",
        user_from="upgrade070_classic", env=dict(start, **dump),
        settings={"spm_pixl_join": 1, "field_text_071": 1, "pm64_boss_music_071": 1, "remake_rules_071": 1},
        log_must=[r"^\[setup\] away: glitz_champ_pass "], log_must_not=[r"new settings as it has them"],
        file_must={"settings_dump.txt": [r"^\w+\tglitz_champ_pass\t1\t"]}, timeout=300)
    add("upgrade070_console",
        "upgrade, 0.7.0 side: Console-accurate mode turned on over Classic+ (the settings kept in console_accurate.txt)",
        tree="ref070", user_from="upgrade070_classic", settings={"spm_pixl_join": 1, "console_accurate": 1},
        env=dict(start, TTYD_EXIT_FRAMES=1500, **dump), file_must={"user/console_accurate.txt": [r"^fast_field_text=1$"]},
        timeout=300)
    add("upgrade070_console_open",
        "upgrade: this release on that folder: the mode still on, everything at the original's; turned off on the "
        "settings page, the kept settings come back as Classic+ (the Champion's pass and Faster text off)",
        user_from="upgrade070_console",
        env=dict(start, TTYD_EXIT_FRAMES=9000, TTYD_AUTO_TEXT="1", TTYD_SETTINGS_SEARCH="Console-accurate mode",
                 TTYD_SETTINGS_FOCUS="Console-accurate mode", **dump),
        input=["wait 240", "press_until_control b 1500", "wait 30", "dev pad 1 attach", "dev wait 60", "key F1 4",
               "wait 90", "shot 01_row", "dev pad 1 south 2", "dev wait 20", "wait 30", "shot 02_off", "key Escape 4",
               "wait 60", "end"],
        expect_shots=["01_row", "02_off"],
        log_must=[r"^\[console\] console-accurate mode off: the kept settings back",
                  r"^\[setup\] 0\.7\.0's Classic\+, Original: new settings as it has them: glitz_champ_pass=0$"],
        file_must={"settings_dump.txt": [r"^\w+\tfast_field_text\t0\t", r"^\w+\tglitz_champ_pass\t0\t",
                                         r"^\w+\tquick_swap\t1\t", r"^\w+\tconsole_accurate\t0\t"]}, timeout=300)
    add("upgrade070_classic_check",
        "upgrade: tools/port/upgrade070_compare.py --classic (upgrade_compare.txt): every setting 0.7.0 had on its "
        "Classic+ reads the same in this release but Faster text outside battle",
        backend="headless", user_from="upgrade070_classic_open",
        user_gen=[{"script": "tools/port/upgrade070_compare.py", "dest": "upgrade_compare.txt",
                   "args": ["{repo}/local-docs/testpass/{run}", "{version}", "--classic"]}],
        env={"TTYD_MAP": "gor_01", "TTYD_EXIT_FRAMES": 30},
        file_must={"user/upgrade_compare.txt": [r"^RESULT ok$"]},
        file_must_not={"user/upgrade_compare.txt": [r"^FAIL "]},
        timeout=120)
    add("upgrade070_check",
        "upgrade: tools/port/upgrade070_compare.py over the rows above (upgrade_compare.txt): every file 0.7.0 wrote "
        "is still there, every setting, look, achievement and online choice kept, files 1 and 2 the same field by "
        "field; going back loses only what 0.7.0 hasn't got",
        backend="headless", user_from="upgrade070_again",
        user_gen=[{"script": "tools/port/upgrade070_compare.py", "dest": "upgrade_compare.txt",
                   "args": ["{repo}/local-docs/testpass/{run}", "{version}"]}],
        env={"TTYD_MAP": "gor_01", "TTYD_EXIT_FRAMES": 30},
        file_must={"user/upgrade_compare.txt": [r"^RESULT ok$"]},
        file_must_not={"user/upgrade_compare.txt": [r"^FAIL "]},
        timeout=120)
    return out


def main():
    for name, s in rows() + rows_070():
        with open(os.path.join(OUT, name + ".json"), "w", newline="\n") as f:
            json.dump(s, f, indent=1, ensure_ascii=False)
            f.write("\n")
        print(name)


if __name__ == "__main__":
    main()
