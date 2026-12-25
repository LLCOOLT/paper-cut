#!/usr/bin/env python3
"""Two real devices on a bad line, through this computer: "netshape.py lan" by its own name, the same options.

  python tools/port/net_shape_lan.py --listen THIS_COMPUTERS_ADDRESS --tcp PORT=127.0.0.1:RELAY --net line:far --keys

What it does, and what it can't: tools/port/netshape.py's text. The recordings of both devices then go to net_feel.py.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from netshape import lan_main  # noqa: E402

if __name__ == "__main__":
    sys.exit(lan_main(sys.argv[1:]))
