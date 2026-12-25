#!/usr/bin/env python3
"""How fast a game catches up in a shared battle and how long the others wait for an outcome, without a game: compiles and
runs battle_pace_test.c with the game's own battle_pace_pc.c (clang alone, some seconds). It fails where a battle races in
view, hurries a player's own turn, holds everybody longer than the limit, or calls a press that landed a miss.
release.py runs it: no build ships without it.

  python tests/port/battle_pace_check.py [--clang PATH] [--sanitize]"""
import sys

import net_smooth_check

net_smooth_check.TESTS = {"battle_pace_test": ["battle_pace_pc.c"]}

if __name__ == "__main__":
    sys.exit(net_smooth_check.main())
