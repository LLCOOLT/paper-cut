/* The speedrun timer's splits kept in LiveSplit's own format
 * (port/include/port/practice.h): each attempt that ends updates
 * <user>/splits/<category>.lss, which LiveSplit opens as it is (Open
 * Splits): the segments (Any%'s chapters, or splits.txt's), the personal
 * best's split times, the best segments and the attempt count, in game time
 * (load-free) and real time. The numbers themselves are kept beside it in
 * <category>.txt, read again at each attempt; the .lss is written from them.
 * "Every story step" has no fixed segments: nothing is kept for it. */
#include "port/file_pc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port/file_write.h"
#include "port/practice.h"
#include "port/record_file.h"

#define makeDir(p) portMkdir(p) /* (UTF-8 paths: port/file_pc.h) */

#define SEG_MAX 512
#define STEPS_CATEGORY 1 /* practice_pc.c's "Every story step" */

typedef struct Kept {
    int attempts, count;
    char names[SEG_MAX][48];
    double pbGame[SEG_MAX], pbReal[SEG_MAX];     /* the personal best's split times (cumulative), <0 none */
    double goldGame[SEG_MAX], goldReal[SEG_MAX]; /* the best time of each segment alone, <0 none */
} Kept;

static Kept sKept, sBestKept;
static char sPath[1024];
/* attempts made while <category>.txt was held by another program: joined with what it has once it can be read */
static Kept sLate; /* (attempts 0: none) */
static char sLateBase[1000], sLateCategory[64];

static void fileBase(char* out, size_t size) {
    char name[64];
    const char* cat = portSplitCategoryName(portSplitCategory());
    int n = 0;
    for (; *cat != '\0' && n < (int)sizeof(name) - 1; cat++) {
        const char c = *cat;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '%' || c == ' ' ||
            c == '-') {
            name[n++] = c;
        }
    }
    while (n > 0 && name[n - 1] == ' ') {
        n--;
    }
    name[n] = '\0';
    snprintf(out, size, "%s/splits/%s", portPracticeUserDir(), n > 0 ? name : "splits");
}

const char* portSplitsFilePath(void) {
    char base[1000];
    fileBase(base, sizeof(base));
    snprintf(sPath, sizeof(sPath), "%s.lss", base);
    return sPath;
}

static void noTimes(Kept* k, int i) {
    k->pbGame[i] = k->pbReal[i] = k->goldGame[i] = k->goldReal[i] = -1.0;
}

/* the splits of the category now, with no times yet */
static void listNow(Kept* k) {
    int i, n = portSplitCount();
    memset(k, 0, sizeof(*k));
    k->count = n > SEG_MAX ? SEG_MAX : n;
    for (i = 0; i < k->count; i++) {
        snprintf(k->names[i], sizeof(k->names[i]), "%s", portSplitName(i));
        noTimes(k, i);
    }
}

/* k's numbers from <base>.txt. The splits may have been changed in splits.txt since: with as many as before, a name or
 * two among them others, each keeps its place's times (as LiveSplit does); else those go with their names, a segment's
 * best where the split before it is the same too. *dropped: some times have no split any more. 0: it is there, and
 * can't be read now */
static int readKept(Kept* k, const char* base, int* dropped) {
    Kept was; /* (the page's thread reads them too: none shared) */
    char path[1024], line[256];
    FILE* f;
    int i, j, read, same = 0;
    *dropped = 0;
    snprintf(path, sizeof(path), "%s.txt", base);
    f = portKeptOpen(path, "r", &read); /* (there but not to be read now: not written over) */
    if (f == NULL) {
        return read;
    }
    memset(&was, 0, sizeof(was));
    for (i = 0; i < SEG_MAX; i++) {
        noTimes(&was, i);
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        int at;
        double a, b, c, d;
        char name[48];
        if (sscanf(line, "attempts %d", &at) == 1) {
            k->attempts = at;
        } else if (sscanf(line, "seg %d %lf %lf %lf %lf %47[^\r\n]", &at, &a, &b, &c, &d, name) == 6 && at >= 0 &&
                   at < SEG_MAX) {
            was.count = at + 1 > was.count ? at + 1 : was.count;
            snprintf(was.names[at], sizeof(was.names[at]), "%s", name);
            was.pbGame[at] = a;
            was.pbReal[at] = b;
            was.goldGame[at] = c;
            was.goldReal[at] = d;
        }
    }
    fclose(f);
    if (was.count == k->count) {
        for (i = 0; i < k->count; i++) {
            same += strcmp(was.names[i], k->names[i]) == 0;
        }
        if (same > 0 || k->count == 1) {
            memcpy(k->pbGame, was.pbGame, sizeof(k->pbGame));
            memcpy(k->pbReal, was.pbReal, sizeof(k->pbReal));
            memcpy(k->goldGame, was.goldGame, sizeof(k->goldGame));
            memcpy(k->goldReal, was.goldReal, sizeof(k->goldReal));
            return 1;
        }
    }
    for (i = j = 0; i < was.count; i++) {
        int at = j;
        while (at < k->count && strcmp(was.names[i], k->names[at]) != 0) {
            at++;
        }
        if (at == k->count) {
            *dropped |= was.pbGame[i] >= 0.0 || was.goldGame[i] >= 0.0;
            continue;
        }
        k->pbGame[at] = was.pbGame[i];
        k->pbReal[at] = was.pbReal[i];
        if (i == 0 ? at == 0 : at > 0 && strcmp(was.names[i - 1], k->names[at - 1]) == 0) {
            k->goldGame[at] = was.goldGame[i];
            k->goldReal[at] = was.goldReal[i];
        } else {
            *dropped |= was.goldGame[i] >= 0.0;
        }
        j = at + 1;
    }
    return 1;
}

