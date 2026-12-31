// A file played on a seed with a plan ("Plan your own") taken to another device: its save has the plan with it, and the
// world made there is the same. A save without it (an older version's, or a plan with no room in the block) is asked for
// at the file select, and plays as made once its plan code is there. The randomizer's own files and the card's, as they
// are, with the rest of the game a stub each (stub_undefined.py).
//
//   rando_plan_file_test <an empty folder it may write in>      (starts itself again as each device: a program each)
#include "../../port/archipelago/open_world_file.h"
#include "../../port/archipelago/rando_gen.h"
#include "../../port/archipelago/ttyd_rando.h"

#include "port/cardsave_pc.h"
#include "port/open_world.h"
#include "rando_plan_file_test.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static int sFailures, sChecks;
#define CHECK(c)                                                                                                       \
  do {                                                                                                                 \
    sChecks++;                                                                                                         \
    if (!(c)) {                                                                                                        \
      sFailures++;                                                                                                     \
      std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);                                                \
    }                                                                                                                  \
  } while (0)

static std::string sNotice;
extern "C" void portSaveStateNotice(const char* text) { sNotice = text; }
void* portModsGameAddress(const std::string&, std::string&) { return nullptr; } // (no area is linked here)

static std::string readFile(const std::string& path) {
  std::string s;
  if (FILE* f = std::fopen(path.c_str(), "rb")) {
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) s.append(buf, n);
    std::fclose(f);
  }
  return s;
}
static void writeFile(const std::string& path, const std::string& text) {
  FILE* f = std::fopen(path.c_str(), "wb");
  CHECK(f != nullptr);
  if (f != nullptr) {
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
  }
}

// the save files' side of a block: its id and its settings (save_files.cpp), as long as the test wants them
static size_t sSettingsLong = 200;
static void blockForSave(int, const char*, int, char* out, int cap) {
  std::snprintf(out, size_t(cap), "pcx1\nid=0123456789ab\ns.x=%s\nrun.rando=-\nrun.ap=-\n",
                std::string(sSettingsLong, '1').c_str());
}

// every place of the world the file in play is made with, "" when it can't be made
static std::string world() {
  ttyd_rando::Options o;
  portOpenFileOptions(o);
  const ttyd_rando::Result r = ttyd_rando::generate(o);
  std::string t;
  for (const ttyd_rando::Placement& p : r.placements) t += std::to_string(p.location) + "=" + std::to_string(p.item) + "\n";
  return r.ok ? t : "";
}

// the game's own side of it (open_world.cpp, which the areas, chests and partners ask): its places as in that text
static bool gameHas(const std::string& world) {
  int places = 0;
  for (size_t at = 0; at < world.size(); at = world.find('\n', at) + 1, places++) {
    if (portOpenPlacedAt(std::atoi(&world[at])) != std::atoll(&world[world.find('=', at) + 1])) return false;
  }
  return places > 0;
}

