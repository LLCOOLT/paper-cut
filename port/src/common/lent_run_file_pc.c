/* A run kept to continue (the roguelike's, the Pit of 1000's): its own record, then the lend's part of it
 * (port/include/port/members.h PortLentKeep). The record is what the older builds wrote and read alone: a run of theirs
 * is read with the lend's part zeroed, and they read a run of this build's as one of their own. */
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/members.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int portLentRunWrite(const char* path, const void* record, size_t size, const PortLentKeep* k) {
    unsigned char* b = (unsigned char*)malloc(size + sizeof(*k));
    int ok;
    if (b == NULL) {
        return 0;
    }
    memcpy(b, record, size);
    memcpy(b + size, k, sizeof(*k));
    ok = portFileWriteAll(path, b, size + sizeof(*k));
    free(b);
    return ok;
}

int portLentRunRead(const char* path, void* record, size_t size, PortLentKeep* k) {
    int read, whole;
    FILE* f = portKeptOpen(path, "rb", &read); /* (there but not to be read now: no other run goes over it) */
    PortLentKeep got;
    if (k != NULL) {
        memset(k, 0, sizeof(*k));
    }
    if (f == NULL) {
        return 0;
    }
    whole = fread(record, 1, size, f) == size;
    if (whole && k != NULL && fread(&got, 1, sizeof(got), f) == sizeof(got)) {
        *k = got;
    }
    fclose(f);
    return whole;
}
