// The Modes tab's daily seed (port/include/port/party.h, docs/MODES.md): the same randomizer seed and challenge
// rules for everyone each day, from the date (UTC), and a results board on the relay (port/relay/src/index.js,
// "/daily/<YYYYMMDD>").
//
// The day's game: Paper Cut's open world (the built-in randomizer's, port/archipelago/ttyd_rando.h; only its
// settings are written here) with the seed "DAILY-YYYYMMDD", and two of the challenge rules drawn from the
// date, every other rule at its default, so every player's file is the same game. "Play today's seed" keeps
// the player's own settings (<user>/daily_before.txt) and puts them back on "Put my settings back". The goal:
// portDailyGoalStars() Crystal Stars, of any of the open world's chapters (the file's goal set to it, so the
// logic makes that many reachable); the clock is the file's frames (daily_aurora.c). A finished time can be
// sent to the day's board, the best per name kept.
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/detach.h"
#include "port/companion_menu.h"
#include "port/gameplus.h"
#include "port/http.h"
#include "port/master_quest.h"
#include "port/party.h"
#include "port/pause_forms.h"
#include "port/playmodes.h"
#include "port/restart.h"
#include "port/resume.h"
#include "port/save_files.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/versions.h"
#include "../../archipelago/ttyd_rando.h"
#include "../../archipelago/daily_day.h"
#include "../../archipelago/rando_link.h"
#include "../file_util.h"
#include "../settings_ui.h"
#include "daily_board.h"
#include "../relay_util.h"

#include <imgui.h>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using portui::hint;

