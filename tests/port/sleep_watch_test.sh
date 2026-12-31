#!/bin/bash
# Save before sleep's watch ends with the game (Linux; ctest sleep_watch_test): the very command in
# port/settings/features/sleep_save.cpp, with a stand-in gdbus, after a quit, a restart (exec) and a kill; and without any
# gdbus its output ends. One gdbus stayed behind for each run otherwise.  usage: sleep_watch_test.sh [cc]
set -u
W=$(dirname "$0")/../../port/settings/features/sleep_save.cpp
FAILED=0
D=$(mktemp -d); mkdir $D/bin
cat > $D/bin/gdbus <<'G'
#!/bin/sh
echo $$ > $GD/pid
echo "/org/freedesktop/login1: org.freedesktop.login1.Manager.PrepareForSleep (true,)"
exec sleep 60
G
chmod +x $D/bin/gdbus
cat > $D/t.c <<'G'
#define _GNU_SOURCE
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
/* the game: SIGPIPE ignored, the child's input and output on pipes closed on exec, as SDL_CreateProcess makes them */
int main(int n, char** a) {
    int in[2], out[2]; char b[200]; int k;
    signal(SIGPIPE, SIG_IGN);
    pipe2(in, O_CLOEXEC); pipe2(out, O_CLOEXEC);
    if (fork() == 0) { dup2(in[0], 0); dup2(out[1], 1); execvp(a[2], a + 2); _exit(127); }
    close(in[0]); close(out[1]);
    k = read(out[0], b, sizeof(b) - 1); b[k > 0 ? k : 0] = 0;
    printf("  read %s", k > 0 ? b : "the end\n"); fflush(stdout);
    if (!strcmp(a[1], "quit")) exit(0);
    if (!strcmp(a[1], "restart")) { execlp("sleep", "sleep", "1", NULL); }
    if (!strcmp(a[1], "kill")) kill(getpid(), SIGKILL);
    return 0;
}
G
${1:-cc} -o $D/t $D/t.c || exit 1
export GD=$D PATH=$D/bin:$PATH
CMD=$(python3 - "$W" <<'P'
import re,sys
t=open(sys.argv[1],encoding='utf-8').read()
i=t.index('kWatch[] ='); print(''.join(re.findall(r'"([^"]*)"', t[i:t.index(';\n',i)])),end='')
P
)
echo "command: $CMD"
for how in quit restart kill; do
  rm -f $D/pid
  $D/t $how sh -c "$CMD" > $D/read 2>/dev/null
  sleep 0.5
  P=$(cat $D/pid)
  grep -q "PrepareForSleep (true" $D/read || { echo "FAILED: $how: nothing read from the watch"; FAILED=1; }
  if kill -0 $P 2>/dev/null; then echo "FAILED: $how: gdbus still runs"; kill $P; FAILED=1; fi
done 2>/dev/null
rm $D/bin/gdbus; mkdir $D/none; ln -s $(command -v sh) $D/none/sh; ln -s $(command -v cat) $D/none/cat
PATH=$D/none $D/t quit sh -c "$CMD" 2>/dev/null | grep -q "the end" || { echo "FAILED: no gdbus: the watch never ends"; FAILED=1; }
rm -r $D
[ $FAILED = 0 ] && echo "sleep_watch_test: ok"
exit $FAILED
