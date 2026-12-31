#!/usr/bin/env python3
"""Paper Cut's own Archipelago world (tools/archipelago/papercut) without Archipelago: its classes over small
stand-ins of the ones it takes from there.

- a check earned in a mode isn't reachable without that mode's item, whatever else the slot has: the fill would put
  the mode's own item on it, and nobody could ever have it;
- a check a file can miss for good is in no new world, and the achievements goal counts none;
- every check is reachable with all the items and the story done;
- the ids of the checks left out are still the world's and the game's: a room made before goes on.

  papercut_world_check.py
"""
import importlib
import os
import re
import sys
import types

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
sys.dont_write_bytecode = True


class Option:
    default = 0

    def __init__(self, value=None):
        self.value = self.default if value is None else value

    def __bool__(self):
        return bool(self.value)

    def __eq__(self, other):
        return self.value == getattr(other, "value", other)


def stand_ins():
    base = types.ModuleType("BaseClasses")
    base.Item = base.Location = base.Region = base.Tutorial = base.ItemClassification = type(
        "Any", (), {"__init__": lambda self, *a, **k: None, "progression": 1, "useful": 2, "filler": 0})
    worlds = types.ModuleType("worlds")
    auto = types.ModuleType("worlds.AutoWorld")
    auto.WebWorld = type("WebWorld", (), {})
    auto.World = type("World", (), {})
    options = types.ModuleType("Options")
    for name in ("Choice", "Range", "Toggle", "DefaultOnToggle", "DeathLink", "NamedRange"):
        setattr(options, name, type(name, (Option,), {}))
    options.DefaultOnToggle.default = 1
    options.PerGameCommonOptions = type("PerGameCommonOptions", (), {})
    options.OptionGroup = lambda *a, **k: None
    sys.modules.update({"BaseClasses": base, "worlds": worlds, "worlds.AutoWorld": auto, "Options": options})


class State:
    def __init__(self, items):
        self.items = set(items)

    def has(self, name, player):
        return name in self.items

    def has_all(self, names, player):
        return all(n in self.items for n in names)

    def has_any(self, names, player):
        return any(n in self.items for n in names)


def made(module, **values):
    """a slot's world past generate_early and set_rules: {check's name: its rule, or None}"""
    world = object.__new__(module.PaperCutWorld)
    world.player = 1
    world.options = types.SimpleNamespace(
        **{name: kind(values.get(name)) for name, kind in module.PaperCutOptions.__annotations__.items()
           if isinstance(kind, type)})
    world.generate_early()
    spots = {}

    def spot(name, player):
        return spots.setdefault(name, types.SimpleNamespace(name=name, access_rule=None, can_reach=lambda s: True))
    world.multiworld = types.SimpleNamespace(get_location=spot, completion_condition={})
    world.set_rules()
    return world, spots