namespace {

constexpr const char* kTab = "Modes";

struct Rule {
  const char* key;
  int value;
  const char* label; // English
};

// the rules a day may draw (two of them)
const Rule kDrawn[] = {
    {"remix_enemies", 1, "Remix: each field enemy's fight drawn from its area's fights"},
    {"remix_badge_draft", 1, "A badge draft at each chapter's title card"},
    {"challenge_no_battle_items", 1, "No items in battle"},
    {"challenge_guard", 1, "Superguards only (no plain Guard)"},
    {"challenge_commands", 1, "Harder attack commands"},
    {"difficulty", 2, "Hard enemies (HP and attacks 150 %)"},
};
static_assert(std::size(kDrawn) == size_t(ttyd_rando::kDayRules), "the date draws from these (daily_day.h)");

// every rule a daily sets (the drawn ones, or their defaults), so all players' games match
const char* const kKeys[] = {"difficulty",        "ac_attack_assist", "ac_guard_assist",           "gameover_retry",
                             "challenge_ohko",    "challenge_guard",  "challenge_commands",        "challenge_no_battle_items",
                             "remix_enemies",     "remix_badge_draft", "remix_seed",               "hardcore_next",
                             "master_quest"};

} // namespace
extern "C" int portSettingsPlayKeys(const char** keys, int max); // settings_ui.cpp
extern "C" int portConsoleAccurateKept(const char* key, int* value); // console_accurate.cpp (-1: not known now)
namespace {

// what a daily sets: its rules above, and every setting marked "changes play" (Run speed, the
// walk boost, the EXP and coin multipliers, Faster battles...) at its default, so a time on the
// board is the same game for everyone
std::vector<std::string> dailyKeys() {
  std::vector<std::string> out(std::begin(kKeys), std::end(kKeys));
  const char* play[256];
  const int n = portSettingsPlayKeys(play, 256);
  for (int i = 0; i < n; i++) {
    if (std::find(out.begin(), out.end(), play[i]) == out.end()) {
      out.push_back(play[i]);
    }
  }
  return out;
}

// a daily key's value now (a declared setting, or Run speed's field); false: not known here
bool dailyValue(const std::string& key, int* v) {
  if (const int* p = portSettingsFind(key.c_str())) {
    *v = *p;
    return true;
  }
  if (key == "run_speed") {
    *v = portSettings()->runSpeed;
    return true;
  }
  return false;
}

// ... the player's own: in a room its host's rules are in place, and his are back once he leaves it
bool ownValue(const std::string& key, int* v) {
  int own = 0;
  if (!dailyValue(key, v)) {
    return false;
  }
  const int held = portStateSyncRuleOwn(key.c_str(), &own);
  if (held == 1) {
    *v = own;
  } else if (held == 2) { // (he has none: its default then)
    portSettingsDefault(key.c_str(), v);
  }
  return true;
}
// (in a room: for once he has left it)
void ownSet(const std::string& key, int v) {
  if (!portStateSyncRuleSetOwn(key.c_str(), v)) {
    portSettingsSetKey(key.c_str(), std::to_string(v).c_str());
  }
}

// (what the day fixes in the randomizer's settings: daily_day.h's table)
using ttyd_rando::Day;
using ttyd_rando::DayKept;
using ttyd_rando::dayOf;

// the rules' settings declared (the challenge and remix ones are declared where they're first used)
void declareRules() {
  portChallengeDeclare();
  portRemixDeclare();
  portMasterQuestDeclare();
}

int valueFor(const Day& d, const char* key) {
  for (int k : d.rule) {
    if (std::strcmp(kDrawn[k].key, key) == 0) {
      return kDrawn[k].value;
    }
  }
  if (std::strcmp(key, "remix_seed") == 0) {
    return d.date % 100000;
  }
  int def = 0;
  portSettingsDefault(key, &def);
  return def;
}

std::string beforePath() { return std::string(portSettingsUserPath()) + "/daily_before.txt"; }

bool haveBefore() { return portPathKind(beforePath().c_str()) == 1; }

// ... as text ("" none). read false: it is there and can't be read now (portfile::readKept)
std::string beforeText(bool& read) { return portfile::readKept(beforePath(), read); }

const char kNotKept[] = "Your settings couldn't be saved, so the seed isn't set.";
const char kBack[] = "Your own randomizer and challenge settings are back.";
const char kNotRead[] = "Your settings from before couldn't be read.";
const char kNotBack[] = "Your settings are back but couldn't be saved. Try again.";

bool sBeforeSeen = false; // (portDailyKept has read it, and only this file writes it)

bool beforeWrite(const std::string& text) {
  sBeforeSeen = false;
  FILE* f = portFileWriteOpen(beforePath().c_str(), "w"); // (to .tmp, renamed over it once whole)
  if (f != nullptr) {
    std::fputs(text.c_str(), f);
  }
  return f != nullptr && portFileWriteClose(f, beforePath().c_str());
}

void beforeRemove() {
  sBeforeSeen = false;
  portRemove(beforePath().c_str());
}

// the player's own settings kept, then the day's put in place. False: they couldn't be kept, so nothing is changed
bool playDay(const Day& d) {
  declareRules();
  PortRandoSettings* s = portRandoSettings(portSettingsUserPath());
  // (kept by an older version: what it didn't name it left as it was, so that is still the player's)
  bool read = false;
  const std::string before = beforeText(read);
  if (!read || portRandoSettingsUnread()) {
    return false; // (his own, there and not to be read now: the day's in place would be taken for them)
  }
  DayKept kept = ttyd_rando::dayKeptOf(before);
  if (before.empty()) {
    kept.hasOf = true;
    kept.of = portSaveFilesSettingsOf();
  }
  ttyd_rando::dayKeep(kept, *s);
  for (const std::string& key : dailyKeys()) {
    int v = 0;
    if (!kept.hasSetting(key) && ownValue(key, &v)) {
      if (portConsoleAccurateKept(key.c_str(), &v) < 0) { // (the player's own, not the original's that mode has in place)
        return false; // (its file can't be read now)
      }
      kept.settings.emplace_back(key, v);
    }
  }
  const std::string text = ttyd_rando::dayKeptText(kept);
  if (text != before && !beforeWrite(text)) { // (a full disk)
    return false;
  }
  if (!portSaveFilesSettingsDay()) { // (before they are in settings.txt: else a file saved meanwhile takes them for its own)
    if (before.empty()) {
      beforeRemove();
    } else if (text != before) {
      beforeWrite(before);
    }
    return false;
  }
  ttyd_rando::daySet(d, *s);
  portRandoSaveSettings();
  for (const std::string& key : dailyKeys()) {
    int v = 0;
    if (dailyValue(key, &v)) {
      ownSet(key, valueFor(d, key.c_str()));
    }
  }
  portSettingsApply();
  portSettingsSave();
  return true;
}

// (what to say: kBack, or what kept them from coming back)
const char* putBack() {
  bool read = false;
  const std::string before = beforeText(read);
  if (!read || !haveBefore() || portRandoSettingsUnread()) {
    return kNotRead;
  }
  const DayKept kept = ttyd_rando::dayKeptOf(before);
  ttyd_rando::dayPutBack(kept, *portRandoSettings(portSettingsUserPath()));
  // (whose they were isn't in one kept by 0.7.1 or older: all set, and taken for changes of the file played, as there)
  const bool all = !kept.hasOf || portSaveFilesPutBackBegin(kept.of.c_str(), 1) != 0;
  for (const auto& [key, value] : kept.settings) {
    int now = 0;
    if (dailyValue(key, &now) && (all || !portSaveFilesPerFile(key.c_str()))) {
      ownSet(key, value);
    }
  }
  if (!kept.hasOf) {
    beforeRemove();
  }
  const bool rando = portRandoSaveSettings() != 0;
  portSettingsApply();
  portSettingsSave();
  if (kept.hasOf) {
    if (!portSaveFilesPutBackEnd() || !rando) {
      return kNotBack;
    }
    beforeRemove(); // (only once settings.txt has them: ended before, there is nothing else to go by)
  }
  return kBack;
}

// to the title, for a new file; the file played now as it is, for Continue
void restartNow() {
  portResumeFlush();
  portRestartRequest(PORT_RESTART_TITLE);
}

// the first of the day's settings (its rules, every setting that changes play) that isn't as the day has it, "" none.
// played: of those only the player moves (daily_day.h's dayRulePlayed)
std::string ruleOther(const Day& d, bool played = false) {
  declareRules();
  for (const std::string& key : dailyKeys()) {
    int v = 0;
    if (played && !ttyd_rando::dayRulePlayed(key)) {
      continue;
    }
    if (ownValue(key, &v) && v != valueFor(d, key.c_str())) {
      return key;
    }
  }
  return "";
}

// (these change nothing in a battle shared with others: how fast one walks, and battles sped up, which shared ones never are)
bool alonePlayed(const std::string& key) {
  return key == "run_speed" || key == "walk_boost" || key == "battle_speed";
}

// in a friend's room: the first of the host's rules that makes the day easier than it is, or leaves one of its own out, ""
// none. Of those in place in the player's own file too (what a battle pays, how hard enemies are); shared: a battle shared
// there is fought on all of the host's. Harder ones are no gain
std::string roomEasier(const Day& d, bool shared) {
  std::vector<std::pair<std::string, int>> host;
  for (int i = 0, n = portStateSyncRuleDiffs(); i < n; i++) {
    int own = 0, theirs = 0;
    const char* key = portStateSyncRuleDiffAt(i, &own, &theirs);
    if (key != nullptr && ttyd_rando::dayRulePlayed(key) &&
        ((shared && !alonePlayed(key)) || portStateSyncRuleOwn(key, &own) != 0)) {
      host.emplace_back(key, theirs);
    }
  }
  const auto now = [&](const char* key) {
    int v = 0;
    for (const auto& [name, value] : host) {
      if (name == key) {
        return value;
      }
    }
    ownValue(key, &v);
    return v;
  };
  for (const auto& [key, value] : host) {
    const int day = valueFor(d, key.c_str());
    if (key == "remix_seed") {
      if (value != day && (valueFor(d, "remix_enemies") != 0 ||
                           (valueFor(d, "remix_badge_draft") != 0 && now("remix_badge_draft") != 0))) {
        return key; // (the day's draw: another seed is another day's)
      }
    } else if (key.compare(0, 10, "difficulty") == 0) { // (gameplus_pc.c's difficultyPercent; 3 the player's own numbers)
      const int hard = now("difficulty"), needs = valueFor(d, "difficulty") == 2 ? 150 : 100;
      const int hp = hard == 1 ? 75 : hard == 2 ? 150 : hard == 3 ? now("difficulty_enemy_hp") : hard == 4 ? 300 : 100;
      const int attack = hard == 1 ? 50 : hard == 3 ? now("difficulty_enemy_attack") : hp;
      if (hp < needs || attack < needs) {
        return key;
      }
    } else if (key.compare(0, 10, "challenge_") == 0 || key == "remix_enemies") {
      if (value < day) { // (a higher one is harder: no guarding at all, the hardest commands)
        return key;
      }
    } else if (key != "master_quest" && value > day) { // (the badge draft with them: it gives badges)
      return key;
    }
  }
  return "";
}

// (anything of it moved since: not the day's game)
bool dayInPlace(const Day& d) {
  return ttyd_rando::dayOther(d, *portRandoSettings(portSettingsUserPath())) == nullptr && ruleOther(d).empty();
}

std::string clock(unsigned long long ms) {
  char text[32];
  std::snprintf(text, sizeof(text), "%llu:%02llu:%02llu.%01llu", ms / 3600000, ms / 60000 % 60, ms / 1000 % 60,
                ms / 100 % 10);
  return text;
}

unsigned long long msOf(unsigned frames) { return static_cast<unsigned long long>(frames) * 1000ull / 60ull; }

std::string dateText(int date) {
  char text[16];
  portDateShownYmd(date / 10000, date / 100 % 100, date % 100, text, sizeof(text)); // (the language's order)
  return text;
}

// --- the board ------------------------------------------------------------------

struct Entry {
  unsigned long long ms;
  std::string name, game;
};

std::mutex sLock;
std::vector<Entry> sBoard;
int sBoardDate = 0, sBoardCount = 0, sYourRank = 0, sBoardLogic = 0;
std::string sBoardError;
const char kNoBoard[] = "This version's results board isn't available yet. No time was sent.";
std::atomic<bool> sBusy{false};
char sName[32] = "";
bool sNameRead = false;
std::string sMessage;

std::string namePath() { return std::string(portSettingsUserPath()) + "/daily_name.txt"; }

void readName() {
  if (sNameRead) {
    return;
  }
  sNameRead = true;
  if (FILE* f = portFopen(namePath().c_str(), "r")) {
    if (std::fgets(sName, sizeof(sName), f) != nullptr) {
      sName[std::strcspn(sName, "\r\n")] = '\0';
    }
    std::fclose(f);
  }
}

void saveName() {
  if (FILE* f = portFileWriteOpen(namePath().c_str(), "w")) {
    std::fprintf(f, "%s\n", sName);
    portFileWriteClose(f, namePath().c_str()); // (whole or not at all: a full disk keeps the old file)
  }
}

using portrelay::relayBase;

using portrelay::percent;

using portrelay::unpercent;

// the relay keeps this date's board for this logic: its answer's second line says so. An older relay ignores the
// word, shows the board of logic 2 and would take a time for it
bool splitAnswer(const std::vector<uint8_t>& body, int date, int logic) {
  const std::string text(body.begin(), body.end());
  int gotDate = 0, count = 0, gotLogic = 0;
  const size_t line = text.find('\n');
  return line != std::string::npos && std::sscanf(text.c_str(), "daily %d %d", &gotDate, &count) == 2 &&
         gotDate == date && std::sscanf(text.c_str() + line + 1, "logic %d", &gotLogic) == 1 && gotLogic == logic;
}

// "daily <DATE> <COUNT> [<YOUR RANK>]", from logic 3 on "logic <N>", then "<rank> <ms> <name> <game>" lines.
// send: the time's own words ("" only a look). From logic 3 on a time goes out only once a look at the board came back
// as this logic's
void fetchBoard(std::string url, std::string send, int date, int logic) {
  std::vector<uint8_t> body;
  std::string error;
  const bool split = logic > ttyd_rando::kLinkOldLogic;
  if (split) {
    url += "?logic=" + std::to_string(logic);
  }
  bool ok = true, apart = true;
  if (split || send.empty()) {
    ok = port_http::fetch(url, body, 64 * 1024, error);
    apart = !ok || !split || splitAnswer(body, date, logic);
  }
  if (ok && apart && !send.empty()) {
    body.clear();
    ok = port_http::fetch(url + (split ? "&" : "?") + send, body, 64 * 1024, error);
    apart = !ok || !split || splitAnswer(body, date, logic);
  }
  std::lock_guard<std::mutex> lock(sLock);
  if (!ok) {
    std::printf("[daily] board %08d: not fetched (%s)\n", date, error.c_str());
    std::fflush(stdout);
    sBoardError = error;
    sBusy = false;
    return;
  }
  if (!apart) {
    std::printf("[daily] board %08d: the relay has none for logic %d%s\n", date, logic,
                send.empty() ? "" : ": the time not sent");
    std::fflush(stdout);
    sBoardError = kNoBoard;
    sBoard.clear();
    sBoardDate = sBoardCount = sYourRank = 0;
    sBusy = false;
    return;
  }
  const std::string text(body.begin(), body.end());
  std::vector<Entry> got;
  int count = 0, rank = 0, gotDate = 0, mine = 0;
  bool header = false;
  size_t at = 0;
  while (at < text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) {
      end = text.size();
    }
    const std::string line = text.substr(at, end - at);
    at = end + 1;
    char word[16] = "", name[96] = "", game[16] = "";
    unsigned long long ms = 0;
    int n = 0, r = 0;
    if (std::sscanf(line.c_str(), "daily %d %d %d", &gotDate, &count, &rank) >= 2) {
      header = true;
    } else if (std::sscanf(line.c_str(), "%d %llu %95s %15s", &r, &ms, name, game) >= 3) {
      got.push_back({ms, unpercent(name), game});
      if (mine == 0 && sName[0] != '\0' && got.back().name == sName) {
        mine = r; // (a look without a time sent names no rank: the line with this name does)
      }
    }
    (void)word;
    (void)n;
  }
  if (header && rank == 0) {
    // a look (the Board button's): your rank from your line on it, else the one your time got that day, so a
    // refresh never loses it
    rank = mine > 0 ? mine : (sBoardDate == (gotDate != 0 ? gotDate : date) && sBoardLogic == logic ? sYourRank : 0);
  }
  std::printf("[daily] board %08d: %s, %d finished, %d shown, your rank %d\n", date,
              header ? "fetched" : "not understood", count, int(got.size()), rank);
  std::printf("[daily] board %08d: logic %d%s\n", date, logic, send.empty() ? "" : ", a time sent");
  std::fflush(stdout);
  if (!header) {
    sBoardError = "The board's answer wasn't understood.";
  } else {
    sBoard = got;
    sBoardDate = gotDate != 0 ? gotDate : date;
    sBoardCount = count;
    sYourRank = rank;
    sBoardLogic = logic;
    sBoardError.clear();
  }
  sBusy = false;
}

