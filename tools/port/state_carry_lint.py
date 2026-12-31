#!/usr/bin/env python3
"""What a save state, a retry or a room change takes away: every place that could forget it is read, and on a list here.

A state is a copy of the files CMakeLists.txt puts in the save states' sections (TTYD_SNAPSHOT_SECTION) and of the game's
memory; a load puts all of it back and nothing else. Two shapes went wrong, over and over (tests/port/state_carry_test.c
plays them). This lint (ctest state_carry_lint) finds each place in port/src that could be one and fails for any that
isn't on its list, with how it is right:

- TABLES: a function outside the sections that writes one of the game's own tables (items, weapons, partners, Tattles,
  tribes, shops), which are inside. A mark outside that it did ("applied", the game's own number kept) is the other
  way round after a load: the change stays for good, or is never made again. Keep every mark in the state with the
  table (PORT_STATE_DATA, port_prefix.h) and name them here; no marks at all: say why it is right.
- HOOKS: a function inside the sections that hands the port a hook or a row to keep, which is outside. Its own "done"
  mark stays out too (PORT_HOST_DATA), or the same hook is added again after a load.
- INSIDE: the files in the sections. A new one is read first for what outside it points into it (a pointer kept by a
  file outside, a set-up asked for once: the Pixls' battle units, a crash), and for memory of the host's it points to.
- POSES, HANDLES: a pose taken (animPoseEntry), an effect or a file kept. The slot is another's after a room change, a
  battle's end or a load. Ask before each use, its release too: port/include/port/pose_mine.h for a pose; an effect by
  its flags, type and work; name the function that asks ("asks NAME").
- STEPS: what a partner's field move keeps between frames (its step, its party entry, its timers), in the files of the
  field moves that are not whole in the sections. The game's half of the move (Mario's motion, his keys, the entry) is
  in the state: loaded with the step outside, Mario stood braced in a gust nobody ended. Each PORT_STATE_DATA, or on
  the list with what else it is. The Pixls' files are in the sections whole.

  python tools/port/state_carry_lint.py [repo root]
  python tools/port/state_carry_lint.py --self-test
"""
import glob
import os
import re
import sys

A, C = "port/src/aurora/", "port/src/common/"

