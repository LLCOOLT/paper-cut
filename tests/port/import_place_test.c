/* Native test: where a file picked on iPhone or iPad goes in the app's folder (port/include/port/import_place.h). The US
 * and the Japanese game both picked as "Paper Mario.iso": the first one stays, and each is there once.
 * usage: import_place_test <a folder for its files> */
#include "port/import_place.h"
#ifdef _WIN32
#include <direct.h>
#define makeDir(d) _mkdir(d)
#else
#define makeDir(d) mkdir(d, 0777)
#endif

static char sDocs[600], sInbox[600];
static int sBad;

/* a picked copy: a disc of 3 MiB, its game's ID first; odd: a byte of its last part another */
static const char* pick(const char* name, const char* id, int odd) {
    static char path[900];
    static char data[3 << 20];
    FILE* f;
    memset(data, 7, sizeof(data));
    memcpy(data, id, strlen(id));
    data[sizeof(data) - 9] = (char)odd;
    snprintf(path, sizeof(path), "%s/%s", sInbox, name);
    f = fopen(path, "wb");
    fwrite(data, 1, sizeof(data), f);
    fclose(f);
    return path;
}

/* imported as ios_app.m does: the place asked for, the copy moved there (or dropped, there already) */
static void import(const char* what, const char* src, int want, const char* name) {
    char out[1024] = "", id[7] = "", was[7] = "", path[900];
    const char* end = strrchr(src, '/') + 1;
    FILE* f = fopen(src, "rb");
    int place;
    fread(id, 1, 6, f);
    fclose(f);
    place = portImportPlace(src, sDocs, out, sizeof(out));
    if (place == PORT_IMPORT_FREE) {
        rename(src, out);
    } else if (place == PORT_IMPORT_THERE) {
        remove(src);
    }
    snprintf(path, sizeof(path), "%s/%s", sDocs, name);
    f = fopen(path, "rb");
    if (f != NULL) {
        fread(was, 1, 6, f);
        fclose(f);
    }
    if (place != want || strcmp(out, path) != 0 || strcmp(id, was) != 0) {
        printf("FAILED %s: %s went to %s (place %d, should be %d: %s)\n", what, end, out, place, want, path);
        sBad++;
    } else {
        printf("well: %s: %s\n", what, name);
    }
}

static int has(const char* name, const char* id) {
    char path[900], was[7] = "";
    FILE* f;
    snprintf(path, sizeof(path), "%s/%s", sDocs, name);
    f = fopen(path, "rb");
    if (f != NULL) {
        fread(was, 1, 6, f);
        fclose(f);
    }
    if (strcmp(was, id) != 0) {
        printf("FAILED: %s is '%s', should be '%s'\n", name, was, id);
        sBad++;
        return 0;
    }
    return 1;
}

int main(int argc, char** argv) {
    static const char* kNames[] = {"Paper Mario.iso", "Paper Mario (2).iso", "Paper Mario (3).iso", "env.txt", "env (2).txt",
                                   "Saves/keep.txt", "Saves (2)"};
    char path[900];
    size_t i;
    FILE* f;
    if (argc < 2) {
        return 2;
    }
    snprintf(sDocs, sizeof(sDocs), "%s/Documents", argv[1]);
    snprintf(sInbox, sizeof(sInbox), "%s/inbox", argv[1]);
    makeDir(argv[1]);
    makeDir(sDocs);
    makeDir(sInbox);
    for (i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++) {
        snprintf(path, sizeof(path), "%s/%s", sDocs, kNames[i]);
        remove(path);
    }

    import("the US game", pick("Paper Mario.iso", "G8ME01", 7), PORT_IMPORT_FREE, "Paper Mario.iso");
    import("the Japanese one, its file named the same", pick("Paper Mario.iso", "G8MJ01", 7), PORT_IMPORT_FREE,
           "Paper Mario (2).iso");
    has("Paper Mario.iso", "G8ME01");
    import("the US one again", pick("Paper Mario.iso", "G8ME01", 7), PORT_IMPORT_THERE, "Paper Mario.iso");
    import("the Japanese one again", pick("Paper Mario.iso", "G8MJ01", 7), PORT_IMPORT_THERE, "Paper Mario (2).iso");
    import("a translated US one, the same size", pick("Paper Mario.iso", "G8ME01", 8), PORT_IMPORT_FREE,
           "Paper Mario (3).iso");
    has("Paper Mario.iso", "G8ME01");
    has("Paper Mario (2).iso", "G8MJ01");

    snprintf(path, sizeof(path), "%s/env.txt", sDocs);
    f = fopen(path, "wb");
    fputs("KEEP=1", f);
    fclose(f);
    import("another kind of file", pick("env.txt", "G8ME01", 7), PORT_IMPORT_FREE, "env (2).txt");
    has("env.txt", "KEEP=1");
    snprintf(path, sizeof(path), "%s/Saves", sDocs);
    makeDir(path);
    import("a folder of that name", pick("Saves", "G8ME01", 7), PORT_IMPORT_FREE, "Saves (2)");
    printf("import_place_test: %s\n", sBad ? "FAILED" : "ok");
    return sBad != 0;
}