/* <base>.txt as it is, kept as <base> (before).txt before times are dropped: never over another one there */
static void keepBefore(const char* base) {
    char path[1024], to[1024], part[4096];
    FILE *f, *out;
    size_t n;
    int i, read;
    snprintf(to, sizeof(to), "%s (before).txt", base);
    for (i = 2; i < 100 && portPathKind(to) != 0; i++) {
        snprintf(to, sizeof(to), "%s (before %d).txt", base, i);
    }
    snprintf(path, sizeof(path), "%s.txt", base);
    if ((f = portKeptOpen(path, "rb", &read)) == NULL) {
        return;
    }
    if ((out = portFileWriteOpen(to, "wb")) != NULL) {
        while ((n = fread(part, 1, sizeof(part), f)) > 0) {
            fwrite(part, 1, n, out);
        }
        portFileWriteClose(out, to);
        printf("[splits] the splits are others now: the times before are in %s\n", to);
    }
    fclose(f);
}

/* LiveSplit's TimeSpan: hh:mm:ss.fffffff */
static void span(FILE* f, const char* tag, double seconds) {
    long long ticks;
    if (seconds < 0.0) {
        return;
    }
    ticks = (long long)(seconds * 10000000.0 + 0.5);
    fprintf(f, "<%s>%02lld:%02lld:%02lld.%07lld</%s>", tag, ticks / 36000000000LL, ticks / 600000000LL % 60,
            ticks / 10000000LL % 60, ticks % 10000000LL, tag);
}

static void xmlText(FILE* f, const char* s) {
    for (; *s != '\0'; s++) {
        switch (*s) {
        case '&': fputs("&amp;", f); break;
        case '<': fputs("&lt;", f); break;
        case '>': fputs("&gt;", f); break;
        case '"': fputs("&quot;", f); break;
        default: fputc(*s, f); break;
        }
    }
}

static void writeAll(const char* base, const char* category) {
    char path[1024];
    FILE* f;
    int i;
    snprintf(path, sizeof(path), "%s/splits", portPracticeUserDir());
    makeDir(path);
    snprintf(path, sizeof(path), "%s.txt", base);
    f = portFileWriteOpen(path, "w");
    if (f != NULL) {
        fprintf(f, "# Paper Cut's speedrun splits (the .lss beside it is written from these)\nattempts %d\n",
                sKept.attempts);
        for (i = 0; i < sKept.count; i++) {
            fprintf(f, "seg %d %.4f %.4f %.4f %.4f %s\n", i, sKept.pbGame[i], sKept.pbReal[i], sKept.goldGame[i],
                    sKept.goldReal[i], sKept.names[i]);
        }
        portFileWriteClose(f, path);
    }
    snprintf(path, sizeof(path), "%s.lss", base);
    f = portFileWriteOpen(path, "w");
    if (f == NULL) {
        return;
    }
    fputs("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Run version=\"1.7.0\">\n  <GameIcon />\n", f);
    fputs("  <GameName>Paper Mario: The Thousand-Year Door</GameName>\n  <CategoryName>", f);
    xmlText(f, category);
    fputs("</CategoryName>\n  <LayoutPath>\n  </LayoutPath>\n", f);
    fputs("  <Metadata>\n    <Run id=\"\" />\n    <Platform usesEmulator=\"False\">\n    </Platform>\n"
          "    <Region>\n    </Region>\n    <Variables />\n  </Metadata>\n",
          f);
    fprintf(f, "  <Offset>00:00:00</Offset>\n  <AttemptCount>%d</AttemptCount>\n  <AttemptHistory />\n  <Segments>\n",
            sKept.attempts);
    for (i = 0; i < sKept.count; i++) {
        fputs("    <Segment>\n      <Name>", f);
        xmlText(f, sKept.names[i]);
        fputs("</Name>\n      <Icon />\n      <SplitTimes>\n        <SplitTime name=\"Personal Best\">", f);
        span(f, "RealTime", sKept.pbReal[i]);
        span(f, "GameTime", sKept.pbGame[i]);
        fputs("</SplitTime>\n      </SplitTimes>\n      <BestSegmentTime>", f);
        span(f, "RealTime", sKept.goldReal[i]);
        span(f, "GameTime", sKept.goldGame[i]);
        fputs("</BestSegmentTime>\n      <SegmentHistory />\n    </Segment>\n", f);
    }
    fputs("  </Segments>\n  <AutoSplitterSettings />\n</Run>\n", f);
    portFileWriteClose(f, path);
}