// device A: a plan, a file on its seed, saved
static void deviceA(const std::string& dir) {
  PortRandoSettings* s = portRandoSettings(dir.c_str());
  s->enabled = s->badges = s->items = s->starPieces = s->shineSprites = s->openWorld = 1;
  const std::vector<ttyd_rando::Plannable> at = portRandoPlannable(nullptr);
  std::vector<std::pair<int64_t, int64_t>> plan;
  for (size_t i = 0; i + 1 < at.size() && plan.size() < 12; i++) { // (two places of one kind each: always to be made)
    if (at[i].vanilla == at[i + 1].vanilla) plan.push_back({at[i].location, at[i].vanilla});
  }
  CHECK(plan.size() == 12 && portRandoSetPlan(plan) == nullptr);
  testNewFile();
  static unsigned char file[0x2000];
  writeFile(dir + "/../file.bin", std::string(reinterpret_cast<char*>(file), size_t(testFile(file, 0))));
  const std::string made = world();
  CHECK(!made.empty());
  writeFile(dir + "/../world.txt", made);
  writeFile(dir + "/../code.txt", portRandoPlanCode());
  writeFile(dir + "/../seed.txt", portOpenFileSeed());
  portCardExtraSave(0);
  writeFile(dir + "/../block.txt", portCardSlotExtra(0));
  // a copy of the file has it too, and a save made on it keeps it
  portCardExtraCopy(0, 1);
  CHECK(std::string(portCardSlotExtra(1)) == portCardSlotExtra(0));
  // so has one of a file last saved by a version that kept no plan in it: this device has the plan
  const std::string none = "pcx1\nid=0123456789ab\nrun.rando=-\nrun.ap=-\n";
  portCardSlotExtraSet(2, none.c_str());
  testSlotFile(2, portOpenFileSeed(), 0);
  portCardExtraCopy(2, 3);
  CHECK(std::string(portCardSlotExtra(3)) == portCardSlotExtra(0));
  portCardSlotExtraSet(2, (none.substr(0, 21) + "run.rando=PC1-000000F-" + portOpenFileSeed() + "\n").c_str());
  testSlotFile(2, "", 0); // (the same, in the game's own story)
  portCardExtraCopy(2, 3);
  CHECK(std::string(portCardSlotExtra(3)) == portCardSlotExtra(0));
  testSlotFile(2, "PLAIN", 0); // (no plan's, whatever else is played)
  portCardExtraCopy(2, 3);
  CHECK(std::strstr(portCardSlotExtra(3), "\nplan=") == nullptr);
  // no room: the block is as it was, whole
  sSettingsLong = PORT_CARD_EXTRA_SIZE - 100;
  portCardExtraSave(2);
  CHECK(std::strstr(portCardSlotExtra(2), "\nplan=") == nullptr && std::strstr(portCardSlotExtra(2), "\nrun.ap=-\n") != nullptr);
}

static void loadFile(const std::string& dir) {
  std::string file = readFile(dir + "/../file.bin");
  CHECK(file.size() > 0x800);
  testFile(reinterpret_cast<unsigned char*>(file.data()), 1);
}

// device B: the save alone
static void deviceB(const std::string& dir) {
  portRandoSettings(dir.c_str()); // (the game started: its own randomizer.json, none)
  portCardSlotExtraSet(0, readFile(dir + "/../block.txt").c_str());
  loadFile(dir);
  portCardExtraLoaded(0);
  CHECK(world() == readFile(dir + "/../world.txt"));
  CHECK(gameHas(world()) && sNotice.empty());
}

#ifndef BEFORE_PLANS_IN_SAVES // (to try the test against the sources from before: they have none of this)
// device C: a save without its plan, then the plan's code pasted
static void deviceC(const std::string& dir) {
  portRandoSettings(dir.c_str());
  const std::string seed = readFile(dir + "/../seed.txt");
  portCardSlotExtraSet(0, "pcx1\nid=0123456789ab\nrun.rando=-\nrun.ap=-\n");
  testSlotFile(0, seed.c_str(), 0);
  loadFile(dir);
  CHECK(world().empty());
  // loaded without the file select (Continue): the game says so once, and which code is missing
  CHECK(portOpenPlacedAt(0) == -1 && std::strstr(sNotice.c_str(), "plan code") != nullptr);
  sNotice.clear();
  CHECK(portOpenPlacedAt(1) == -1 && sNotice.empty());
  CHECK(portOpenPlanAsks(0) == 1 && !sNotice.empty());
  CHECK(portOpenPlanAsks(0) == 1); // (the same press, held on)
  testFrames(90);
  CHECK(portOpenPlanAsks(0) == 0); // (chosen again: it loads)
  testSlotFile(1, seed.c_str(), 1);
  CHECK(portOpenPlanAsks(1) == 0); // (an Archipelago file's seed is the server's)
  testSlotFile(1, "PLAIN", 0);
  CHECK(portOpenPlanAsks(1) == 0);
  portCardSlotExtraSet(2, ("pcx1\nid=0123456789ab\nrun.rando=PC1-000000F-" + seed + "\n").c_str());
  testSlotFile(2, "", 0);
  CHECK(portOpenPlanAsks(2) == 1); // (a file of the game's own story on a planned seed)
  sNotice.clear();
  PortRandoSettings* mine = portRandoSettings(dir.c_str()); // (what the player has set up for the next new file)
  std::snprintf(mine->seed, sizeof(mine->seed), "MYOWNSEED");
  mine->badges = 1, mine->starPieces = 0;
  portRandoSaveSettings();
  const std::string own = portRandoPermalink();
  static unsigned char none[0x2000];
  testFile(none, 1); // (at the file select: none of them is in play)
  CHECK(!portOpenOn());
  CHECK(portRandoApplyPlanCode(readFile(dir + "/../code.txt").c_str()) == nullptr);
  CHECK(portRandoPermalink() == own);
  loadFile(dir);
  CHECK(portOpenPlanAsks(0) == 0 && portOpenPlanAsks(2) == 0 && sNotice.empty());
  CHECK(world() == readFile(dir + "/../world.txt"));
  CHECK(gameHas(world()) && sNotice.empty()); // (the same run: made again, now it can be)
  // no file waits for it any more: the code is a game to set up, as any other's
  CHECK(portRandoApplyPlanCode(readFile(dir + "/../code.txt").c_str()) == nullptr);
  CHECK(std::strstr(portRandoPermalink(), seed.c_str()) != nullptr);
}

