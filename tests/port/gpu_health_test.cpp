// gpu_health_test: what Aurora does when the graphics go wrong while the game runs (extern/aurora's
// lib/webgpu/device_health.hpp, port/patches/aurora/0138): the count of a GPU that makes no progress, and the
// WebGPU errors nobody asked about; and what the game does then (port/include/port/gpu_lost.h). A made-up clock and made-up errors: no GPU.
//
//   clang++ -std=c++20 -Iextern/aurora/lib -Iport/include tests/port/gpu_health_test.cpp
#include "port/gpu_lost.h" // what the game does about it
#include <webgpu/device_health.hpp>

#include <cstdio>
#include <string>

using namespace std::chrono_literals;
using aurora::webgpu::FrameErrors;
using aurora::webgpu::StallClock;
using Verdict = FrameErrors::Verdict;

static int sFailed;
static void expect(bool ok, const char* what) {
  sFailed += !ok;
  std::printf("%s: %s\n", ok ? "ok" : "FAIL", what);
}

int main() {
  // a wait gives up after 2 s; the game's limit is 60 s
  {
    StallClock c{60s};
    bool stopped = c.timed_out(2s);
    // (the app put away, or the computer asleep, for a minute and more: no wait, so nothing counts)
    stopped = stopped || c.timed_out(2s);
    expect(!stopped && c.waited() == 4s, "two slow waits with a hidden minute between them: the game goes on");
  }
  {
    StallClock c{60s};
    int waits = 0;
    while (waits < 1000 && !c.timed_out(2s)) {
      waits++;
    }
    expect(waits == 29, "every wait timing out for 60 s: stopped at the 30th");
  }
  {
    StallClock c{60s};
    bool stopped = false;
    for (int k = 0; k < 500; k++) {
      for (int w = 0; w < 13; w++) { // (a busy PC: 26 s, then a frame, again and again)
        stopped = stopped || c.timed_out(2s);
      }
      c.progress();
    }
    expect(!stopped, "long waits that each end in a frame never add up");
  }
  {
    FrameErrors e{600};
    expect(e.note(0, "no device") == Verdict::Fatal, "an error before the first frame: fatal, as before");
    expect(e.note(1, "bad bind group") == Verdict::Say, "one after it: said, the game goes on");
    expect(e.note(1, "bad bind group") == Verdict::Quiet, "the same again: not said twice");
    expect(e.note(500, "another") == Verdict::Say, "another one: said");
  }
  {
    FrameErrors e{600};
    int tooMany = 0, at = 0, fatal = 0;
    for (int f = 1; f <= 2000; f++) {
      const Verdict v = e.note(uint64_t(f), "every frame");
      e.note(uint64_t(f), "and a second one in it");
      fatal += v == Verdict::Fatal;
      if (v == Verdict::TooMany) {
        tooMany++;
        at = f;
      }
    }
    expect(tooMany == 1 && at == 600 && fatal == 0, "one in every frame: too many after 600 frames, asked once");
  }
  {
    FrameErrors e{600};
    bool tooMany = false;
    for (int f = 1; f <= 60000; f += 10) {
      tooMany = tooMany || e.note(uint64_t(f), "now and then") == Verdict::TooMany;
    }
    expect(!tooMany, "one in ten frames, for ever: the game goes on");
  }
  for (const int every : {2, 3}) {
    FrameErrors e{600};
    bool tooMany = false;
    for (int f = 1; f <= 60000; f += every) {
      tooMany = tooMany || e.note(uint64_t(f), "every second or third") == Verdict::TooMany;
      e.note(uint64_t(f), "and a second one in it");
    }
    expect(!tooMany, every == 2 ? "one in every second frame, for ever: the game goes on"
                                : "one in every third frame, for ever: the game goes on");
  }
  {
    FrameErrors e{600};
    int at = 0;
    for (int f = 1; f <= 2000 && at == 0; f++) { // (one in 50 told a frame late, with the next one's)
      const bool late = f % 50 == 0;
      at = !late && e.note(uint64_t(f), "every frame") == Verdict::TooMany ? f : 0;
    }
    expect(at >= 600 && at <= 602, "one in every frame, now and then a frame late: too many all the same");
  }
  {
    FrameErrors e{1000000};
    size_t said = 0;
    for (int f = 1; f <= 1000; f++) {
      said += e.note(uint64_t(f), "error " + std::to_string(f)) == Verdict::Say;
    }
    expect(said == FrameErrors::MaxSaid, "a new message each time: the log isn't flooded");
  }
  {
    const long long now = 29000000;
    expect(portGpuLostCount(0, 0, now) == 1, "the first loss ever: 1");
    expect(portGpuLostCount(1, now - 3, now) == 2, "another 3 minutes on: 2");
    expect(portGpuLostCount(5, now - 11, now) == 1, "one 11 minutes on: 1 again");
    expect(portGpuLostCount(1, now + 60, now) == 1, "the clock put back: 1");
    expect(portGpuLostCount(9, now, now) == 9, "never past the setting's 9");
    expect(portGpuLostPlan(1, 1) == PORT_GPU_LOST_RESTART, "a computer's first loss: started again");
    expect(portGpuLostPlan(1, 2) == PORT_GPU_LOST_ASK, "its second: asked, never round and round");
    expect(portGpuLostPlan(0, 1) == PORT_GPU_LOST_CLOSE, "a phone's app: said, and closed");
  }
  {
    // a driver that never comes back from a call: once a second from the freeze watch's report (30 s) on
    const auto run = [](auto worker) { // worker(second): {busy, done, making}; the seconds until it ends the program
      PortGpuHang h{};
      for (int s = 1; s <= 3600; s++) {
        const auto [busy, done, making] = worker(s);
        if (portGpuHangTick(&h, busy, done, making, 30)) {
          return s;
        }
      }
      return 0;
    };
    struct Now {
      int busy;
      unsigned done;
      int making;
    };
    const int hung = run([](int) { return Now{1, 5000, 0}; });
    expect(hung == 60 || hung == 61, "the same piece of work for a minute: the driver never comes back");
    expect(run([](int s) { return Now{1, 5000u + s / 50, 0}; }) == 0, "a piece finished every 50 s: slow, not hung");
    expect(run([](int s) { return Now{1, 5000u + s / 200, 1}; }) == 0,
           "a phone's pipelines, 200 s each, one after another: not hung");
    const int building = run([](int) { return Now{1, 5000, 1}; });
    expect(building >= 300 && building <= 301, "one pipeline for five minutes: hung too");
    expect(run([](int) { return Now{0, 5000, 0}; }) == 0, "the render worker idle: something else keeps the game");
    expect(run([](int s) { return Now{s < 50 ? 1 : s < 60 ? 0 : 1, 5000, 0}; }) >= 118, "counted anew once it was idle");
  }
  std::printf("%s\n", sFailed == 0 ? "gpu_health_test: ok" : "gpu_health_test: FAILED");
  return sFailed != 0;
}