# (file, function): the marks it keeps, each PORT_STATE_DATA; or why none is needed
TABLES = {
    (A + "pit_whacka_aurora.c", "evt_pg_whacka_battle"): "an unused unit type's entry, written before each fight",
    (A + "prince_mush_aurora.c", "portPrinceMushSetup"): "an unused unit type's entry, written before each fight",
    (A + "spm_bosses_aurora.c", "evt_spmb_battle"): ["sTattleKept", "sTattleType", "sFighting", "sRematch"],
    (A + "spm_bosses_aurora.c", "tattleGiveBack"): ["sTattleKept", "sTattleType"],
    (A + "ss_bosses_aurora.c", "evt_ssb_battle"): ["sTattleKept", "sTattleType", "sFighting"],
    (A + "ss_bosses_aurora.c", "tattleGiveBack"): ["sTattleKept", "sTattleType"],
    (C + "ap_game_pc.c", "portApSetSellPrice"): "a seed file's, set again as each area loads; no state goes into a session",
    (C + "ap_native_game_pc.c", "portApNativeCosts"): ["sBadgeBp", "sNewBadgeBp", "sCostsSaved", "sCostsKey"],
    (C + "ap_native_game_pc.c", "portApNativeCostsOff"): ["sBadgeBp", "sCostsSaved", "sCostsKey"],
    (C + "badge_builder_pc.c", "fillSlot"): "the slots' words are the state's: read again whenever they changed (readSlots)",
    (C + "dark_boo_pc.c", "portDarkBooEntered"): ["sTattleKept", "sTattleHeld", "sFighting"],
    (C + "dark_boo_pc.c", "tattleGiveBack"): ["sTattleKept", "sTattleHeld"],
    (C + "gameplus_pc.c", "remakeData"): ["sApplied", "sFirstAttackBp", "sThrowWork", "sThrowHow"],
    (C + "gold_bump_pc.c", "portGoldBumpFill"): "from portItemsInit, whose mark is inside",
    (C + "gold_bump_pc.c", "portGoldBumpKeep"): "its words each frame while linked: a state from before the link has the plain ones",
    (C + "luigi_jerry_pc.c", "swapped"): ["sFirstWas"],
    (C + "luigi_torque_pc.c", "swapped"): ["sFirstWas"],
    (C + "luigi_partners_pc.c", "posesPut"): ["sSlot"],
    (C + "luigi_partners_pc.c", "entryPut"): ["sSlot"],
    (C + "luigi_partners_pc.c", "wayPut"): ["sSlot"],
    (C + "nostalgic_pc.c", "portNostalgicFill"): "from portItemsInit, whose mark is inside",
    (C + "pm64_badges_pc.c", "portPm64BadgesFill"): ["sFilledGen"],
    (C + "pm64_badges_pc.c", "portPm64BadgesBattleFrame"): ["sSwapped", "sSleepy", "sSleepyDesc"],
    (C + "pm64_food_pc.c", "fillWeapon"): ["sWeapon", "sRandom"],
    (C + "pm64_food_pc.c", "portPm64FoodFill"): ["sFilledGen", "sWeapon"],
    (C + "rando_pool_pc.c", "portRandoPoolItems"): "from portItemsInit, whose mark is inside",
    (C + "remake_3d_pc.c", "portRemakeIconPicksApply"): "the set is the setting's, not the state's: portRemakeIconPicksStateLoaded",
    (C + "remake_3d_pc.c", "portRemakeIconPicksStateLoaded"): "what a load calls to put the table as the set is",
    (C + "restorations_pc.c", "portRestorationsApply"): ["sWas", "sPosePending"],
    (C + "rules_pc.c", "sleepySheep"): ["sApplied", "sTime"],
    (C + "rules_pc.c", "pitShop"): ["sApplied", "sOwn"],
    (C + "ss_things_pc.c", "portSsThingsFill"): "from portItemsInit, whose mark is inside",
    (C + "star_finder_pc.c", "portStarFinderFill"): "from portItemsInit, whose mark is inside",
}

# (file inside, function): "" its "done" mark is PORT_HOST_DATA in it; or why none is needed
HOOKS = {
    (A + "directors_cut_aurora.c", "portDirectorsCutInit"): "",
    (A + "master_quest_aurora.c", "portMasterQuestInit"): "",
    (A + "pm64_bosses_aurora.c", "portPm64FoeUnitsInit"): "called once as the game starts (main), no mark at all",
    (A + "wanted_posters_aurora.c", "portWantedInit"): "called once as the game starts (portSideJobsInit), no mark at all",
    (C + "coop_abilities_pc.c", "portCoopAbilitiesRegister"): "called once as the game starts (main), no mark at all",
}

INSIDE = {
    A: "daynight_shafts directors_cut master_quest pm64_bosses wanted_posters",
    C: "anim badge_try battlex bros_attacks brothers camroad chaos coop_abilities coop_baton coop_camera coop_extras "
       "coop_partners costume crowd_seats duo duo_team_bobbery duo_team_flurrie duo_team_goombella duo_team_koops "
       "duo_team_mowz duo_team duo_team_vivian duo_team_yoshi enemy_variant gx_arrays heap_overflow inn_chats "
       "legend_rank luigi_challenge luigi_jump luigi map open_world page_turn pixl_barry pixl_battle pixl_boomer "
       "pixl_carrie pixl_core pixl_cudge pixl_dashell pixl_dottie pixl_fleep pixl_flip3d pixl_flip3d_spm pixl_gates "
       "pixl_mario pixl_piccolo pixl_registry pixl_slim pixl_sound pixl_thoreau pixl_thudley pixl_tippi pixl_tiptron "
       "pm64_models pm64_spirits screening second_player skin snapshot_bounds special_places spm_pixl_party tpl",
}