// device D: a co-op guest's: the file in play is the host's, nothing of it on this card, its plan's code pasted
static void deviceD(const std::string& dir) {
  PortRandoSettings* mine = portRandoSettings(dir.c_str());
  std::snprintf(mine->seed, sizeof(mine->seed), "MYOWNSEED");
  portRandoSaveSettings();
  loadFile(dir);
  CHECK(portOpenPlacedAt(0) == -1 && std::strstr(sNotice.c_str(), "plan code") != nullptr);
  CHECK(portRandoApplyPlanCode(readFile(dir + "/../code.txt").c_str()) == nullptr);
  CHECK(std::strstr(portRandoPermalink(), "MYOWNSEED") != nullptr);
  CHECK(gameHas(readFile(dir + "/../world.txt")));
}
#endif

// device E: its files edited by hand, a bracket too few: what they had is kept beside them before anything goes over it
static void deviceE(const std::string& dir) {
  const std::string mine = "{\"seed\": \"MYOWNSEED\", \"badges\": true, \"presets\": {\"mine\": 5}",
                    sounds = "{\"music\": {\"BGM_A\": \"BGM_B\"}";
  writeFile(dir + "/randomizer.json", mine);
  writeFile(dir + "/sound_editor.json", sounds);
  writeFile(dir + "/sound_editor.json.bad", "an older one");
  PortRandoSettings* s = portRandoSettings(dir.c_str());
  CHECK(readFile(dir + "/randomizer.json.bad") == mine && std::strcmp(portRandoKeptBad(0), "randomizer.json.bad") == 0);
  std::snprintf(s->seed, sizeof(s->seed), "ANOTHER");
  CHECK(portRandoSaveSettings() == 1 && readFile(dir + "/randomizer.json").find("ANOTHER") != std::string::npos);
  portRandoSoundEditSet(0, "BGM_C", "BGM_D");
  CHECK(readFile(dir + "/sound_editor.json").find("BGM_C") != std::string::npos);
  CHECK(readFile(dir + "/sound_editor.json.bad") == "an older one");
  CHECK(readFile(dir + "/sound_editor.json.bad2") == sounds && std::strcmp(portRandoKeptBad(1), "sound_editor.json.bad2") == 0);
  CHECK(readFile(dir + "/randomizer.json.bad") == mine);
}

// device F: randomizer.json (its presets) held by another program as the game starts, one more preset made meanwhile; then
// read again after a session or a replay, whose settings were the host's
static void deviceF(const std::string& dir) {
  const std::string path = dir + "/randomizer.json";
  const auto presets = [] {
    std::string all;
    for (int i = 0; i < portRandoPresetCount(); i++) {
      if (!portRandoPresetBuiltIn(i)) all += std::string(portRandoPresetName(i)) + ";";
    }
    return all;
  };
  const std::string text = "{\"enabled\": true, \"seed\": \"MINE\",\n \"presets\": {\"One\": 1, \"Two\": 2}}\n";
  writeFile(path, text);
  portRandoSettings(dir.c_str());
  CHECK(presets() == "One;Two;");
  portRandoSettingsForRun("{\"enabled\": true, \"seed\": \"THEIRS\"}");
  CHECK(std::string(portRandoSettings(dir.c_str())->seed) == "THEIRS");
  portRandoSettingsForRun("");
  CHECK(std::string(portRandoSettings(dir.c_str())->seed) == "MINE" && presets() == "One;Two;");
  CHECK(readFile(path) == text); // (only read: not written again)
}

