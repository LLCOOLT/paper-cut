/* A player's file written whole or not at all through SDL's paths (UTF-8 on every system, as SDL_SaveFile
 * and SDL_LoadFile take them): to <path>.tmp, then renamed over <path> (port/include/port/file_write.h; the
 * C++ side's is port/settings/file_util.h portfile::writeAll). */
#include "port/file_write.h"
#include "port/game_wait.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include <unistd.h>
#endif

/* (as port/settings/file_util.h syncToDisk: Windows' SDL_FlushIO is FlushFileBuffers already, elsewhere it only
   reaches the system) */
int portFileSyncSdl(struct SDL_IOStream* io) {
    if (!SDL_FlushIO(io)) {
        return 0;
    }
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
    {
        const SDL_PropertiesID props = SDL_GetIOProperties(io);
        int fd = (int)SDL_GetNumberProperty(props, SDL_PROP_IOSTREAM_FILE_DESCRIPTOR_NUMBER, -1);
        if (fd < 0) {
            FILE* f = (FILE*)SDL_GetPointerProperty(props, SDL_PROP_IOSTREAM_STDIO_FILE_POINTER, NULL);
            fd = f != NULL ? fileno(f) : -1;
        }
        if (fd >= 0 && fsync(fd) != 0) {
            SDL_SetError("the file couldn't be synced to the disk");
            return 0;
        }
    }
#endif
    return 1;
}

static int writeAll(const char* path, const void* data, size_t size, int sync) {
    char tmp[1200];
    SDL_IOStream* io;
    int ok;
    const int n = path != NULL ? snprintf(tmp, sizeof(tmp), "%s.tmp", path) : -1;
    if (n <= 0 || (size_t)n >= sizeof(tmp)) {
        return 0;
    }
    io = SDL_IOFromFile(tmp, "wb");
    if (io == NULL) {
        return 0;
    }
    ok = (size == 0 || SDL_WriteIO(io, data, size) == size) && 1; /* (quick resume's save, above all) */
    if (ok && sync) {
        const unsigned long long begun = portGameWaitBegin();
        ok = portFileSyncSdl(io);
        portGameWaitEnd(begun, PORT_WAIT_FLUSH, path);
    }
    ok = SDL_CloseIO(io) && ok;
    if (ok && SDL_RenamePath(tmp, path)) {
        return 1;
    }
    SDL_RemovePath(tmp);
    return 0;
}

int portFileWriteAllSdl(const char* path, const void* data, size_t size) {
    return writeAll(path, data, size, 1);
}

int portFileWriteAllSdlQuick(const char* path, const void* data, size_t size) {
    return writeAll(path, data, size, 0);
}

int portFileCopyWholeSdl(const char* from, const char* to) {
    char tmp[1200];
    SDL_PathInfo a, b;
    int ok;
    const int n = from != NULL && to != NULL ? snprintf(tmp, sizeof(tmp), "%s.tmp", to) : -1;
    if (n <= 0 || (size_t)n >= sizeof(tmp)) {
        return 0;
    }
    ok = SDL_GetPathInfo(from, &a) && SDL_CopyFile(from, tmp);
    ok = ok && SDL_GetPathInfo(tmp, &b) && b.size == a.size; /* (a short copy: never put in place) */
    if (ok && SDL_RenamePath(tmp, to)) {
        return 1;
    }
    SDL_RemovePath(tmp);
    return 0;
}