static int sBoardFrames; // the page's frames drawn (section)
bool sAsked = false;     // a board asked for this run (portDailyBoardView)

// the logic of the day's places: the day's file's own when it's the one in play, else a new file's
int logicOf(int date) {
  return portDailyFileDate() == date ? portDailyFileLogic() : ttyd_rando::Options::kPcLogicVersion;
}

void askBoard(int date, unsigned long long sendMs, int logic) {
  if (sBusy) {
    return;
  }
  const std::string base = relayBase();
  if (base.empty()) {
    std::lock_guard<std::mutex> lock(sLock);
    sBoardError = "This build has no relay.";
    return;
  }
  char path[64];
  std::snprintf(path, sizeof(path), "/daily/%08d", date);
  std::string send;
  if (sendMs > 0) {
    char game[8];
    std::snprintf(game, sizeof(game), "%.6s", portVersionSelf()->id);
    send = "name=" + percent(sName) + "&ms=" + std::to_string(sendMs) + "&game=" + game + "&v=" + PORT_VERSION;
  }
  sBusy = true;
  sAsked = true;
  portDetach(fetchBoard, base + path, send, date, logic);
}

const char kOtherFile[] = "This file has a daily seed, but not the day's other choices: its time doesn't count for the day.";

// --- the page ---------------------------------------------------------------------