HOLDS = "no state is made or loaded while it runs (mode_holds_aurora.c), and its own end lets go"
OWN = "the second screen's own pool and files (companion_menu_pc.c)"
GAMES = "kept in the game's own work, as the game keeps its own"
POSES = {
    (A + "cards_stage_aurora.c", "actorEnter"): HOLDS,
    (A + "companion_dash_aurora.c", "enemyPose"): OWN,
    (A + "curtain_call_aurora.c", "bringOut"): HOLDS,
    (A + "echoes_aurora.c", "load"): "asks ours",
    (A + "ghost_aurora.c", "raceFrame"): "asks poseOurs",
    (A + "gold_medal_aurora.c", "take"): "asks stillOurs",
    (A + "pm64_bosses_aurora.c", "blockMain"): "in the effect's own work, let go with it",
    (A + "ss_bosses_aurora.c", "crowdFieldFrame"): "asks crowdPoseOurs",
    (A + "tattle_sisters_aurora.c", "poseTake"): "asks poseStillOurs",
    (A + "title_cast_aurora.c", "add"): "the title's: no state there, and the title lets go of them",
    (A + "wardrobe_aurora.c", "stageTake"): "asks portPoseMine",
    (A + "wardrobe_aurora.c", "yoshiSet"): GAMES,
    (A + "wardrobe_aurora.c", "outfitNow"): GAMES,
    (C + "brothers_pc.c", "create"): GAMES,
    (C + "costume_pc.c", "loadPose"): "asks ours",
    (C + "hub_pc.c", "load"): "asks ours",
    (C + "luigi_partners_pc.c", "portLuigiDrawPoseAs"): "asks seatPoseOurs",
    (C + "luigi_patty_pc.c", "patty_ring_fly"): "asks ringValid",
    (C + "luigi_pc.c", "spmExact"): "asks spmOurs",
    (C + "luigi_pc.c", "spmAnim"): "asks spmOurs",
    (C + "luigi_pc.c", "standIn"): "asks poseValid",
    (C + "luigi_pc.c", "thrownParasol"): "asks poseValid",
    (C + "luigi_pc.c", "portLuigiNpcUpdate"): "asks npcPoseValid",
    (C + "pixl_flip3d_spm_pc.c", "portFlip3dSpmStart"): "asks poseOk",
    (C + "pixl_gates_pc.c", "modelMake"): "asks modelValid",
    (C + "pm64_models_pc.c", "portPm64ModelsFrame"): "asks standValid",
    (C + "pm64_partner_pc.c", "tgzPose"): "asked in it: the mark, then the model",
    (C + "restorations_pc.c", "bunnyRepose"): GAMES,
    (C + "rules_pc.c", "stagehandTargets"): "asks handPoseOurs",
    (C + "skin_pc.c", "portSkinsFrame"): "asks standValid",
    (C + "spm_foes_pc.c", "portSpmFoesStep"): "asks twinValid",
    (C + "spm_models_pc.c", "portSpmModelsFrame"): "asks poseOurs",
    (C + "spm_pixl_party_pc.c", "portSpmPixlMenuOpenFor"): "asks menuValid",
    (C + "spm_pixl_party_pc.c", "standMake"): "asks standValid",
    (C + "spm_pixls_pc.c", "portSpmPixlsFrame"): "asks poseOurs",
    (C + "ss_kersti_pc.c", "portSsKerstiMenuOpen"): "asks menuPoseOurs",
    (C + "ss_kersti_pc.c", "portSsKerstiFrame"): "asks poseOurs",
    (C + "ss_looks_pc.c", "portSsLooksStep"): "asks twinValid",
    (C + "ss_things_pc.c", "evt_ssthing_start"): "asks poseNow",
    (C + "statesync_ghost_pc.c", "load"): "asks ours",
    (C + "wheel_preview_pc.c", "poseOf"): "asks valid",
}
# (file, the static or the member of one): an EffectEntry* or a FileEntry* kept past the call that took it
HANDLES = {
    (A + "boss_looks_aurora.c", "sGust.e"): "asked where used: its callback and its work",
    (A + "companion_dash_aurora.c", "sMapRes"): OWN,
    (A + "pm64_bosses_aurora.c", "sBlock"): "asks blockNow",
    (A + "rank_blocks_aurora.c", "sCer.flare"): "in the state with the script that plays it, which ends it",
    (A + "rank_blocks_aurora.c", "sCer.charge"): "in the state with the script that plays it, which ends it",
    (A + "title_menu_aurora.c", "sRes"): "the title's: no state there, kept while the title is",
    (A + "warp_map_aurora.c", "sMapRes"): "asks wmFile",
    (C + "bros_attacks_pc.c", "sOutEff"): "compared with the effect found anew each frame, never read through",
    (C + "bros_attacks_pc.c", "sStyEff"): "compared with the effect found anew each frame, never read through",
    (C + "field_remake_pc.c", "sAim"): "asked where used: its work",
    (C + "field_remake_pc.c", "sRing"): "asks ringOurs",
    (C + "fire_breath_pc.c", "sHold.fx"): "asks holdFxLive",
    (C + "fire_breath_pc.c", "sBall.e"): "asks ballValid",
    (C + "pm64_field_pc.c", "sSparks.spark"): "asked where used: its flags and type",
    (C + "pm64_partner_pc.c", "sHeld.e"): "asks heldOurs",
    (C + "pm64_partner_pc.c", "sBrief.e"): "asks effStillOurs",
    (C + "pm64_partner_pc.c", "sShock.e"): "asked in shockFrame: its flags, work and type",
    (C + "pm64_moves/lakilester_hurricane.inc", "sHurricane.breath"): "asks hurricaneBreath",
    (C + "pm64_moves/sushie_wave.inc", "sTidalWave.fountain"): "asks waveFountain",
}

