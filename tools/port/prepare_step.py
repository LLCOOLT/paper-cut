#!/usr/bin/env python3
"""RecompLauncher's setup step, as it runs it (recomplauncher.json "prepare"), for a test pass row's user_gen.

    prepare_step.py DEST TREE VERSION ISO [REMAKEDIR]

Runs TREE's Aurora build of VERSION (build-pc-<version>-aurora, with $TESTPASS_AURORA_SUFFIX as testpass.py's
exe_of) with --prepare --game=ISO (and --link-remake=REMAKEDIR when given), its user folder DEST's folder (the row's
fresh one, which the game then starts with), nothing else of the runner's TTYD_ environment. Its stdout and stderr go
to DEST; a non-zero status fails the row. Nothing is downloaded; the remake folder is read in place."""
import os
import subprocess
import sys


def main():
    if len(sys.argv) < 5:
        print(__doc__)
        return 2
    dest, tree, version, iso = sys.argv[1:5]
    remake = sys.argv[5] if len(sys.argv) > 5 else ""
    exe_name = f"ttyd-{version}" + (".exe" if os.name == "nt" else "")
    exe = os.path.join(tree, f"build-pc-{version}-aurora" + os.environ.get("TESTPASS_AURORA_SUFFIX", ""), exe_name)
    if not os.path.exists(exe):
        print(f"no build: {exe}", file=sys.stderr)
        return 1
    user = os.path.dirname(os.path.abspath(dest))
    env = {k: v for k, v in os.environ.items() if not k.startswith("TTYD_")}
    env["TTYD_USER_DIR"] = user
    args = [exe, "--prepare", f"--game={iso}"]
    if remake:
        args.append(f"--link-remake={remake}")
    try:
        r = subprocess.run(args, env=env, cwd=os.path.dirname(exe), capture_output=True, text=True,
                           encoding="utf-8", errors="replace", timeout=1800)
    except subprocess.TimeoutExpired:
        print("the setup step ran past 30 minutes", file=sys.stderr)
        return 1
    with open(dest, "w", encoding="utf-8") as f:
        f.write(r.stdout)
        f.write("\n--- stderr ---\n")
        f.write(r.stderr)
        f.write(f"\n--- status {r.returncode} ---\n")
    if r.returncode != 0:
        print(f"--prepare ended with {r.returncode}: {(r.stderr or r.stdout).strip()[-300:]}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