void section(int inGame) {
  readName();
  sBoardFrames++;
  const Day today = dayOf(portDailyToday());
  ImGui::TextWrapped(portTr("The same seed and challenge rules for everyone each day: Paper Cut's open world "
                            "from the day's seed, with two rules drawn from the date. The goal is any %d Crystal "
                            "Stars, from whichever of the open world's chapters; the clock is the file's own, every "
                            "frame played. Send your time to the day's board."),
                     portDailyGoalStars());
  if (!portRandoSupported()) {
    hint("The randomizer works on the US version only, so the daily seed does too.");
    return;
  }
  ImGui::Text(portTr("Today (%s, UTC): seed %s"), dateText(today.date).c_str(), today.seed.c_str());
  for (int k : today.rule) {
    ImGui::BulletText("%s", portTr(kDrawn[k].label));
  }
  ImGui::BulletText("%s", portTr(today.shines ? "Shine Sprites shuffled too" : "Shine Sprites where the game has them"));
  if (dayInPlace(today)) {
    ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "%s",
                       portTr("Today's seed is set: begin a new file from the title screen."));
  } else if (ImGui::Button(portTrLabel("Play today's seed##daily"))) {
    sMessage = portTr(playDay(today) ? "Set. Begin a new file from the title screen (Restart now first, if a file is in play)."
                                     : kNotKept);
  }
  if (haveBefore()) {
    portui::sameLineOrButton(portTrLabel("Put my settings back##daily"));
    if (ImGui::Button(portTrLabel("Put my settings back##daily"))) {
      const char* said = putBack();
      sMessage = portTr(said != nullptr ? said : "Your settings from before couldn't be read.");
    }
  }
  if (inGame && dayInPlace(today) && portDailyFileDate() == 0 && portRestartSupported()) {
    portui::sameLineOrButton(portTrLabel("Restart now##daily"));
    if (ImGui::Button(portTrLabel("Restart now##daily"))) {
      restartNow();
    }
  }

  const int fileDate = portDailyFileDate();
  if (fileDate != 0) {
    ImGui::Separator();
    const unsigned done = portDailyDoneFrames();
    if (done != 0) {
      ImGui::Text(portTr("This file: the daily of %s, done in %s"), dateText(fileDate).c_str(),
                  clock(msOf(done)).c_str());
      ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
      if (ImGui::InputTextWithHint(portTrLabel("##dailyname"), portTr("Your name"), sName, sizeof(sName))) {
        saveName();
      }
      ImGui::SameLine();
      ImGui::BeginDisabled(sName[0] == '\0' || sBusy);
      if (ImGui::Button(portTrLabel("Send my time##daily"))) {
        askBoard(fileDate, msOf(done), portDailyFileLogic());
      }
      ImGui::EndDisabled();
    } else {
      ImGui::Text(portTr("This file: the daily of %s, %s so far"), dateText(fileDate).c_str(),
                  clock(msOf(portDailyFrames())).c_str());
    }
  }

  if (portDailyFileOther() != 0) {
    ImGui::Separator();
    ImGui::TextWrapped("%s", portTr(kOtherFile));
  }

  portui::heading(portTr("Results board"));
  const int boardDate = fileDate != 0 ? fileDate : today.date;
  {
    // tests: $TTYD_DAILY_SEND_TEST=<ms>, today's time sent once as Send my time sends a finished file's (its name
    // "Test Runner" when none is kept): the request and the board's answer, without playing a daily to its end.
    // Half a second after the page is up, as a player's press would be: a capture sees the board come
    static bool sSent;
    const char* ms = std::getenv("TTYD_DAILY_SEND_TEST");
    if (!sSent && ms != nullptr && std::atoll(ms) > 0 && !sBusy && sBoardFrames >= 30) {
      sSent = true;
      if (sName[0] == '\0') {
        std::snprintf(sName, sizeof(sName), "%s", "Test Runner");
      }
      std::printf("[daily] test: today's time sent, %lld ms\n", std::atoll(ms));
      std::fflush(stdout);
      askBoard(today.date, static_cast<unsigned long long>(std::atoll(ms)), logicOf(today.date));
    }
  }
  // (a test's press counted on every draw and made once the board is free: gated on a free board, its count
  // stalled while This week's own ask of the same board was out, and r60's unreachable row never pressed it)
  static bool sTestPressDue;
  sTestPressDue = portui::testPress("daily_board") || sTestPressDue;
  ImGui::BeginDisabled(sBusy);
  if (ImGui::Button(portTrLabel("Show the board##daily")) || (sTestPressDue && !sBusy)) {
    sTestPressDue = false;
    askBoard(boardDate, 0, logicOf(boardDate));
  }
  ImGui::EndDisabled();
  {
    // the ask under way, beside the button: at least a third of a second, so a quick answer still shows it was
    // asked (the board changing in place read as nothing happening)
    static int sFetchShownTill;
    if (sBusy) {
      sFetchShownTill = sBoardFrames + 20;
    }
    if (sBusy || sBoardFrames < sFetchShownTill) {
      ImGui::SameLine();
      ImGui::TextDisabled("%s", portTr("Fetching the board..."));
    }
  }
  std::lock_guard<std::mutex> lock(sLock);
  if (!sBoardError.empty()) {
    ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.3f, 1.0f), "%s", portTr(sBoardError.c_str()));
  }
  if (sBoardDate != 0) {
    ImGui::Text(portTr("%s: %d finished"), dateText(sBoardDate).c_str(), sBoardCount);
    if (sYourRank > 0) {
      ImGui::SameLine();
      ImGui::Text(portTr("(you: #%d)"), sYourRank);
    }
    for (size_t i = 0; i < sBoard.size(); i++) {
      // your own line stands out: a band behind it and "(you)" after the name
      const bool mine = sYourRank > 0 && static_cast<int>(i + 1) == sYourRank;
      if (mine) {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float pad = ImGui::GetStyle().FramePadding.y * 0.5f;
        const float w = ImGui::GetContentRegionAvail().x;
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x - pad * 2.f, at.y - pad),
                                                  ImVec2(at.x + w, at.y + ImGui::GetTextLineHeight() + pad),
                                                  IM_COL32(240, 200, 90, 110), ImGui::GetFontSize() * 0.25f);
        ImGui::Text("%2d. %s  %s  %s", static_cast<int>(i + 1), clock(sBoard[i].ms).c_str(), sBoard[i].name.c_str(),
                    portTr("(you)"));
      } else {
        ImGui::Text("%2d. %s  %s", static_cast<int>(i + 1), clock(sBoard[i].ms).c_str(), sBoard[i].name.c_str());
      }
    }
  }
  if (!sMessage.empty()) {
    ImGui::TextWrapped("%s", sMessage.c_str());
  }
}