// device G: ... held as it starts
static void deviceG(const std::string& dir) {
  const std::string path = dir + "/randomizer.json";
  const auto names = [] {
    std::string all;
    for (int i = 0; i < portRandoPresetCount(); i++) {
      if (!portRandoPresetBuiltIn(i)) all += std::string(portRandoPresetName(i)) + ";";
    }
    return all;
  };
  const std::string text = "{\"enabled\": true, \"seed\": \"MINE\", \"presets\": {\"One\": 1, \"Two\": 2}}\n";
  writeFile(path, text);
  testHold(path.c_str());
  portRandoSettings(dir.c_str());
  CHECK(names().empty());
  portRandoSavePreset("Two");
  portRandoSavePreset("Three");
  CHECK(readFile(path) == text);
  testHold("");
  CHECK(std::string(portRandoSettings(dir.c_str())->seed) == "MINE");
  CHECK(names() == "Two 2;Three;One;Two;");
  const std::string now = readFile(path);
  CHECK(now.find("\"MINE\"") != std::string::npos && now.find("\"One\"") != std::string::npos &&
        now.find("\"Two 2\"") != std::string::npos && now.find("\"Three\"") != std::string::npos);
}

// device H: a start made for a save file with a randomizer of its own, recorded: the replay has that file's, as the start
// applied it, and the player's own is there again once the recording is over
static void deviceH(const std::string& dir) {
  writeFile(dir + "/randomizer.json", "{\"enabled\": true, \"seed\": \"MINE\"}\n");
  portRandoSettings(dir.c_str());
  const std::string mine = portRandoSessionText(dir.c_str());
  portRandoSettingsForRun("{\"enabled\": true, \"seed\": \"ITSOWN\"}");
  const std::string its = portRandoPermalinkOf(portRandoSessionText(dir.c_str()));
  portRandoSettingsForRun("");
  CHECK(!its.empty() && portRandoPermalinkOf(mine) != its);
  CHECK(portRandoFileRun(its));
  const std::string recorded = portRandoSessionText(dir.c_str());
  CHECK(portRandoPermalinkOf(recorded) == its);
  portRandoSettingsForRun(recorded);
  CHECK(portRandoPermalinkOf(portRandoSessionText(dir.c_str())) == its);
  portRandoSettingsForRun("");
  CHECK(std::string(portRandoSettings(dir.c_str())->seed) == "MINE");
  CHECK(portRandoFileRun("-") && portRandoPermalinkOf(portRandoSessionText(dir.c_str())).empty()); // (a file without)
}

int main(int argc, char** argv) {
  gPortCardExtraForSave = blockForSave;
  if (argc > 2) {
    const std::string dir = std::string(argv[1]) + "/" + argv[2];
    testMakeFolder(dir.c_str());
    testMakeFolder((dir + "/randomizer").c_str()); // (the headless SDL makes one folder at a time)
    switch (argv[2][0]) {
      case 'a': deviceA(dir); break;
      case 'b': deviceB(dir); break;
#ifndef BEFORE_PLANS_IN_SAVES
      case 'c': deviceC(dir); break;
      case 'd': deviceD(dir); break;
#endif
      case 'e': deviceE(dir); break;
      case 'f': deviceF(dir); break;
      case 'g': deviceG(dir); break;
      case 'h': deviceH(dir); break;
    }
    std::printf("device %s: %d checks, %d failed\n", argv[2], sChecks, sFailures);
    return sFailures != 0;
  }
  if (argc < 2) return 2;
  testMakeFolder(argv[1]);
  for (const char* device : {"a", "b",
#ifndef BEFORE_PLANS_IN_SAVES
                             "c", "d",
#endif
                             "e", "f", "g", "h"}) {
    // (a folder of an earlier run's is as good as new but for its plans: each run has its own name for it)
    const std::string run = "\"" + std::string(argv[0]) + "\" \"" + argv[1] + "\" " + device + std::to_string(testStamp());
#ifdef _WIN32
    const int code = std::system(("\"" + run + "\"").c_str());
#else
    const int code = std::system(run.c_str());
#endif
    CHECK(code == 0);
  }
  std::printf("rando_plan_file_test: %s\n", sFailures == 0 ? "ok" : "FAILED");
  return sFailures != 0;
}