def main():
    stand_ins()
    sys.path.insert(0, os.path.join(ROOT, "tools", "archipelago"))
    module = importlib.import_module("papercut")
    data = importlib.import_module("papercut.data")
    bad = []
    every = {name: 1 for name in ("modes_as_items", "special_places", "paper_mario_64", "super_paper_mario",
                                  "luigis_partners", "multiplayer_checks", "long_checks")}
    world, spots = made(module, **every)
    achievement = {loc["tag"]: loc["name"] for loc in data.LOCATIONS if loc["kind"] == data.LOC_ACHIEVEMENT}
    checks = {loc["name"]: loc for loc in world.checks}
    items = {i["name"] for i in data.ITEMS}

    def reach(name, state):
        rule = spots[name].access_rule if name in spots else None
        return rule is None or bool(rule(state))

    # what each achievement's own words say it is earned in: "Win a boss rush ...", "... Raid, Boss rush, Quiz ..."
    words = {"Mode: Versus battle": r"\bversus\b", "Mode: Raid boss": r"\braid\b", "Mode: Boss rush": r"\bboss rush\b",
             "Mode: Quiz party": r"\b(party quiz|quiz,)", "Mode: Tattle cards": r"\btattle[- ]card|\bcard players\b",
             "Mode: Bingo": r"\bbingo\b", "Mode: The Paper Tower": r"\bpaper tower\b", "Mode: Roguelike": r"\broguelike\b",
             "Mode: Boss refights": r"\bboss refight\b", "Mode: Chapter select": r"\bchapter select\b",
             "Mode: Daily seed": r"\bdaily seed\b", "Mode: Ghost races": r"\bghost\b",
             "Mode: Box Office": r"\bbox office\b", "Mode: Pit of 1000": r"\bpit of 1000\b",
             "Mode: Glitz Pit career": r"\bglitz pit career\b", "Mode: Endless Glitz Pit": r"\bendless glitz pit\b",
             "Mode: Remix": r"\bremixed\b"}
    seen = 0
    for mode, pattern in words.items():
        if mode not in items:
            bad.append("no item %r" % mode)
            continue
        found = [loc for loc in world.checks if loc["kind"] == data.LOC_ACHIEVEMENT and
                 re.search(pattern, loc["note"], re.I)]
        if not found:
            bad.append("%s: no check's words name it" % mode)
        for loc in found:
            seen += 1
            if reach(loc["name"], State(items - {mode})):
                bad.append("%s (%s): reachable without %r: %s" % (loc["name"], loc["tag"], mode, loc["note"]))
    # a chapter of the story, or its boss, played in some way ("Finish a chapter playing as Peach."): the story gives
    # eight of them, and a slot that played them all another way has only Chapter select left
    once = r"\bfinish (a|three) chapters?\b|\bbeat a chapter boss\b"
    found = [loc for loc in world.checks if loc["kind"] == data.LOC_ACHIEVEMENT and re.search(once, loc["note"], re.I)]
    if len(found) < 8:
        bad.append("only %d checks for a chapter played in some way" % len(found))
    for loc in found:
        seen += 1
        if reach(loc["name"], State(items - {"Mode: Chapter select"})):
            bad.append("%s (%s): reachable without Chapter select, but not once the story is over: %s" %
                       (loc["name"], loc["tag"], loc["note"]))
    for name in checks:
        if not reach(name, State(items)):
            bad.append("%s: not reachable with every item" % name)

    # what a file can miss for good: the achievements' own type, and a challenge kept from a start
    text = open(os.path.join(ROOT, "port", "src", "common", "achievements_pc.c"), encoding="utf-8").read()
    rows = text[text.index("static const Achievement kList[]"):]
    missable = set(re.findall(r'\{\s*\d+,\s*\d+,\s*T_MISS,\s*"(\w+)"', rows)) | set(re.findall(r'"(seal_\w+)"', rows))
    missable = {tag for tag in missable if tag in achievement}
    header = open(os.path.join(ROOT, "port", "archipelago", "papercut_ap_data.h"), encoding="utf-8").read()
    for tag in sorted(missable):
        if achievement[tag] in checks:
            bad.append("%s (%s): a file can miss it for good, and it is a check" % (achievement[tag], tag))
        if achievement[tag] not in module.PaperCutWorld.location_name_to_id or '"%s"' % tag not in header:
            bad.append("%s: its id is gone: a room made before has it" % tag)
    if len(missable) < 5:
        bad.append("only %d missable achievements found in achievements_pc.c" % len(missable))
    world, _ = made(module, **dict(every, achievement_goal=10000))
    count = sum(1 for loc in world.checks if loc["kind"] == data.LOC_ACHIEVEMENT)
    if world.goal_count != count:
        bad.append("the achievements goal: %d of %d" % (world.goal_count, count))
    for line in bad:
        print("FAIL: " + line)
    print("papercut_world_check: %d checks, %d by a mode's words, %d missable left out, %d failed"
          % (len(checks), seen, len(missable), len(bad)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