// --- the Start menu: the page's day, its start and this file's time (port/include/port/pause_forms.h).
// This device's own (its settings, its relay, its name), so online and in replays one dimmed row ---

// UTF-8 (a name typed on the page) for the game's font: Latin-1 on the US and EU releases, ASCII on JP
std::string gameText(const std::string& utf8) {
  std::string out;
  for (size_t i = 0; i < utf8.size(); i++) {
    const unsigned char c = static_cast<unsigned char>(utf8[i]);
    if (c < 0x80) {
      out += c == '<' ? '(' : c == '>' ? ')' : char(c);
    } else if (PORT_GAME_ID[3] != 'J' && (c == 0xC2 || c == 0xC3) && i + 1 < utf8.size()) {
      out += char(((c & 0x03) << 6) | (static_cast<unsigned char>(utf8[++i]) & 0x3F));
    } else if ((c & 0xC0) == 0xC0) {
      out += '?';
    }
  }
  return out;
}

// today's page: the date, the seed and the day's rules
int dayLines(char (*out)[PORT_PAUSE_LINE], int max) {
  int n = 0;
  const Day today = dayOf(portDailyToday());
  if (max < 6) {
    return 0;
  }
  std::snprintf(out[n++], PORT_PAUSE_LINE, "%s  %s", dateText(today.date).c_str(), today.seed.c_str());
  for (int k : today.rule) {
    std::snprintf(out[n++], PORT_PAUSE_LINE, "- %s", portTrGame(kDrawn[k].label));
  }
  std::snprintf(out[n++], PORT_PAUSE_LINE, "- %s",
                portTrGame(today.shines ? "Shine Sprites shuffled too" : "Shine Sprites where the game has them"));
  return n;
}