STEP_FILES = ["luigi_blooey", "luigi_hayzee", "luigi_jerry", "luigi_partners", "luigi_patty", "luigi_screamy",
              "luigi_torque", "host_jobs", "pm64_field", "pm64_follow", "pm64_spin"]
# (his unit, its moves and poses: made anew from the game's own before each use, the same in every state)
MADE = re.compile(r"^(?:BattleWeapon|BattleUnit\w+|BattleDataEntry|PoseTableEntry)\b")
ONCE, LOG, KEYS = "asked or done once a run", "for the log alone", "the player's keys as they are held now"
STEPS = {
    ("luigi_blooey", "sText"): "a line's words, written as it is said",
    ("luigi_blooey", "sTablePoint"): "filled anew each time it is asked for",
    ("luigi_hayzee", "text"): "a line's words, written as it is said",
    ("luigi_jerry", "done"): ONCE,
    ("luigi_partners", "sMsgs"): "their words, the same in every state",
    ("luigi_partners", "sMsgCount"): "their words, the same in every state",
    ("luigi_partners", "sHoldSlot"): "the switch's, with members_pc.c's half of it; over by itself (frameHook)",
    ("luigi_partners", "sSeatPose"): "a pose, asked after (POSES)",
    ("luigi_partners", "sAnim"): "that pose's",
    ("luigi_partners", "sDone"): ONCE,
    ("luigi_partners", "sMembers"): ONCE,
    ("luigi_partners", "sRegistered"): ONCE,
    ("luigi_patty", "sLast"): "where his model was found last: asked again",
    ("luigi_patty", "sSaid"): LOG,
    ("luigi_patty", "sNext"): LOG,
    ("luigi_screamy", "sDone"): ONCE,
    ("luigi_torque", "hooked"): ONCE,
    ("host_jobs", "sLast"): LOG,
    ("host_jobs", "sLastId"): LOG,
    ("host_jobs", "sFrames"): "two frames' count, begun again",
    ("host_jobs", "sSaid"): LOG,
    ("host_jobs", "sTattleVoice"): ONCE,
    ("host_jobs", "sPrompt"): ONCE,
    ("host_jobs", "sPromptKind"): "this frame's",
    ("host_jobs", "sPromptShown"): LOG,
    ("host_jobs", "sDone"): ONCE,
    ("pm64_field", "sField"): "a setting",
    ("pm64_field", "sLogged"): LOG,
    ("pm64_field", "sFieldAnswers"): "a count, compared within one press",
    ("pm64_field", "sTold"): "when a line was last said",
    ("pm64_field", "sOn"): LOG,
    ("pm64_field", "sMap"): LOG,
    ("pm64_field", "sPose"): LOG,
    ("pm64_field", "sAt"): "a test's",
    ("pm64_field", "sFrames"): "a test's",
    ("pm64_field", "sParty"): "a test's",
    ("pm64_follow", "sOff"): "a test's",
    ("pm64_follow", "sOn"): LOG,
    ("pm64_follow", "sCk"): LOG,
    ("pm64_spin", "sSetting"): "a setting",
    ("pm64_spin", "sLookSetting"): "a setting",
    ("pm64_spin", "sL"): KEYS,
    ("pm64_spin", "sTouchHeld"): KEYS,
    ("pm64_spin", "sHolding"): KEYS,
}

