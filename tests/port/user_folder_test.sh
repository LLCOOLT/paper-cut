#!/bin/bash
# No folder for the saves and settings can be made (Linux; ctest user_folder_test): the game says so and ends, before the
# graphics start, and no crash report blames those. Without a home folder, and with one nothing can be made in.
# usage: user_folder_test.sh <the game>
FAILED=0
for how in "HOME" "HOME=/proc"; do
  if [ "$how" = HOME ]; then home=(-u HOME); else home=("$how"); fi
  OUT=$(env -u TTYD_USER_DIR -u TTYD_CACHE_DIR -u XDG_DATA_HOME "${home[@]}" TTYD_OFFSCREEN=1 "$1" 2>&1 < /dev/null)
  R=$?
  if [ $R != 1 ] || ! grep -q "can't make its folder for saves and settings: ." <<< "$OUT"; then
    echo "FAILED: with $how: ended with $R:"; tail -5 <<< "$OUT"; FAILED=1
  fi
done
[ $FAILED = 0 ] && echo "user_folder_test: ok"
exit $FAILED
