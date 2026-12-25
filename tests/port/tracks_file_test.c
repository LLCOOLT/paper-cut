/* Host unit test for a linked game's tracks.txt at a later link with more music (port/include/port/tracks_file.h): only
 * what the file doesn't name is new, and the player's own lines stand as they are. Names made up here. */
#include "port/bg_write.h"
#include "port/game_wait.h"
#include "port/tracks_file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int sFailures, sChecks;
#define CHECK(c)                                                                  \
    do {                                                                          \
        sChecks++;                                                                \
        if (!(c)) {                                                               \
            sFailures++;                                                          \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
        }                                                                         \
    } while (0)

static const char kText[] = "# Paper Cut: which stream plays\r\n"
                            "BGM_A = tune_one\r\n"
                            "# BGM_B = \r\n"
                            "# BGM_C = tune_two\r\n"
                            "BGM_D = \r\n"
                            "#BGM_E =\n"
                            "bgm_f=tune_one\n"
                            "BGM_G@hei,tik = tune_one\n"
                            "# BGM_H = \n"
                            "BGM_H = tune_one\n"
                            "\n# Its streams:\n#   tune_one\n#   tune_two\n#   tune_three_long";

/* (port/src/common/file_write_pc.c's other halves: the held frame's note, the writer thread) */
unsigned long long portGameWaitBegin(void) { return 0; }
void portGameWaitEnd(unsigned long long begun, int kind, const char* what) { (void)begun, (void)kind, (void)what; }
void portBgReplaceSynced(const char* path, const char* data, size_t n) { (void)path, (void)data, (void)n; }

int main(void) {
    const char* path = "tracks_file_test.txt";
    FILE* f;
    char* got;
    const size_t n = sizeof(kText) - 1;

    CHECK(portTracksFileNames(kText, "tune_one"));
    CHECK(portTracksFileNames(kText, "TUNE_TWO"));
    CHECK(portTracksFileNames(kText, "tune_three_long")); /* (the last word, no line end) */
    CHECK(!portTracksFileNames(kText, "tune_three"));     /* (a part of a name isn't the name) */
    CHECK(!portTracksFileNames(kText, "tune_four"));
    CHECK(!portTracksFileNames("", "tune_one"));

    CHECK(portTracksFileLine(kText, "BGM_A") == PORT_TRACKS_LINE_SAID);
    CHECK(portTracksFileLine(kText, "BGM_B") == PORT_TRACKS_LINE_BLANK); /* (Paper Cut's own) */
    CHECK(portTracksFileLine(kText, "BGM_C") == PORT_TRACKS_LINE_SAID);  /* (commented out) */
    CHECK(portTracksFileLine(kText, "BGM_D") == PORT_TRACKS_LINE_SAID);  /* (emptied) */
    CHECK(portTracksFileLine(kText, "BGM_E") == PORT_TRACKS_LINE_BLANK);
    CHECK(portTracksFileLine(kText, "BGM_F") == PORT_TRACKS_LINE_SAID);
    CHECK(portTracksFileLine(kText, "BGM_G") == PORT_TRACKS_LINE_NONE); /* (only its places have a line) */
    CHECK(portTracksFileLine(kText, "BGM_G@hei,tik") == PORT_TRACKS_LINE_SAID);
    CHECK(portTracksFileLine(kText, "BGM_H") == PORT_TRACKS_LINE_SAID); /* (the blank one, then a line) */
    CHECK(portTracksFileLine(kText, "BGM_I") == PORT_TRACKS_LINE_NONE); /* (taken out) */
    CHECK(portTracksFileLine(kText, "BGM") == PORT_TRACKS_LINE_NONE);

    f = fopen(path, "wb");
    CHECK(f != NULL);
    if (f != NULL) {
        fwrite(kText, 1, n, f);
        fclose(f);
        got = portTracksFileRead(path);
        CHECK(got != NULL && strcmp(got, kText) == 0);
        CHECK(portTracksFileAdd(path, kText, "BGM_B = tune_four\n#   tune_four\n"));
        free(got);
        got = portTracksFileRead(path);
        CHECK(got != NULL && strncmp(got, kText, n) == 0); /* (every byte that stood there stands) */
        CHECK(got != NULL && strcmp(got + n, "\nBGM_B = tune_four\n#   tune_four\n") == 0);
        CHECK(got != NULL && portTracksFileNames(got, "tune_four")); /* (the next link adds nothing) */
        CHECK(got != NULL && portTracksFileLine(got, "BGM_B") == PORT_TRACKS_LINE_SAID);
        free(got);
        remove(path);
    }
    CHECK(portTracksFileRead("tracks_file_test_not_there.txt") == NULL);
    printf("tracks_file_test: %d checks, %d failed\n", sChecks, sFailures);
    return sFailures != 0;
}