TABLE = (r"(?:itemDataTable|(?:badge|party|mario)Weapon_\w+|ItemWeaponData_\w+|partyDataTbl|partyPoseTbl|"
         r"badge_\w+_table|npcTribe|entryunit_party|yoshigroup|battleGetUnitMonosiriPtr)")
SET = r"\s*(?:(?:[|&+\-*^/]|<<|>>)?=(?!=)|\+\+|--)"
SUB = r"(?:\s*\[[^\[\]]*(?:\[[^\[\]]*\][^\[\]]*)*\]|\s*(?:\.|->)\s*\w+)"
HOOK = re.compile(r"\bport\w*(?:Register|AddHook|AddSource|SetMoveSource|SetHook)\w*\s*\(")


KEPT = re.compile(r"\b(?:EffectEntry|FileEntry)\s*\*")
ANY = re.compile(r"\banimPoseEntry\b|%s|%s|\b%s" % (KEPT.pattern, HOOK.pattern, TABLE))


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read().replace("\r\n", "\n")


def state_files(root):
    """the port's files whose data goes into a state (CMakeLists.txt's TTYD_SNAPSHOT_SECTION lists), repo-relative"""
    cmake = read(os.path.join(root, "CMakeLists.txt"))
    out = set()
    for m in re.finditer(r"foreach\(_f ([^()]+)\)\s*set_property\(SOURCE (\S+) APPEND PROPERTY\s*"
                         r"COMPILE_DEFINITIONS TTYD_SNAPSHOT_SECTION=1\)", cmake):
        names, source = m.group(1).split(), m.group(2)
        if source != "${_f}":
            out |= {source.replace("${CMAKE_SOURCE_DIR}/", "").replace("${_f}", n) for n in names}
            continue
        for var in names:  # (a list made by file(GLOB), some taken out of it)
            var = var.strip("${}")
            g = re.search(r"file\(GLOB %s CONFIGURE_DEPENDS ([^()]+)\)" % var, cmake)
            got = [f.replace("\\", "/") for p in g.group(1).split()
                   for f in glob.glob(p.replace("${CMAKE_SOURCE_DIR}", root.replace("\\", "/")))]
            for f in re.finditer(r'list\(FILTER %s EXCLUDE REGEX "([^"]+)"\)' % var, cmake):
                got = [x for x in got if not re.search(f.group(1).replace("\\\\", "\\"), x)]
            out |= {os.path.relpath(x, root).replace("\\", "/") for x in got}
    return out


def code(text):
    """the text without its comments and strings, each line where it was"""
    def blank(m):
        t = m.group(0)
        return re.sub(r"[^\n]", " ", t) if t[0] == "/" else t[0] + " " * (len(t) - 2) + t[0]
    return re.sub(r"/\*.*?\*/|//[^\n]*|\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*'", blank, text, flags=re.S)