static void less(double* mine, double v) {
    if (v >= 0.0 && (*mine < 0.0 || v < *mine)) {
        *mine = v;
    }
}

/* the attempts made while their file was held, with what it has by now */
static void lateSave(void) {
    static Kept k;
    int i, dropped;
    const int last = sLate.count - 1;
    if (sLate.attempts == 0) {
        return;
    }
    k = sLate;
    k.attempts = 0;
    for (i = 0; i < k.count; i++) {
        noTimes(&k, i);
    }
    if (!readKept(&k, sLateBase, &dropped)) {
        portRecordOwedDevice(lateSave);
        return;
    }
    k.attempts += sLate.attempts;
    for (i = 0; i < k.count; i++) {
        less(&k.goldGame[i], sLate.goldGame[i]);
        less(&k.goldReal[i], sLate.goldReal[i]);
    }
    if (last >= 0 && sLate.pbGame[last] >= 0.0 && (k.pbGame[last] < 0.0 || sLate.pbGame[last] < k.pbGame[last])) {
        memcpy(k.pbGame, sLate.pbGame, sizeof(k.pbGame));
        memcpy(k.pbReal, sLate.pbReal, sizeof(k.pbReal));
    }
    if (dropped) {
        keepBefore(sLateBase);
    }
    sKept = k;
    writeAll(sLateBase, sLateCategory);
    sLate.attempts = 0;
}

void portSplitsSaveRun(int finished) {
    char base[1000];
    int i, read, dropped;
    double prevGame = 0.0, prevReal = 0.0;
    const int n = portSplitCount();
    if (portSplitCategory() == STEPS_CATEGORY || n <= 0) {
        return;
    }
    lateSave();
    fileBase(base, sizeof(base));
    listNow(&sKept);
    read = readKept(&sKept, base, &dropped);
    if (!read && sLate.attempts > 0 && strcmp(base, sLateBase) == 0 && sLate.count == sKept.count) {
        sKept = sLate; /* (and one more while it is held) */
    }
    sKept.attempts++;
    /* the best segments: each made this attempt, against its gold */
    for (i = 0; i < sKept.count && portSplitTime(i) >= 0.0; i++) {
        const double g = portSplitTime(i) - prevGame, r = portSplitRealTime(i) - prevReal;
        if (sKept.goldGame[i] < 0.0 || g < sKept.goldGame[i]) {
            sKept.goldGame[i] = g;
        }
        if (sKept.goldReal[i] < 0.0 || r < sKept.goldReal[i]) {
            sKept.goldReal[i] = r;
        }
        prevGame = portSplitTime(i);
        prevReal = portSplitRealTime(i);
    }
    /* a finished run faster (in game time) than the best: the new best */
    if (finished && i == sKept.count && sKept.count > 0 &&
        (sKept.pbGame[sKept.count - 1] < 0.0 || portSplitTime(sKept.count - 1) < sKept.pbGame[sKept.count - 1])) {
        for (i = 0; i < sKept.count; i++) {
            sKept.pbGame[i] = portSplitTime(i);
            sKept.pbReal[i] = portSplitRealTime(i);
        }
        printf("[splits] a new personal best\n");
    }
    if (!read) {
        sLate = sKept;
        snprintf(sLateBase, sizeof(sLateBase), "%s", base);
        snprintf(sLateCategory, sizeof(sLateCategory), "%s", portSplitCategoryName(portSplitCategory()));
        portRecordOwedDevice(lateSave);
        printf("[splits] the attempts before can't be read now: this one waits for them\n");
        fflush(stdout);
        return;
    }
    if (dropped) {
        keepBefore(base);
    }
    writeAll(base, portSplitCategoryName(portSplitCategory()));
    printf("[splits] attempt %d kept in %s\n", sKept.attempts, portSplitsFilePath());
    fflush(stdout);
}

double portSplitsBest(void) {
    if (portSplitCategory() == STEPS_CATEGORY || portSplitCount() <= 0) {
        return -1.0;
    }
    {
        char base[1000];
        int dropped;
        fileBase(base, sizeof(base));
        listNow(&sBestKept); /* (the page's thread: a copy of its own) */
        readKept(&sBestKept, base, &dropped);
    }
    return sBestKept.count > 0 ? sBestKept.pbGame[sBestKept.count - 1] : -1.0;
}
