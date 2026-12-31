// The remake room scripts' one prep thread (port/remake_script_prep.h).
#include "port/remake_script_prep.h"
#include "port/remake_elf.h"
#include "port/remake_script.h"

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

extern "C" const char* portPracticeUserDir(void);

namespace {

// The lock around every rt* call. A plain mutex gave a reader that let go for a frame's TryLock no say in who came
// next: another reader blocked on it took it at once, and the two could pass it on past the game for as long as they
// ran. Here a TryLock that comes back empty books the next turn: the reader that gives way (portRemakeScriptYield)
// keeps every blocked reader off, itself too, until that turn was had or TURN_MS are over (nobody asked again).
// Then the readers that gave way go on before the ones not begun, so two of them never take turns at each other's
// cost, and each ends. The game's thread only ever asks: m is held for a few instructions, never over a wait
constexpr int TURN_MS = 250; // a frame at 4 pictures a second
struct Gate {
    std::mutex m;
    std::condition_variable cv;
    bool held = false;
    bool wanted = false; // a TryLock came back empty since the last one that didn't
    bool booked = false; // given way for it: only a TryLock gets in
    int resuming = 0;    // readers that gave way and want on
    bool quitting = false;

    // (at quit the reader's statics go: a thread that would read again stays here for good)
    void parkIfQuitting(std::unique_lock<std::mutex>& l) {
        if (quitting) {
            l.unlock();
            for (;;) {
                std::this_thread::sleep_for(std::chrono::hours(1));
            }
        }
    }
    void lock() {
        std::unique_lock<std::mutex> l(m);
        cv.wait(l, [this] { return quitting || (!held && !booked && resuming == 0); });
        parkIfQuitting(l);
        held = true;
    }
    bool try_lock() {
        std::lock_guard<std::mutex> l(m);
        if (held || quitting) {
            wanted = true;
            return false;
        }
        held = true;
        wanted = booked = false;
        return true;
    }
    void unlock() {
        {
            std::lock_guard<std::mutex> l(m);
            held = false;
        }
        cv.notify_all();
    }
    void giveWay() {
        std::unique_lock<std::mutex> l(m);
        if (quitting) {
            held = false;
            cv.notify_all();
            parkIfQuitting(l);
        }
        if (!wanted) {
            return;
        }
        held = false;
        booked = true;
        resuming++;
        cv.wait_for(l, std::chrono::milliseconds(TURN_MS), [this] { return quitting || !booked; });
        booked = wanted = false; // (had, or nobody came: one that still wants it asks again)
        cv.notify_all();
        cv.wait(l, [this] { return quitting || !held; });
        parkIfQuitting(l);
        resuming--;
        held = true;
    }
    // no reader goes on after this; waits for the one at work to end its step
    void quit() {
        std::unique_lock<std::mutex> l(m);
        quitting = true;
        cv.notify_all();
        cv.wait(l, [this] { return !held; });
    }
};
Gate& sScript = *new Gate; // (never destroyed: threads may wait in it as the game quits)
// (never destroyed, as sScript: the thread waits on them as the program ends)
std::mutex& sCtl = *new std::mutex; // the fields below
std::condition_variable& sCv = *new std::condition_variable;
std::string sRoot;  // the remake folder the models are read from ("": the remake music folder's)
bool sStarted = false;
bool sWantLoad = false;
bool sWantReset = false;
bool sLoaded = false; // Setup + LoadAll done since the last reset (or under way)
int sState = 0;
std::vector<PortRemakeScriptHook> sHooks;
std::vector<PortRemakeScriptHook> sPending; // added after the rows were read: run once on the thread

void loop() {
    for (;;) {
        std::unique_lock<std::mutex> c(sCtl);
        sCv.wait(c, [] { return sWantLoad || sWantReset || !sPending.empty(); });
        if (sWantReset) {
            sWantReset = false;
            c.unlock();
            std::lock_guard<Gate> s(sScript);
            rtScriptReset();
            continue;
        }
        if (sWantLoad) {
            sWantLoad = false;
            sPending.clear(); // (they run with the others below)
            const std::vector<PortRemakeScriptHook> hooks = sHooks;
            const std::string root = sRoot;
            c.unlock();
            int n;
            {
                std::lock_guard<Gate> s(sScript);
                const char* user = portPracticeUserDir();
                rtScriptSetup(root.empty() ? nullptr : root.c_str(),
                              user != nullptr && user[0] != '\0' ? user : nullptr);
                n = rtScriptLoadAll();
                for (PortRemakeScriptHook h : hooks) {
                    if (n >= 0) {
                        h();
                    }
                }
            }
            std::printf("[remake] room scripts: %d rows%s\n", n, n < 0 ? " (the remake's files can't be read)" : "");
            c.lock();
            if (!sWantLoad && !sWantReset) {
                sState = n >= 0 ? 1 : -1;
            }
            sCv.notify_all();
            continue;
        }
        const std::vector<PortRemakeScriptHook> run = sPending;
        sPending.clear();
        const bool ok = sState == 1;
        c.unlock();
        if (ok) {
            std::lock_guard<Gate> s(sScript);
            for (PortRemakeScriptHook h : run) {
                h();
                sScript.giveWay(); // (the next hook is another reader)
            }
        }
    }
}
} // namespace

