// Crowd Control's YouTube chat after failures: the same key and stream are asked again after a wait, another key or an
// address put right at once (crowd_chat.cpp as it is, fed a recording of refusals; its network a stub each).
#include "../../port/archipelago/websocket.h"
#include "../../port/settings/features/crowd_chat.h"
#include "port/http.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>

static int sFailures, sChecks;
#define CHECK(c)                                                                                                       \
  do {                                                                                                                 \
    sChecks++;                                                                                                         \
    if (!(c)) {                                                                                                        \
      sFailures++;                                                                                                     \
      std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);                                                \
    }                                                                                                                  \
  } while (0)

extern "C" const char* portTr(const char* english) { return english; }
extern "C" const char* portTrf(const char* english, ...) {
  static char text[1024];
  va_list args;
  va_start(args, english);
  std::vsnprintf(text, sizeof(text), english, args);
  va_end(args);
  return text;
}

// (no network: every answer is the recording's)
namespace port_http {
bool validUrl(const std::string&) { return false; }
bool get(const std::string&, const Sink&, uint64_t, Progress*, std::string&, const char*) { return false; }
bool post(const std::string&, const std::string&, const char*, std::vector<uint8_t>&, int&, uint64_t, std::string&) {
  return false;
}
} // namespace port_http
namespace port_ap {
bool WebSocket::secureSupported() { return false; }
std::unique_ptr<WebSocket> WebSocket::create() { return nullptr; }
} // namespace port_ap
namespace port_crowd {
bool chatInBattle() { return false; }
} // namespace port_crowd

// a try with that key and stream: what its status line said first
static std::string tryOnce(const std::string& where, bool ok) {
  std::string first, error;
  const auto chat = port_crowd::makeChatSource(port_crowd::kYoutube, where);
  chat->say = [&](const std::string& t) { first = first.empty() ? t : first; };
  CHECK(chat->connect(error) == ok);
  chat->disconnect();
  return first;
}
static bool waited(const std::string& said) { return said.rfind("Not connected", 0) == 0; }

int main(int argc, char** argv) {
  if (argc < 2) return 2;
#ifdef _WIN32
  _putenv_s("TTYD_CROWD_FAKE_YOUTUBE", argv[1]); // (its waits are a second each)
#else
  setenv("TTYD_CROWD_FAKE_YOUTUBE", argv[1], 1);
#endif
  if (FILE* f = std::fopen(argv[1], "wb")) {
    std::fputs("http 400 {}\n", f); // (every answer)
    std::fclose(f);
  }
  const std::string wrong = "AIzaWrongWrongWrongWrongWrongWrongWrong\nPCtestVid01";
  const std::string right = "AIzaRightRightRightRightRightRightRight\nPCtestVid01";
  CHECK(!waited(tryOnce(wrong, false)));
  CHECK(waited(tryOnce(wrong, false)));
  CHECK(waited(tryOnce(wrong, false)));
  CHECK(!waited(tryOnce(right, false))); // the key put right: asked at once
  CHECK(waited(tryOnce(right, false)));
  CHECK(!waited(tryOnce("AIzaRightRightRightRightRightRightRight\nPCtestVid02", false))); // the address put right
  std::printf("crowd_youtube_test: %d checks, %d failed\n", sChecks, sFailures);
  return sFailures != 0;
}
