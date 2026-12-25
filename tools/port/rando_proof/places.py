"""The randomizer's tables as they stand in the headers: the places, with the script line each one's item is written at."""
import re

from scripts import ROOT, Reader, close, read, strip_comments


def tables(game):
    game.pre.defs[{"us": "VERSION_G8ME01", "jp": "VERSION_G8MJ01", "eu": "VERSION_G8MP01"}[game.version]] = 1
    h = game.pre.run(strip_comments(read(ROOT + "/port/archipelago/ttyd_ap_data.h")))
    rd = Reader({"TTYD_AP_SHOP": 1, "TTYD_AP_TATTLE": 2, "TTYD_AP_SCRIPT": 0, "TTYD_AP_DATA": 1, "TTYD_AP_LOWMEM": 2, "NULL": 0})

    def rows(n):
        m = re.search(n + r"\[[^\]]*\]\s*=\s*", h)
        return rd.table(h[m.end():close(h, m.end())])
    return rows("kTtydApLocations"), rows("kTtydApTargets")


class Places:
    def __init__(self, game):
        locs, targets = tables(game)
        self.names, self.id, self.flag, self.at, self.where, self.data = [], [], [], {}, {}, []
        for i, l in enumerate(locs):
            self.id.append(l[0])
            self.names.append(l[1][1])
            self.flag.append(("GSWF" if l[2] == 1 else "GSW", l[3], l[4]))
            for t in targets[l[6]:l[6] + l[7]]:
                if t[3] != 0:
                    continue
                sym, area = t[0][1].split("::"), t[1][1]
                for f in game.areas.get(area) or game.shared:
                    if sym[-1] in f.words and f.path.endswith("/" + sym[0] + ".c"):
                        w = f.words[sym[-1]]
                        line = w[max(k for k in w if k <= t[2] // 8)][0]
                        self.at[(f.path, line)] = i
                        self.where.setdefault(i, []).append((f.path, line))
            if i not in self.where:
                self.data.append(i)
        # a chapter's end hands over its Crystal Star by number (evt_sub_starstone), after the item's own picture is made
        path = "src/event/evt_sub.c"
        star = {l[8]: i for i, l in enumerate(locs) if len(l) > 8}
        for k, text in enumerate(read(ROOT + "/" + path).split("\n"), 1):
            m = re.search(r"evt_pouch_get_starstone, (\d)\)", text)
            if m and 113 + int(m.group(1)) in star:
                self.at[(path, k)] = star[113 + int(m.group(1))]