def blocks(s):
    """each top-level { }: what stands before it, where it starts and ends"""
    depth = start = last = 0
    for m in re.finditer(r"[{};]", s):
        c = m.group(0)
        if c == "{":
            if depth == 0:
                start = m.start()
            depth += 1
        elif c == "}":
            depth = max(0, depth - 1)
            if depth == 0:
                yield s[last:start], start, m.end()
                last = m.end()
        elif depth == 0:
            last = m.end()


def functions(s):
    for head, a, b in blocks(s):
        h = re.search(r"(\w+)\s*\(((?:[^()]|\([^()]*\))*)\)\s*$", head)
        if h:
            yield h.group(2).strip() if h.group(1) == "USER_FUNC" else h.group(1), a, b


def writes(body):
    """where a function's body writes a game table: by its name, or through a pointer it took from it"""
    out = [m.start() for m in re.finditer(r"(?<![\w.>&])" + TABLE + SUB + "*" + SET, body)]
    out += [m.start() for m in re.finditer(r"\bmem(?:cpy|set|move)\s*\(\s*&?\s*" + TABLE + r"\b", body)]
    taken = set(re.findall(r"\b(\w+)\s*=\s*(?:\([^()]*\)\s*)?&?\s*" + TABLE + r"\b", body))
    for p in taken | {q for p in taken for q in re.findall(r"\b(\w+)\s*=\s*%s\s*;" % p, body)}:
        at = r"(?<![\w.>])" + p
        out += [m.start() for m in re.finditer(
            at + r"(?:\s*->\s*\w+" + SUB + r"*|\s*\[[^\[\]]*\]" + SUB + "+)" + SET +
            r"|[;{})]\s*\*\s*" + p + r"\s*=(?!=)|\bmem(?:cpy|set)\s*\(\s*" + p + r"\s*,", body)]
    return out


def handles(s):
    """the EffectEntry* and FileEntry* a file keeps: a static's name, or its member's as sName.member"""
    kind = re.compile(r"\b(?:EffectEntry|FileEntry)\s*\*\s*(\w+)")
    flat = s
    for head, a, b in blocks(s):
        after = re.match(r"\s*(s[A-Z]\w*)", s[b:])
        if after and re.search(r"\bstatic\b[^;]*\bstruct\b[^;()]*$", head):
            for m in kind.finditer(s[a:b]):
                yield after.group(1) + "." + m.group(1), a + m.start()
        flat = flat[:a] + re.sub(r"[^\n]", " ", flat[a:b]) + flat[b:]
    for m in re.finditer(r"\bstatic\b[^;(){}=]*?\b(?:EffectEntry|FileEntry)\s*\*\s*(\w+)\s*(?:PORT_STATE_DATA\s*)?[\[;=]", flat):
        yield m.group(1), m.start()


def kept(s):
    """a file's statics that change, its functions' too: (name, where, whether it is in the state)"""
    flat = s  # (without what stands in a struct's braces and in an initializer's)
    for m in reversed(list(re.finditer(r"\bstatic\s+(?:const\s+)?struct\s*\w*\s*(?=\{)|(?<![=!<>])=\s*(?=\{)", s))):
        depth = 0
        for k in re.finditer(r"[{}]", s[m.end():]):
            depth += 1 if k.group(0) == "{" else -1
            if depth == 0:
                break
        a, b = m.end(), m.end() + k.end()
        flat = flat[:a] + re.sub(r"[^\n]", " ", flat[a:b]) + flat[b:]
    for m in re.finditer(r"\bstatic\b([^;{}]*);", flat):
        d = re.sub(r"\s+", " ", re.sub(r"\s*=[^,]*", "", m.group(1))).strip()
        pointer = re.match(r"[\w* ]*\(\s*\*\s*(\w+)", d)  # (a function's address)
        if (re.search(r"\bconst\b(?! [\w ]*\*)", d) or MADE.match(d) or "(" in d and not pointer):
            continue
        for name, state in ([(pointer.group(1), "PORT_STATE_DATA" in d)] if pointer else
                            [(x.group(1), bool(x.group(2))) for x in re.finditer(
                                r"(\w+)(?: ?\[[^\]]*\])*( PORT_STATE_DATA)?(?=,|$)", d)]):
            yield name, m.start(), state