const PortPauseInfo kDayInfo = {"Daily seed", dayLines, nullptr, nullptr, nullptr, nullptr, 0};

// the results board (fetched as it opens; A fetches it again)
int sShownDate;

int boardLines(char (*out)[PORT_PAUSE_LINE], int max) {
  int n = 0;
  std::lock_guard<std::mutex> lock(sLock);
  if (sBusy) {
    std::snprintf(out[n++], PORT_PAUSE_LINE, "%s", portTrGame("Fetching the board..."));
    return n;
  }
  if (!sBoardError.empty()) {
    std::snprintf(out[n++], PORT_PAUSE_LINE, "%s",
                  sBoardError == kNoBoard ? portTrGame(kNoBoard) : gameText(sBoardError).c_str());
  }
  if (sBoardDate != 0 && n < max) {
    char line[PORT_PAUSE_LINE];
    std::snprintf(line, sizeof(line), portTrGame("%s: %d finished"), dateText(sBoardDate).c_str(), sBoardCount);
    std::snprintf(out[n++], PORT_PAUSE_LINE, "%s", line);
    for (size_t i = 0; i < sBoard.size() && n < max; i++) {
      // (your own line says so, as the page's does)
      const bool mine = sYourRank > 0 && static_cast<int>(i + 1) == sYourRank;
      std::snprintf(out[n++], PORT_PAUSE_LINE, "%2d. %s  %s%s%s", static_cast<int>(i + 1), clock(sBoard[i].ms).c_str(),
                    gameText(sBoard[i].name).c_str(), mine ? "  " : "", mine ? portTrGame("(you)") : "");
    }
  }
  return n;
}