extern "C" {

int portRemakeScriptPrepStart(void) {
    bool rooted;
    {
        std::lock_guard<std::mutex> c(sCtl);
        if (sStarted && sLoaded) {
            return 1;
        }
        rooted = !sRoot.empty();
    }
    // (a folder given by SetRoot is one its caller found to be the supported release; without one, the remake music
    // folder's files are checked here: rtRemakeVersion reads the root remake_elf holds now, which in tests and on a
    // warp straight into a room is not the models' folder)
    if (!rooted && rtRemakeVersion() != RT_REMAKE_SUPPORTED) {
        return 0;
    }
    std::lock_guard<std::mutex> c(sCtl);
    if (!sStarted) {
        sStarted = true;
        std::thread(loop).detach();
        // (at quit: wait out the step under way and keep the thread off the reader's statics while they are destroyed)
        std::atexit([] { sScript.quit(); });
    }
    if (!sLoaded) {
        sLoaded = true;
        sWantLoad = true;
        sState = 0;
        sCv.notify_all();
    }
    return 1;
}

int portRemakeScriptReady(void) {
    std::lock_guard<std::mutex> c(sCtl);
    return sState;
}

int portRemakeScriptWait(void) {
    if (!portRemakeScriptPrepStart()) {
        return -1;
    }
    std::unique_lock<std::mutex> c(sCtl);
    sCv.wait(c, [] { return sState != 0 || !sLoaded; });
    if (sState != 1) {
        return -1;
    }
    c.unlock();
    std::lock_guard<Gate> s(sScript);
    int n = 0;
    for (int i = 0; i < rtScriptRoomCount(); i++) {
        const int k = rtScriptRoom(rtScriptRoomName(i), nullptr);
        n += k > 0 ? k : 0;
    }
    return n;
}

int portRemakeScriptWaitMs(int ms) {
    std::unique_lock<std::mutex> c(sCtl);
    if (!sLoaded && sStarted) { // (after a restart: the room that asks starts the load again)
        c.unlock();
        portRemakeScriptPrepStart();
        c.lock();
    }
    if (!sLoaded) {
        return sState;
    }
    sCv.wait_for(c, std::chrono::milliseconds(ms), [] { return sState != 0 || !sLoaded; });
    return sState;
}

void portRemakeScriptSetRoot(const char* root) {
    std::lock_guard<std::mutex> c(sCtl);
    sRoot = root != nullptr ? root : "";
}

int portRemakeScriptTryLock(void) {
    return sScript.try_lock() ? 1 : 0;
}
int portRemakeScriptTryLockMs(int ms) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms > 0 ? ms : 0);
    for (;;) {
        if (portRemakeScriptTryLock()) {
            return 1;
        }
        if (std::chrono::steady_clock::now() >= until) {
            return 0;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
void portRemakeScriptLock(void) { sScript.lock(); }
void portRemakeScriptUnlock(void) { sScript.unlock(); }
void portRemakeScriptYield(void) { sScript.giveWay(); }

void portRemakeScriptAddHook(PortRemakeScriptHook hook) {
    if (hook == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> c(sCtl);
    for (PortRemakeScriptHook h : sHooks) {
        if (h == hook) {
            return;
        }
    }
    sHooks.push_back(hook);
    if (sLoaded) { // (a load under way copied the list before: this one runs after it)
        sPending.push_back(hook);
        sCv.notify_all();
    }
}

void portRemakeScriptRestart(void) {
    std::lock_guard<std::mutex> c(sCtl);
    sState = 0;
    sLoaded = false; // (the next portRemakeScriptPrepStart with supported files loads again)
    sWantLoad = false;
    if (sStarted) {
        sWantReset = true;
        sCv.notify_all();
    }
}

} // extern "C"