def asks(s, name):
    """a function of the file's own (or pose_mine.h's), and called"""
    used = len(re.findall(r"\b%s\s*\(" % name, s))
    return used > (0 if name == "portPoseMine" else 1)


def lint(root, change=None):
    """change: {file: text -> text}, for the self-test"""
    bad, seen, sources = [], {id(t): set() for t in (TABLES, HOOKS, POSES, HANDLES)}, {}
    inside = state_files(root)
    known = {d + n + ("_aurora.c" if d == A else "_pc.c") for d, names in INSIDE.items() for n in names.split()}
    bad += ["%s: now in the save states' sections: read it (INSIDE, above), then add it there" % f
            for f in sorted(inside - known)]
    bad += ["%s: in INSIDE, and not in the save states' sections any more (or gone)" % f for f in sorted(known - inside)]
    for folder, dirs, names in os.walk(os.path.join(root, "port", "src")):
        dirs[:] = [d for d in dirs if d not in ("test", "headless")]
        for n in names:
            if n.endswith((".c", ".inc", ".cpp")):
                path = os.path.join(folder, n)
                sources[os.path.relpath(path, root).replace("\\", "/")] = path
    for rel in sorted(sources):
        if change and rel not in change:
            continue
        text = read(sources[rel])
        if change:
            text = change[rel](text)
        if not ANY.search(text):
            continue
        s = code(text)

        def line(at):
            return "%s:%d" % (rel, s.count("\n", 0, at) + 1)

        def listed(table, key, at, what):
            seen[id(table)].add((rel, key))
            if (rel, key) not in table:
                bad.append("%s: %s: %s" % (line(at), key, what))
                return None
            return table[rel, key]

        def asked(why, at, key):
            if why and why.startswith("asks ") and not asks(s, why[5:]):
                bad.append("%s: %s: its %s() is gone, or never called" % (line(at), key, why[5:]))

        for name, a, b in functions(s):
            body = s[a:b]
            hit = writes(body) if rel not in inside else []
            if hit:
                why = listed(TABLES, name, a + min(hit), "writes a table of the game's, which a save state puts back: "
                             "keep its marks in the state too (PORT_STATE_DATA), then add it to TABLES")
                for mark in why if isinstance(why, list) else []:
                    if not re.search(r"\b%s\s*(?:\[[^;=]*?\]\s*)?PORT_STATE_DATA\b" % mark, s):
                        bad.append("%s: %s: its mark %s is not PORT_STATE_DATA" % (line(a), name, mark))
            m = HOOK.search(body) if rel in inside else None
            if m:
                why = listed(HOOKS, name, a + m.start(), "hands out a hook from a file whose own data a save state puts "
                             "back: a PORT_HOST_DATA mark, then add it to HOOKS")
                if why == "" and "PORT_HOST_DATA" not in body:
                    bad.append("%s: %s: its mark is not PORT_HOST_DATA: the hook is added again after a load" % (line(a), name))
            m = re.search(r"\banimPoseEntry\s*\(", body)
            if m:
                asked(listed(POSES, name, a + m.start(), "takes a pose: ask whether it is still its own before each use "
                             "(port/pose_mine.h), then add it to POSES"), a, name)
        for key, at in handles(s) if KEPT.search(s) else []:
            asked(listed(HANDLES, key, at, "an effect or a file kept: ask whether it is still its own before each use, "
                         "then add it to HANDLES"), at, key)
    for table, what in ((TABLES, "TABLES"), (HOOKS, "HOOKS"), (POSES, "POSES"), (HANDLES, "HANDLES")):
        bad += ["%s: %s: on %s and no longer there: take it off" % (f, k, what)
                for f, k in sorted(set(table) - seen[id(table)]) if not change or f in change]
    steps = set()
    for f in STEP_FILES:
        rel = C + f + "_pc.c"
        text = read(os.path.join(root, rel))
        s = code(change[rel](text) if change and rel in change else text)
        marked = {n for n, at, state in kept(s) if state}  # (declared twice: the first says it)
        for name, at, state in kept(s):
            steps.add((f, name))
            if name not in marked and (f, name) not in STEPS:
                bad.append("%s:%d: %s: kept from one frame to the next, outside a save state: PORT_STATE_DATA if it is a "
                           "move's, else what it is on STEPS" % (rel, s.count("\n", 0, at) + 1, name))
    bad += ["%s: %s: on STEPS and no longer there: take it off" % (C + f + "_pc.c", n) for f, n in sorted(set(STEPS) - steps)]
    drv = os.path.join(root, "src", "driver", "animdrv.c")
    text = code(change["src/driver/animdrv.c"](read(drv)) if change and "src/driver/animdrv.c" in change else read(drv))
    entry = [text[a:b] for n, a, b in functions(text) if n == "animPoseEntry"]
    if not entry or "pad_16C" not in entry[0]:
        bad.append("src/driver/animdrv.c: animPoseEntry no longer clears a pose's mark (pad_16C): the next one to have the "
                   "slot would pass for the one before")
    return bad