int boardButton(int button) {
  if (button == 'A') {
    askBoard(sShownDate, 0, logicOf(sShownDate));
  }
  return 0;
}

const char* boardHelp() { return "{A} fetches the board again."; }

const PortPauseInfo kBoardInfo = {"Results board", boardLines, boardButton, boardHelp, nullptr, nullptr, 0};

void nameTyped(const char* text) {
  // (the Start menu's text is in the game's encoding; sName is UTF-8, as the page and the relay take it)
  portTextFromGame(text, sName, sizeof(sName));
  saveName();
}

enum { kRowToday, kRowPlay, kRowBack, kRowRestart, kRowOther, kRowName, kRowSend, kRowBoard };

int formRows(PortPauseRow* out, int max) {
  int n = 0;
  if (max < 8) {
    return 0;
  }
  readName();
  const Day today = dayOf(portDailyToday());
  if (!portRandoSupported()) {
    out[n++] = portPauseRow("Today's seed", "The randomizer works on the US version only, so the daily seed does too.",
                            nullptr, kRowToday, PORT_PAUSE_ROW_DIM);
    return n;
  }
  PortPauseRow d = portPauseRow("Today's seed", "The day's seed and its two rules.", nullptr, kRowToday);
  std::snprintf(d.value, sizeof(d.value), "%s", dateText(today.date).c_str());
  out[n++] = d;
  const bool set = dayInPlace(today);
  out[n++] = portPauseRow("Play today's seed",
                          set ? "Today's seed is set: begin a new file from the title screen."
                              : "Set. Begin a new file from the title screen (Restart now first, if a file is in play).",
                          set ? "Set" : nullptr, kRowPlay, set ? PORT_PAUSE_ROW_DIM : PORT_PAUSE_ROW_CONFIRM);
  if (haveBefore()) {
    out[n++] = portPauseRow("Put my settings back", "Your own randomizer and challenge settings are back.", nullptr,
                            kRowBack, PORT_PAUSE_ROW_CONFIRM);
  }
  const int fileDate = portDailyFileDate();
  if (set && fileDate == 0 && portRestartSupported()) {
    out[n++] = portPauseRow("Restart now", "Press {A} twice to restart at the title. Continue brings this game back.", nullptr,
                            kRowRestart, PORT_PAUSE_ROW_CONFIRM);
  }
  if (portDailyFileOther() != 0) {
    out[n++] = portPauseRow("This file doesn't count", kOtherFile, nullptr, kRowOther, PORT_PAUSE_ROW_DIM);
  }
  if (fileDate != 0) {
    const unsigned done = portDailyDoneFrames();
    PortPauseRow h = portPauseRow(nullptr, nullptr, nullptr, -1, PORT_PAUSE_ROW_HEADING);
    std::snprintf(h.text, sizeof(h.text), "%s  %s%s", dateText(fileDate).c_str(), done != 0 ? "* " : "",
                  clock(msOf(done != 0 ? done : portDailyFrames())).c_str());
    out[n++] = h;
    if (done != 0) {
      PortPauseRow name = portPauseRow("Your name", "The name your time goes to the board with.", nullptr, kRowName);
      std::snprintf(name.value, sizeof(name.value), "%s", gameText(sName).c_str());
      out[n++] = name;
      out[n++] = portPauseRow("Send my time", "This file's time to the day's board.", nullptr, kRowSend,
                              sName[0] == 0 || sBusy ? PORT_PAUSE_ROW_DIM : 0);
    }
  }
  out[n++] = portPauseRow("Show the board", "The day's results board.", nullptr, kRowBoard);
  return n;
}

const char* formAct(int id, int dir) {
  if (dir != 0) {
    return nullptr;
  }
  const Day today = dayOf(portDailyToday());
  const int fileDate = portDailyFileDate();
  switch (id) {
  case kRowToday:
    if (portRandoSupported()) {
      portPauseInfoOpen(&kDayInfo);
    }
    return nullptr;
  case kRowPlay:
    if (dayInPlace(today)) {
      return "Today's seed is set: begin a new file from the title screen.";
    }
    if (gPortCompanionMenu) {
      return portPauseSecondScreenAct(id, dir);
    }
    if (!playDay(today)) {
      return kNotKept;
    }
    return "Set. Begin a new file from the title screen (Restart now first, if a file is in play).";
  case kRowBack: {
    if (gPortCompanionMenu) {
      return portPauseSecondScreenAct(id, dir);
    }
    return putBack();
  }
  case kRowRestart:
    if (gPortCompanionMenu) {
      return portPauseSecondScreenAct(id, dir);
    }
    restartNow();
    return nullptr;
  case kRowOther:
    return kOtherFile;
  case kRowName:
  {
    char shown[sizeof(sName) * 2];
    portTextForGame(sName, shown, sizeof(shown)); // (the game's encoding, as nameTyped gets it back)
    portPauseTextOpen("Your name", shown, int(sizeof(sName)) - 1, PORT_PAUSE_CHARS_NAME, nameTyped);
    return nullptr;
  }
  case kRowSend:
    if (sName[0] == 0) {
      return "The name your time goes to the board with.";
    }
    askBoard(fileDate, msOf(portDailyDoneFrames()), portDailyFileLogic());
    sShownDate = fileDate;
    portPauseInfoOpen(&kBoardInfo);
    return nullptr;
  case kRowBoard:
    sShownDate = fileDate != 0 ? fileDate : today.date;
    askBoard(sShownDate, 0, logicOf(sShownDate));
    portPauseInfoOpen(&kBoardInfo);
    return nullptr;
  }
  return nullptr;
}

