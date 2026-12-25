// The remake script reader's lock (port/src/common/remake_script_prep_pc.cpp, the file itself) with stand-in readers,
// without the game or any remake file:
//   clang++ -std=gnu++17 -O1 -I port/include tools/port/remake_script_prep_test.cpp -o preptest && ./preptest
// The game must have its turn by its next frame at 15, 30 and 60 pictures a second with several readers at work (once the
// reader has ended the step it was in: one longer than a frame is told apart, as on a busy PC), never wait for it, and every reader must end; a room change (Restart) and quitting while readers wait must be fine.
#ifndef PREP_FILE // (another version of it, to compare)
#define PREP_FILE "../../port/src/common/remake_script_prep_pc.cpp"
#endif
#include PREP_FILE

#include <algorithm>
#include <cstring>

using Clock = std::chrono::steady_clock;
static double msSince(Clock::time_point t) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}
static void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

static std::atomic<int> sInside{0}, sTwice{0}, sResets{0}, sLoads{0}, sHookEnds{0}, sSteps{40}, sStepEnds{0};

// the reader's own calls, stood in for
extern "C" {
const char* portPracticeUserDir(void) { return ""; }
void rtScriptSetup(const char*, const char*) {}
int rtScriptLoadAll(void) { sLoads++; return 5; }
void rtScriptReset(void) { sResets++; }
int rtScriptRoomCount(void) { return 0; }
const char* rtScriptRoomName(int) { return ""; }
int rtScriptRoom(const char*, const RtStmt**) { return 0; }
int rtRemakeVersion(void) { return RT_REMAKE_SUPPORTED; }
}

// one module's reading: nobody else may be in
static void module(int ms) {
    if (sInside.fetch_add(1) != 0) {
        sTwice++;
    }
    for (const auto t = Clock::now(); msSince(t) < ms;) { // (awake: a sleep is 15 ms on some PCs)
    }
    sInside--;
}
static void stepEnd(void) {
    sStepEnds++;
    portRemakeScriptYield();
}
static void reader(void) { // (a hook: the voices, the NPCs' backs)
    for (int i = 0; i < sSteps; i++) {
        module(5);
        stepEnd();
    }
    sHookEnds++;
}
static void readerB(void) { reader(); }
static void readerC(void) { reader(); }
static void lockReader(int steps) { // (the states table: a blocking lock)
    portRemakeScriptLock();
    for (int i = 0; i < steps; i++) {
        module(5);
        stepEnd();
    }
    portRemakeScriptUnlock();
}
static void tryReader(int steps) { // (the story bridge: asks every 20 ms, then holds on)
    while (!portRemakeScriptTryLock()) {
        sleepMs(20);
    }
    for (int i = 0; i < steps; i++) {
        module(5);
        stepEnd();
    }
    portRemakeScriptUnlock();
}

static int bad;
static void check(bool ok, const char* what, double v) {
    std::printf("%s %s (%.1f)\n", ok ? "ok  " : "FAIL", what, v);
    bad += !ok;
}
static bool until(bool (*f)(), int ms) {
    const auto t = Clock::now();
    while (!f()) {
        if (msSince(t) > ms) {
            return false;
        }
        sleepMs(1);
    }
    return true;
}

// the game at fps: every third frame something asks, and asks again each frame until it has had its turn
static void play(int fps, bool withTry) {
    const int steps = fps == 15 ? 60 : 120;
    std::thread a(lockReader, steps), b(lockReader, steps);
    std::thread c;
    if (withTry) {
        c = std::thread(tryReader, steps);
    }
    sleepMs(20); // (they are at it)
    int worst = 0, turns = 0, asked = 0, frame = 0, ends = 0, passed = 0, slow = 0;
    double call = 0.0;
    const auto start = Clock::now();
    auto next = start;
    for (frame = 0; frame < fps * 2; frame++) {
        next += std::chrono::microseconds(1000000 / fps);
        if (frame % 3 == 0 || asked > 0) {
            const auto t = Clock::now();
            const int got = portRemakeScriptTryLock();
            call = std::max(call, msSince(t));
            if (got) {
                module(0);
                portRemakeScriptUnlock();
                turns++;
                asked = 0;
            } else {
                // (missed again: a step ended since the last ask, and still somebody else had the turn?)
                if (asked > 0) {
                    (sStepEnds > ends ? passed : slow)++;
                }
                ends = sStepEnds;
                asked++;
                worst = std::max(worst, asked);
            }
        }
        std::this_thread::sleep_until(next);
    }
    a.join();
    b.join();
    if (c.joinable()) {
        c.join();
    }
    std::printf("-- %d pictures a second, %d readers: %d turns, readers all ended after %.0f ms\n", fps, withTry ? 3 : 2,
                turns, msSince(start));
    std::printf("     frames without its turn, at most %d; frames in which no step ended: %d\n", worst, slow);
    // (the bridge asks as the game does, so its one turn may come first)
    check(passed <= (withTry ? 1 : 0), "passed over though a reader gave way", passed);
    check(call < 5.0, "the longest ask, ms", call);
}