def self_test(root):
    """each thing it is for, put in the real sources and found"""
    def sub(old, new):
        def go(t):
            assert old in t, old
            return t.replace(old, new, 1)
        return go

    def more(text):
        return lambda t: t + "\n" + text

    qol = C + "qol_pc.c"
    cases = [
        ("a mark left out of the state", C + "gameplus_pc.c", more("static void x(void) { itemDataTable[3].bp_cost = 1; }")),
        ("a table written through a pointer", qol, more("void x(void) {\n    ItemData* d = &itemDataTable[2];\n    d->icon_id = 4;\n}")),
        ("a mark's PORT_STATE_DATA gone", C + "rules_pc.c", sub("static s8 sTime PORT_STATE_DATA;", "static s8 sTime;")),
        ("a hook's mark in the state", A + "directors_cut_aurora.c", sub("static int sDone PORT_HOST_DATA;", "static int sDone;")),
        ("a new hook from inside", C + "chaos_pc.c", more("void x(void) { portModHostAddHook(0, 0, 0); }")),
        ("a pose taken", qol, more("static int sP;\nvoid x(void) { sP = animPoseEntry(0, 0); }")),
        ("a pose no longer asked after", A + "wardrobe_aurora.c", lambda t: t.replace("portPoseMine(", "yes(")),
        ("an effect kept", qol, more("static EffectEntry* sE;")),
        ("a file kept in a struct", qol, more("static struct {\n    int a;\n    FileEntry* f;\n} sKept;")),
        ("the mark not cleared", "src/driver/animdrv.c", lambda t: t.replace("pad_16C", "pad_xx")),
        ("a field move's step left out", C + "luigi_hayzee_pc.c", sub("static int sMode PORT_STATE_DATA;", "static int sMode;")),
        ("a field move's struct left out", C + "luigi_jerry_pc.c", sub("} sBlast PORT_STATE_DATA", "} sBlast")),
        ("a new step in a function", C + "pm64_field_pc.c", more("void x(void) {\n    static float sNew, sNewer;\n}")),
        ("a place gone", C + "star_finder_pc.c", sub("void portStarFinderFill(void)", "void portStarFinderFillX(void)")),
    ]
    bad = 0
    for what, path, change in cases:
        found = lint(root, {path: change})
        print("%-36s %s" % (what, "found: " + found[0] if found else "NOT FOUND"))
        bad += not found
    return bad


def main():
    args = [a for a in sys.argv[1:] if a != "--self-test"]
    root = args[0] if args else os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    bad = lint(root)
    for b in bad:
        print(b)
    missed = self_test(root) if "--self-test" in sys.argv and not bad else 0
    print("state_carry_lint: %s" % ("FAILED" if bad or missed else "OK (%d places read)" % sum(
        map(len, (TABLES, HOOKS, POSES, HANDLES, STEPS)))))
    return bool(bad or missed)


if __name__ == "__main__":
    sys.exit(main())