const PortPauseForm kForm = {kTab, "Daily seed", formRows, formAct, PORT_PAUSE_FORM_OWN};

struct Register {
  Register() {
    portSettingsAddSection(kTab, "Daily seed", nullptr, PORT_SETTING_CHANGES_PLAY, section,
                           "daily seed challenge randomizer race leaderboard results board today");
    portPauseAddForm(&kForm);
  }
} sRegister;

} // namespace

// --- the board, shared (daily_board.h): This week's Daily seed block shows this same answer ---

void portDailyBoardView(PortDailyBoardView* out) {
  std::lock_guard<std::mutex> lock(sLock);
  out->asked = sAsked;
  out->busy = sBusy;
  out->failed = !sBoardError.empty();
  out->date = sBoardDate;
  out->count = sBoardCount;
  out->rank = sYourRank;
  out->logic = sBoardLogic;
  out->top.clear();
  for (const Entry& e : sBoard) {
    PortDailyBoardLine l;
    l.ms = e.ms;
    l.name = e.name;
    out->top.push_back(l);
  }
}

void portDailyBoardAsk(int date) { askBoard(date, 0, ttyd_rando::Options::kPcLogicVersion); }

bool portDailyBoardNewest(const PortDailyBoardView& v) { return v.logic == ttyd_rando::Options::kPcLogicVersion; }

// --- for the "This week" page (port/settings/features/this_week.cpp): today's seed, its rules, its Play ---

extern "C" int portDailyTodayInfo(char* seed, int size, const char** ruleA, const char** ruleB, int* shines) {
  const Day today = dayOf(portDailyToday());
  std::snprintf(seed, size_t(size), "%s", today.seed.c_str());
  *ruleA = kDrawn[today.rule[0]].label;
  *ruleB = kDrawn[today.rule[1]].label;
  *shines = today.shines ? 1 : 0;
  return portRandoSupported() ? 1 : 0;
}

// (a new file of the day: ttyd_rando.cpp's portOpenArmOtherDay)
extern "C" const char* portDailyRulesOther(int date) {
  static std::string sKey;
  sKey = ruleOther(dayOf(date));
  return sKey.empty() ? nullptr : sKey.c_str();
}

// (while a file of the day is played: port/src/aurora/daily_aurora.c)
extern "C" const char* portDailyRuleMoved(int date) {
  static std::string sKey;
  sKey = ruleOther(dayOf(date), true);
  return sKey.empty() ? nullptr : sKey.c_str();
}
extern "C" const char* portDailyRuleRoom(int date, int shared) {
  static std::string sKey;
  sKey = roomEasier(dayOf(date), shared != 0);
  return sKey.empty() ? nullptr : sKey.c_str();
}
extern "C" const char* portDailyRoomText(void) {
  return "The host's rules are easier than the day's. Once you fight on them, this file's time won't count.";
}
extern "C" const char* portDailyOtherText(void) { return kOtherFile; }
extern "C" const char* portDailyMovedText(void) {
  return "The day's rules were changed. Put them back, or this file's time won't count.";
}

// (a setting as the player had it before the day's)
extern "C" int portDailyKept(const char* key, int* value) {
  static DayKept sKept;
  bool read = false;
  if (!sBeforeSeen) { // (once: a save asks for each setting. Not to be read now: as it was, and asked again)
    if (const std::string text = beforeText(read); read) {
      sKept = ttyd_rando::dayKeptOf(text);
      sBeforeSeen = true;
    }
  }
  for (const auto& [name, v] : sKept.settings) {
    if (name == key) {
      *value = v;
      return 1;
    }
  }
  return 0;
}

extern "C" int portDailyRulesInPlace(void) { return portSettingsUserPath() != nullptr && haveBefore() ? 1 : 0; }

extern "C" int portDailyTodaySet(void) { return dayInPlace(dayOf(portDailyToday())) ? 1 : 0; }

extern "C" const char* portDailyPlayToday(void) {
  const Day today = dayOf(portDailyToday());
  if (!portRandoSupported()) {
    return "The randomizer works on the US version only, so the daily seed does too.";
  }
  if (dayInPlace(today)) {
    return "Today's seed is set: begin a new file from the title screen.";
  }
  if (!playDay(today)) {
    return kNotKept;
  }
  return "Set. Begin a new file from the title screen (Restart now first, if a file is in play).";
}
