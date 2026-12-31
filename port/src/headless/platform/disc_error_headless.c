/* A file that can't be read, with nobody to ask (port/include/port/disc_error.h) */
#include "port/disc_error.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TRIES 5

int portDiscErrorWait(void) {
    const char* answer = getenv("TTYD_DISC_ANSWER");
    if (!portDiscErrorUp()) {
        return 0;
    }
    if ((answer != NULL && strcmp(answer, "quit") == 0) || portDiscErrorAsks() > TRIES) {
        printf("[disc] %s can't be read: the end\n", portDiscErrorFile());
        fflush(stdout);
        exit(3);
    }
    portDiscErrorAgain();
    return 0;
}

void portDiscErrorHold(void) {
    while (portDiscErrorWait()) {
    }
}