static int quitRun(const char* how) { // (a process of its own: the readers at work or waiting as it quits)
    static Clock::time_point began;
    std::atexit([] {
        const double ms = msSince(began);
        std::printf("     quitting itself took %.1f ms\n", ms);
        if (ms > 1000.0) {
            std::_Exit(8);
        }
    });
    portRemakeScriptSetRoot("x");
    portRemakeScriptPrepStart();
    portRemakeScriptWaitMs(5000);
    sSteps = 100000;
    portRemakeScriptAddHook(reader);
    sleepMs(50);
    std::thread(lockReader, 100000).detach(); // (blocked)
    sleepMs(50);
    if (std::strcmp(how, "given") == 0) { // (a reader has given way and stands in it)
        while (portRemakeScriptTryLock()) {
            portRemakeScriptUnlock();
        }
        sleepMs(30);
    }
    // (its own time, without the process's start; atexit runs last in, first out: the one above comes after the prep's)
    began = Clock::now();
    std::exit(7);
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc > 2 && std::strcmp(argv[1], "quit") == 0) {
        return quitRun(argv[2]);
    }
    portRemakeScriptSetRoot("x");
    portRemakeScriptPrepStart();
    check(portRemakeScriptWaitMs(5000) == 1, "the first load is done", 1);
    for (int fps : {15, 30, 60}) {
        play(fps, false);
        play(fps, true);
    }
    // two hooks that queue up behind each other: the game still gets in, both end
    portRemakeScriptAddHook(reader);
    portRemakeScriptAddHook(readerB);
    sleepMs(10);
    {
        int got = 0, tries = 0, missed = 0, over = 0, ends = 0;
        double gap = 0.0;
        auto last = Clock::now();
        while (sHookEnds < 2 && tries < 2000) {
            if (portRemakeScriptTryLock()) {
                portRemakeScriptUnlock();
                got++;
                missed = 0;
            } else {
                over += missed > 0 && sStepEnds > ends && msSince(last) < TURN_MS;
                ends = sStepEnds;
                missed++;
            }
            gap = std::max(gap, msSince(last));
            last = Clock::now();
            tries++;
            sleepMs(16);
        }
        std::printf("     %d asks, %d turns, the longest time between two asks %.0f ms\n", tries, got, gap);
        check(sHookEnds == 2 && got > 0, "two queued hooks end, the game's turns", got);
        check(over == 0, "passed over between them", over);
    }
    // nobody comes back for the booked turn: the reader goes on after a quarter second
    {
        const auto t = Clock::now();
        std::thread a(lockReader, 10);
        sleepMs(10);
        portRemakeScriptTryLock() ? portRemakeScriptUnlock() : (void)0;
        a.join();
        check(msSince(t) < 1500.0, "a turn nobody takes ends, ms", msSince(t));
    }
    // a room change (Restart) while one reader is at work, one has given way and one is blocked
    {
        const int loads = sLoads, resets = sResets;
        portRemakeScriptAddHook(readerC);
        std::thread a(lockReader, 40);
        sleepMs(20);
        const int first = portRemakeScriptTryLock();
        if (first) {
            portRemakeScriptUnlock();
        }
        const auto t = Clock::now();
        portRemakeScriptRestart();
        const double call = msSince(t);
        portRemakeScriptPrepStart();
        a.join();
        static int l, r;
        l = loads, r = resets;
        check(call < 5.0, "Restart itself, ms", call);
        check(until([] { return portRemakeScriptReady() == 1 && sLoads > l && sResets > r; }, 20000),
              "read again after it", msSince(t));
    }
    check(sTwice == 0, "two in the reader at once", sTwice);
    for (const char* how : {"work", "given"}) {
        const std::string cmd = std::string("\"") + argv[0] + "\" quit " + how;
        const auto t = Clock::now();
        const int rc = std::system(cmd.c_str());
        check(rc == 7 || rc == 7 << 8, (std::string("quit, a reader ") + (how[0] == 'w' ? "at work" : "has given way") +
              "; ms with the process's start").c_str(), msSince(t));
    }
    std::printf(bad ? "prep: %d wrong\n" : "prep: ok\n", bad);
    return bad != 0;
}
