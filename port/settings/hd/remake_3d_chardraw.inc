// (included by remake_3d.cpp) the characters on the remake's models: which model and clip, the draw
// --------------------------------------------------------------------------------------- remake models ---

struct AnimAlias {
  const char* gc;
  const char* remake;
};

// a GameCube model file drawn as a remake model (remake_3d_chars.inc)
enum CharFlags : unsigned {
  kPaper = 1,  // a paper character: parts layered, soft edges, unlit, turned with the paper
  kLit = 2,    // an object: the room's light, alpha-tested
  kBattle = 4, // the battle model: "@b" aliases first
  kBackFile = 8, // a GameCube file seen from behind throughout (a_mario_lr, a_mario_wlr: not named "_r")
  kFitHeight = 16, // a lit object sized as a character is (fit x the GameCube height / its own): one drawn in
                   // place of a GameCube model or icon that isn't in mobj units (the star bomb, the field items)
};
struct CharRow {
  const char* gc;     // the GameCube model file (animdrv's file name)
  const char* model;  // the remake model under the folder, without ".bfres.zst" (its "<model>.M" texture set, if
                      // there is one, is read too)
  const char* back;   // the model for animations seen from behind (a name ending in R, not _R), or nullptr
  const char* sizeOf; // the GameCube file of the row whose remake model sets the size (nullptr: this one)
  float gcHeight;     // the GameCube height it is drawn at (0: the GameCube model's own bounds)
  float fit;          // times this (by eye, on stills; $TTYD_REMAKE_MODEL_FIT overrides for tests)
  unsigned flags;
  const AnimAlias* anims; // GameCube animation -> remake animation
  size_t nAnims;
  const char* also;       // a row (GameCube file) whose aliases are tried next (Play as: "a_mario"), or nullptr
  const char* prefix;     // only the file's animations named so ("PTK_": its Paragoombas), or nullptr: the rest
  const char* tex;        // the texture set in the model's folder in place of "<model>.M" ("MAR.L": the L Emblem's
                          // overalls), or nullptr; its model is cached apart from the plain one's
};
#define REMAKE_ANIMS(a) a, sizeof(a) / sizeof(a[0])
#define REMAKE_NO_ANIMS nullptr, 0
// the usual rows: a character from character/pera, its size the GameCube model's own times fit
#define REMAKE_CHAR(gc, code, anims, fit) {gc, "character/pera/" code, nullptr, nullptr, 0.0f, fit, kPaper, REMAKE_ANIMS(anims), nullptr}
#define REMAKE_CHAR_BACK(gc, code, backCode, anims, fit)                                                                {gc, "character/pera/" code, "character/pera/" backCode, nullptr, 0.0f, fit, kPaper, REMAKE_ANIMS(anims), nullptr}
#define REMAKE_CHAR_AS(gc, code, backCode, anims, fit, alsoGc)                                                          {gc, "character/pera/" code, backCode, nullptr, 0.0f, fit, kPaper, REMAKE_ANIMS(anims), alsoGc}
#define REMAKE_PC(code) "character/pera/" code
// an object (mobj/, gobj/): lit, its size the GameCube object's
// one of several characters a GameCube file holds, by its animations' prefix (c_kuribo: KUR_ Goomba, PTK_ Paragoomba)
#define REMAKE_CHAR_PRE(gc, pre, code, anims, fit)                                                                    {gc, "character/pera/" code, nullptr, nullptr, 0.0f, fit, kPaper, REMAKE_ANIMS(anims), nullptr, pre}
#define REMAKE_CHAR_PRE_BACK(gc, pre, code, backCode, anims, fit)                                                     {gc, "character/pera/" code, "character/pera/" backCode, nullptr, 0.0f, fit, kPaper, REMAKE_ANIMS(anims), nullptr, pre}
#define REMAKE_OBJ(gc, path, fit) {gc, path, nullptr, nullptr, 0.0f, fit, kLit, REMAKE_NO_ANIMS, nullptr}
#include "../../src/common/remake_3d_chars.inc"
#undef REMAKE_ANIMS
#undef REMAKE_NO_ANIMS

// a map object row's extras (remake_3d_objs.inc, pass 3): its colour variant, bones shown or hidden, a lift, a second
// model at its place
struct ObjExtra {
  const char* gc;
  const char* variant; // a colour-pattern word in lower case ("red"), "own" (the material's own albedo), or nullptr
  const char* only;    // ','-separated bones drawn with what hangs from them (the rest hidden), or nullptr
  const char* hide;    // ','-separated bones hidden with what hangs from them, or nullptr
  float dy;            // moved up, in the remake model's units
  const char* with;    // a second model drawn still at the same place ("mobj/kpa/<model>"), or nullptr
};
const ObjExtra kObjExtras[] = {
#define REMAKE_OBJ_PASS 3
#include "../../src/common/remake_3d_objs.inc"
#undef REMAKE_OBJ_PASS
};
const ObjExtra* objExtra(const char* gc) {
  for (const ObjExtra& x : kObjExtras) {
    if (std::strcmp(x.gc, gc) == 0) {
      return &x;
    }
  }
  return nullptr;
}
bool nameInList(const std::string& name, const char* list) {
  list = rtNameOf(list);
  for (const char* t = list; t != nullptr && *t != '\0';) {
    const char* c = std::strchr(t, ',');
    const size_t n = c != nullptr ? size_t(c - t) : std::strlen(t);
    if (name.size() == n && name.compare(0, n, t, n) == 0) {
      return true;
    }
    t = c != nullptr ? c + 1 : "";
  }
  return false;
}

// the name's kind's stand-in (<who>_<letter>_...: the letter after the first '_'), when the table hasn't the name
const char* kindStandIn(const char* gc) {
  const char* u = std::strchr(gc, '_');
  const char k = u != nullptr && u[1] != '\0' ? u[1] : 'S';
  switch (k) {
  case 'W': return "#h83f8958fca94a795";
  case 'R': return "#h7e2726eb49dfb9fd";
  case 'J': return "N_JumpA1";
  case 'H': return "#hfe9e1404c0ac6500";
  case 'D': return "#h4beebfd0860d9b79";
  case 'I': return "#h6d2446296d90eb43";
  case 'N': return "#h7bffb49cf9be6499";
  default: return "N_WaitA1";
  }
}

// models by file (loaded on first draw, freed when a room passes without drawing them)
std::unordered_map<std::string, std::unique_ptr<Model>> sModels;
std::unordered_map<std::string, bool> sModelMissing;
unsigned sRoomGen = 1;
bool sInBattle = false;
// the pose being drawn (portRemake3dCharInstance; -1 none): its cross-fade apart from others of its file
int sCharInst = -1;
// its own clock and its GameCube loop's length (portRemake3dCharClock; < 0 none)
float sCharClock = -1.0f, sCharGcLoop = 0.0f;
// a Bros. Attack or duo move under way (portRemake3dHoldModels): each file's model (remake or not) as first drawn in it
bool sHold = false;
std::unordered_map<std::string, bool> sHeld;
// the retarget's query (portRemake3dSetRetargetCovers): on by default; with $TTYD_REMAKE_RETARGET=0 the query
// itself answers 0 (portRemakeRetargetCovers asks rtgt::on())
int (*sRetargetCovers)(const char* file, const char* anim) = nullptr;
bool retargetCovers(const char* file, const char* anim) {
  return sRetargetCovers != nullptr && sRetargetCovers(file, anim) != 0;
}

bool settingOn(const char* lab, const char* key) {
  static int* models = portSettingsDeclare("remake_models_on", 1, 0, 1);
  static int* maps = portSettingsDeclare("remake_maps_on", 1, 0, 1);
  const int* v = std::strcmp(key, "remake_models_on") == 0 ? models : maps;
  return portLabOn(lab) && v != nullptr && *v != 0;
}
// chosen: the player's settings (or the tests' env); on: chosen and not held off by the live toggle
// (port/include/port/remake_toggle.h). Loads go by chosen, so a flip back shows the remake on the next frame;
// draws go by on.
// (the tests' "0" wins over the setting: a GameCube control row, TTYD_REMAKE_MAPS=0 TTYD_REMAKE_MODELS=0, drew the
// remake once the settings defaulted on: r60_o18a's G*g rows matched the remake rows pixel for pixel)
bool envOff(const char* k) {
  const char* v = envGet(k);
  return v != nullptr && v[0] == '0';
}
// (the tests' variables read once: these are asked for every map object and model drawn, and a getenv each time
// was a quarter of the game thread's frame with the remake look on)
bool modelsChosen() {
  static const bool off = envOff("TTYD_REMAKE_MODELS"), on = envOn("TTYD_REMAKE_MODELS");
  return !off && (on || settingOn("remake_models", "remake_models_on"));
}
bool mapsChosen() {
  // (Remake rooms stashed, labs.h PORT_REMAKE_ROOMS 0: never, $TTYD_REMAKE_MAPS=1 too)
  static const bool off = envOff("TTYD_REMAKE_MAPS") || portLabStashed("remake_maps") != 0,
                    on = envOn("TTYD_REMAKE_MAPS");
  // (a device that can't run the rooms' light pass, rdef::deviceOk: the GameCube room, never an unlit remake one)
  return !off && (on || settingOn("remake_maps", "remake_maps_on")) && rdef::deviceOk();
}
// the rooms chosen by the player but this device can't run their light pass (portRemake3dRoomSet says so per room)
bool mapsDeviceRefused() {
  static const bool off = envOff("TTYD_REMAKE_MAPS") || portLabStashed("remake_maps") != 0,
                    on = envOn("TTYD_REMAKE_MAPS");
  return !off && (on || settingOn("remake_maps", "remake_maps_on")) && !rdef::deviceOk();
}
// (on = chosen, a remake folder linked and not held: the settings are on by default, and with no folder there is
// nothing of the remake's to draw, so no GameCube-look behaviour may change for them: the file select's curtain,
// the partners' battle jump, the effects, Curtain Call's heights, the phone's resolution all keyed on these)
// Answered once a retrace (from the game's first; live before it, the launcher's frames): both are asked for each
// map part and each character drawn, a frame's hundreds of times, and each answer looked up the settings and the
// Labs by name and copied the folder's path (0.7.0: the Remake look's checks became the largest new cost of a
// GameCube-look battle frame on the game's thread, GitHub #138). A change shows from the next frame.
struct PerRetrace {
  unsigned at = 0;
  bool v = false;
  template <typename F> bool get(F f) {
    const unsigned now = VIGetRetraceCount();
    if (now == 0) {
      return f();
    }
    if (now != at) {
      at = now;
      v = f();
    }
    return v;
  }
};
bool modelsOn() {
  static PerRetrace c;
  return c.get([] { return modelsChosen() && !portRemakeLookHeld() && !root().empty(); });
}
bool mapsOn() {
  static PerRetrace c;
  return c.get([] { return mapsChosen() && !portRemakeLookHeld() && !root().empty(); });
}

// a remake model by its path under the folder ("character/pera/MAR"), its texture sets ';'-separated (missing
// ones skipped)
// ---- a room's models warmed behind its load (roomWarm). Every model a room asked for (modelFor: its characters, its
// effects, its objects) is noted under the room and the tier, this run and in the user folder's remake_room_warm.txt
// (the player's own file paths, never shipped); the next time the room loads, behind the transition's black, those
// models are read and every texture their materials draw with made drawable, so the room's first frames of play
// don't stall on them (every room change with the remake rooms on lagged, its first 240 frames
// decoding 340-670 textures, mostly characters and effects). $TTYD_REMAKE_ROOMWARM=0: none (as before)
extern bool sInBattleStage; // (remake_3d_stage.inc)
struct WarmModel {
  std::string path, tex;
  bool wrap = false;
};
std::map<std::string, std::vector<WarmModel>> sWarm; // by room|tier
// the textures each model's draws made drawable in the room (by room|tier, then the model's file), beyond its
// materials' own: a face's expressions and a blink's frames (texture pattern animations), wanted only as they play
std::map<std::string, std::map<std::string, std::vector<std::string>>> sWarmTex;
std::set<std::string> sWarmTexSeen; // ("room|tier\tfile\twant")
std::set<std::string> sWarmSeen;                     // ("room|tier\tpath\ttex\twrap")
std::string sWarmRoom;                               // (the room noting now: "" none)
bool sWarmRead = false;
constexpr size_t kWarmMax = 600; // (a room's models at most: a town's crowd and its effects are 100-200)

bool sPipeSetOn = false; // (a pipeline set recording this room's: AuroraPipelineSetBegin)

// a room with no remake mesh: nothing noted, no pipeline set
void warmStop() {
  sWarmRoom.clear();
  if (sPipeSetOn) {
    AuroraPipelineSetBegin(nullptr);
    sPipeSetOn = false;
  }
}

bool warmOn() {
  static const bool on = !envOff("TTYD_REMAKE_ROOMWARM");
  return on;
}

std::string warmFile() {
  const char* u = portPracticeUserDir();
  return u != nullptr && u[0] != '\0' ? (fs::path(u) / "remake_room_warm.txt").string() : std::string();
}

void warmTexRead();

void warmRead() {
  if (sWarmRead) {
    return;
  }
  sWarmRead = true;
  warmTexRead();
  const std::string f = warmFile();
  if (f.empty()) {
    return;
  }
  std::ifstream in{fs::path(f)};
  std::string line;
  while (std::getline(in, line)) {
    // room|tier \t wrap \t path \t tex
    const size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1),
                 c = b == std::string::npos ? b : line.find('\t', b + 1);
    if (c == std::string::npos) {
      continue;
    }
    const std::string key = line.substr(0, a), path = line.substr(b + 1, c - b - 1), tex = line.substr(c + 1);
    const bool wrap = line.compare(a + 1, b - a - 1, "1") == 0;
    std::vector<WarmModel>& v = sWarm[key];
    if (v.size() < kWarmMax && sWarmSeen.insert(key + "\t" + path + "\t" + tex + (wrap ? "\t1" : "\t0")).second) {
      v.push_back(WarmModel{path, tex, wrap});
    }
  }
}

std::string warmTexFile() {
  const char* u = portPracticeUserDir();
  return u != nullptr && u[0] != '\0' ? (fs::path(u) / "remake_room_warm_tex.txt").string() : std::string();
}

void warmTexRead() {
  const std::string f = warmTexFile();
  if (f.empty()) {
    return;
  }
  std::ifstream in{fs::path(f)};
  std::string line;
  while (std::getline(in, line)) {
    const size_t a = line.find('\t'), b = a == std::string::npos ? a : line.find('\t', a + 1);
    if (b == std::string::npos) {
      continue;
    }
    std::vector<std::string>& v = sWarmTex[line.substr(0, a)][line.substr(a + 1, b - a - 1)];
    if (v.size() < 256 && sWarmTexSeen.insert(line).second) {
      v.push_back(line.substr(b + 1));
    }
  }
}

void warmTexNote(const std::string& file, const std::string& want) {
  if (sWarmRoom.empty() || sInBattleStage || !warmOn() || want.empty() ||
      file.find_first_of("\t\n") != std::string::npos || want.find_first_of("\t\n") != std::string::npos) {
    return;
  }
  const std::string line = sWarmRoom + "\t" + file + "\t" + want;
  if (sWarmTexSeen.size() >= 200000 || !sWarmTexSeen.insert(line).second) {
    return;
  }
  sWarmTex[sWarmRoom][file].push_back(want);
  // (appended by the writer thread: an open and close of a growing file per texture first drawn held the game thread
  // for whole frames at a room change, up to seconds a file on a PC whose scanner reads each file as it closes)
  if (const char* u = portPracticeUserDir(); u != nullptr && u[0] != '\0') {
    const std::string text = line + "\n";
    portBgAppend((std::string(u) + "/remake_room_warm_tex.txt").c_str(), text.data(), text.size());
  }
}

// modelFor's ask, noted under the room loading or shown now (not a battle's: its stage is its own)
void warmNote(const std::string& path, const char* tex, bool wrap) {
  if (sWarmRoom.empty() || sInBattleStage || !warmOn()) {
    return;
  }
  const std::string t = tex != nullptr ? tex : "";
  if (path.find('\t') != std::string::npos || t.find('\t') != std::string::npos ||
      path.find('\n') != std::string::npos || t.find('\n') != std::string::npos) {
    return;
  }
  std::vector<WarmModel>& v = sWarm[sWarmRoom];
  if (v.size() >= kWarmMax || !sWarmSeen.insert(sWarmRoom + "\t" + path + "\t" + t + (wrap ? "\t1" : "\t0")).second) {
    return;
  }
  v.push_back(WarmModel{path, t, wrap});
  if (const char* u = portPracticeUserDir(); u != nullptr && u[0] != '\0') { // (the writer thread: warmTexNote)
    const std::string text = sWarmRoom + "\t" + (wrap ? "1" : "0") + "\t" + path + "\t" + t + "\n";
    portBgAppend((std::string(u) + "/remake_room_warm.txt").c_str(), text.data(), text.size());
  }
}

// every texture model m's materials draw with made drawable now (decoded by the prewarm threads or here), as each
// would be on its first draw: the set prewarm queues
size_t warmTextures(Model& m) {
  size_t n = 0;
  auto want = [&](const std::string& w) {
    if (!w.empty() && m.tex.count(w) == 0) {
      textureFind(m, w);
      n++;
    }
  };
  for (const Material& mt : m.mats) {
    if (mt.noDraw || mt.cover || mt.tex.empty() || mt.state >= 0) {
      continue;
    }
    want(mt.tex[size_t(mt.texA0)]);
    for (const int k : {mt.bakeBlendTex, mt.cls.detailDummy ? -1 : mt.cls.detailSlot, mt.bakeTex, mt.patternTex,
                        mt.mulPatternTex, mt.starTex}) {
      if (k >= 0 && size_t(k) < mt.tex.size()) {
        want(mt.tex[size_t(k)]);
      }
    }
  }
  return n;
}

Model* modelFor(const std::string& path0, const char* tex, bool wrap);

// the model file modelFor(path0) would read, read ahead on the reader threads (rtex::readAhead): none when it is
// loaded already or known missing
void modelAhead(const std::string& path0) {
  const std::string path = rtNameOf(path0.c_str());
  if (sModels.count(path) != 0 || sModelMissing.count(path) != 0 || root().empty()) {
    return;
  }
  const std::string file = path.substr(0, std::min({path.find('#'), path.find('@'), path.find("%L")}));
  rtex::readAhead((fs::path(root()) / (file + ".bfres.zst")).string());
}

// the room's noted models read and their textures made drawable (portRemake3dRoomSet, behind the transition), and
// from now on what it asks for noted under it
void roomWarm(const std::string& key) {
  if (!warmOn()) {
    sWarmRoom.clear();
    return;
  }
  warmRead();
  sWarmRoom = key;
  const auto it = sWarm.find(key);
  if (it == sWarm.end() || it->second.empty()) {
    return;
  }
  const auto t0 = std::chrono::steady_clock::now();
  const std::vector<WarmModel> list = it->second; // (modelFor notes into the same map)
  for (const WarmModel& w : list) {
    modelAhead(w.path); // (read on the reader threads while the ones before them load here)
  }
  std::vector<Model*> models;
  for (const WarmModel& w : list) {
    if (Model* m = modelFor(w.path, w.tex.c_str(), w.wrap)) {
      models.push_back(m); // (first all read: their textures queued for the decoder threads together)
    }
  }
  size_t tex = 0;
  const auto wt = sWarmTex.find(key);
  for (Model* m : models) {
    tex += warmTextures(*m);
    if (wt != sWarmTex.end()) {
      if (const auto f = wt->second.find(m->file); f != wt->second.end()) {
        for (const std::string& w : f->second) {
          if (m->tex.count(w) == 0) {
            textureFind(*m, w); // (an expression or a blink's frame this room's draws made drawable before)
            tex++;
          }
        }
      }
    }
  }
  RLOG("room warm %s: %zu of %zu models, %zu textures made drawable (%.1f ms)", key.c_str(), models.size(),
       list.size(), tex,
       std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
}

Model* modelFor(const std::string& path0, const char* tex, bool wrap) {
  warmNote(path0, tex, wrap);
  const char* const named = rtNameOf(path0.c_str()); // (the rows' keys made names: a copy only when one changed)
  const std::string resolved = named != path0.c_str() ? std::string(named) : std::string();
  const std::string& path = named != path0.c_str() ? resolved : path0;
  tex = rtNameOf(tex);
  auto it = sModels.find(path);
  if (it != sModels.end()) {
    it->second->lastUse = sRoomGen;
    return it->second.get();
  }
  if (sModelMissing.count(path) != 0) {
    return nullptr;
  }
  const std::string& r = root();
  if (r.empty()) {
    return nullptr; // (not noted missing: the folder may be found later in the run, root)
  }
  // "path#RRGGBB": a grass tuft with its colour key painted (a model of its own, as its texture differs); "#" then
  // "F" = the keyed triangles drawn last (a flower's petals, over the green layer they lie on), else first (plain
  // grass: the keyed layer under its green twin)
  const size_t hash = path.find('#');
  // "path@SET": the same model with another texture set (rowModel: an Emblem Mario), cached under its own key
  const size_t at = path.find('@');
  // "path%L<n>": a grass blade model drawn with its albedo arrays' layer n (Model::texLayer)
  const size_t pct = path.find("%L");
  const std::string file = path.substr(0, std::min({hash, at, pct}));
  if (const char* e = envGet("TTYD_REMAKE_GRASSKEY"); e != nullptr && e[0] == '0' && hash != std::string::npos) {
    return modelFor(file, tex, wrap); // tests: the atlas as it is (cyan)
  }
  std::vector<fs::path> sets;
  for (const char* t = tex; t != nullptr && *t != '\0';) {
    const char* e = std::strchr(t, ';');
    const std::string one = e != nullptr ? std::string(t, size_t(e - t)) : std::string(t);
    sets.push_back(fs::path(r) / (one + ".bntx.zst"));
    t = e != nullptr ? e + 1 : "";
  }
  const auto loadT0 = std::chrono::steady_clock::now();
  std::unique_ptr<Model> m;
  if (pct != std::string::npos) {
    // (the layer must be set before the textures are read: loaded bare, then its textures through the layer)
    sPendingLayer = std::atoi(path.c_str() + pct + 2);
  }
  m = loadModel(fs::path(r) / (file + ".bfres.zst"), sets, wrap);
  sPendingLayer = 0;
  if (!m) {
    sModelMissing[path] = true;
    RLOG("missing: %s.bfres.zst (the GameCube model is drawn instead)", RK(file));
    return nullptr;
  }
  if (hash != std::string::npos && hash + 7 <= path.size()) {
    const unsigned long c = std::strtoul(path.substr(hash + 1, 6).c_str(), nullptr, 16);
    m->keyed = true;
    m->key[0] = uint8_t(c >> 16);
    m->key[1] = uint8_t(c >> 8);
    m->key[2] = uint8_t(c);
    // every tuft is two coincident layers, one sampling the key square (A1 44 of 84 triangles, A4 85 of 460: its
    // petal rings): the order picks the one shown (LEQUAL: the later wins at equal depth)
    const bool last = path.size() > hash + 7 && path[hash + 7] == 'F';
    for (Shape& s : m->shapes) {
      if (s.uv.empty()) {
        continue;
      }
      std::vector<uint32_t> keyTris, rest;
      for (size_t i = 0; i + 2 < s.idx.size(); i += 3) {
        bool k = true;
        for (size_t c3 = 0; c3 < 3 && k; c3++) {
          const size_t v = s.idx[i + c3];
          k = v * 2 + 1 < s.uv.size() && keyUv(s.uv[v * 2], s.uv[v * 2 + 1]);
        }
        (k ? keyTris : rest).insert((k ? keyTris : rest).end(), &s.idx[i], &s.idx[i] + 3);
      }
      s.idx = last ? rest : keyTris;
      s.idx.insert(s.idx.end(), last ? keyTris.begin() : rest.begin(), last ? keyTris.end() : rest.end());
      s.lods.clear(); // (the level of detail: a tuft keeps its one ordered level)
    }
  }
  m->lastUse = sRoomGen;
  prewarm(*m); // (its textures now, with the colour key set: not as each shape first shows)
  rperf::add(rperf::kModelLoads, 1);
  rperf::modelTime(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - loadT0).count(),
                   file.c_str());
  Model* p = m.get();
  sModels[path] = std::move(m);
  return p;
}

// $TTYD_REMAKE_KEEPSETS=all (tests: the old way, to measure against): every common and gobj set kept across a room
// change, the next area's or not, and the last room's placed objects' baked maps held until the next room's are read
bool keepAllSets() {
  static const bool v = [] {
    const char* e = envGet("TTYD_REMAKE_KEEPSETS");
    return e != nullptr && std::strcmp(e, "all") == 0;
  }();
  return v;
}

// a room changed: models no room drew since the last change are freed
void modelsRoomChanged(const std::string& nextArea) {
  // the old room's objects (map models: wrap) go now, before the next room's load, as do characters no room drew
  // since the last change: the old set and the new one never stand together (an iPhone was killed at every room
  // change, the next set loading over the last). The shared area sets stay a little (sBntxKeep), as the next room
  // of the same area reads them again. GX first catches up (AuroraGXSync, as the game's own draw sync before a
  // teardown): Aurora's thread reads texture bytes from these models as it goes.
  // (none freed while the live toggle holds the GameCube look: they weren't drawn, and a flip back shows them at
  // once; the first room change after it frees the ones still unused)
  static const bool keepObjects = envOn("TTYD_REMAKE_KEEPOBJECTS"); // (tests: the old way)
  // Only the sets the next room reads again are kept: its area's common set, the shared gobj set and default.bntx.
  // Every common set was kept before, the last area's too, so leaving the sewers' tik_07 for the town's gor_03 held
  // tik's whole set (with the rest, 80 MB of texture files) under gor_03's load, and an iPhone was ended there
  // (12-04). keepAllSets: as before (tests)
  sBntxKeep.clear();
  for (auto& [path, w] : sBntxFiles) {
    const fs::path fp(path);
    const std::string name = fp.filename().string(), dir = fp.parent_path().filename().string();
    const bool shared = name == "default.bntx.zst" || name == "gobj.bntx.zst";
    const bool areaSet = dir == "common" && !nextArea.empty() && name == nextArea + ".bntx.zst";
    const bool old = path.find("common") != std::string::npos || path.find("gobj") != std::string::npos;
    if (keepAllSets() ? old : (shared || areaSet)) {
      if (auto raw = w.lock()) {
        sBntxKeep.push_back(raw);
      }
    }
  }
  sBntxKeepFrames = 180;
  bool synced = false;
  for (auto it = sModels.begin(); it != sModels.end() && !portRemakeLookHeld();) {
    if (it->second->lastUse < sRoomGen || (it->second->wrap && !keepObjects)) {
      if (!synced) {
        AuroraGXSync();
        synced = true;
      }
      RLOG("freed %s", it->second->file.c_str());
      feetForget();
      it = sModels.erase(it);
    } else {
      ++it;
    }
  }
  if (synced) {
    sEmblemMirrored.clear();
    sShowAll.clear();
    sCoatRowHeld.clear();
    sItemPics.clear();
  }
  for (auto it = sTexShared.begin(); it != sTexShared.end();) {
    it = it->second.expired() ? sTexShared.erase(it) : std::next(it);
  }
  for (auto it = sBntxFiles.begin(); it != sBntxFiles.end();) {
    it = it->second.expired() ? sBntxFiles.erase(it) : std::next(it);
  }
  sRoomGen++;
}

// ---- what the remake look holds in memory (memTally): the flight record and the log say it at each room's load, so a
// phone's climb can be read by part (an iPhone 17 Pro gained ~200 MB a room change and was ended at gor_04, 11-30)
template <typename T>
size_t vecBytes(const std::vector<T>& v) {
  return v.capacity() * sizeof(T);
}
// a model's own bytes: its file, its shapes' arrays and display lists (textures apart: shared between models)
size_t modelBytes(const Model& m, size_t* lists) {
  size_t n = vecBytes(m.raw), dl = 0;
  for (const Shape& s : m.shapes) {
    n += vecBytes(s.pos) + vecBytes(s.uv) + vecBytes(s.nrm) + vecBytes(s.uv1) + vecBytes(s.uv2) + vecBytes(s.uv3) +
         vecBytes(s.tan) + vecBytes(s.clr) + vecBytes(s.idx) + vecBytes(s.castIdx) + vecBytes(s.bi) + vecBytes(s.bw) +
         vecBytes(s.giClr);
    dl += vecBytes(s.dlBuf) + vecBytes(s.castBuf) + vecBytes(s.bakeBuf) + vecBytes(s.reflBuf);
    for (const Shape::Lod& l : s.lods) {
      n += vecBytes(l.idx);
      dl += vecBytes(l.dlBuf) + vecBytes(l.castBuf) + vecBytes(l.bakeBuf) + vecBytes(l.reflBuf);
    }
  }
  if (lists != nullptr) {
    *lists += dl;
  }
  return n + dl;
}
extern std::unique_ptr<Model> sRoomModel;
int sTallyAt = 0; // (frames to the room's second tally)

// the GPU memory the backend pooled and no longer uses let go (AuroraReduceGpuMemory: staging and upload buffers,
// pooled heaps), once, after the next submit: at a room change, the old room freed, behind its transition. Never while
// the room is shown (once a room was up, 12-05: the next uploads make their heaps again, a held frame).
// $TTYD_REMAKE_GPU_LETGO=0: kept for the run, as before (tests)
void gpuMemoryLetGo() {
  static const bool off = envOff("TTYD_REMAKE_GPU_LETGO");
  if (!off) {
    AuroraReduceGpuMemory();
  }
}
void memTally(const char* when) {
  std::set<const Tex*> seen;
  size_t texBytes = 0, roomBytes = 0, roomLists = 0, objBytes = 0, objLists = 0, files = 0, filesN = 0;
  auto texOf = [&](const Model& m) {
    for (const auto& [name, t] : m.tex) {
      if (t && seen.insert(t.get()).second) {
        texBytes += vecBytes(t->gx) + vecBytes(t->bc5s);
      }
    }
  };
  if (sRoomModel) {
    roomBytes = modelBytes(*sRoomModel, &roomLists);
    texOf(*sRoomModel);
  }
  for (const auto& [path, m] : sModels) {
    objBytes += modelBytes(*m, &objLists);
    texOf(*m);
  }
  if (sDisposBake) {
    texOf(*sDisposBake);
  }
  for (const auto& [path, w] : sBntxFiles) {
    if (auto raw = w.lock()) {
      files += vecBytes(*raw);
      filesN++;
    }
  }
  size_t defMesh = 0, defTex = 0, defMeshN = 0, defTexN = 0;
  rdef::memStats(defMesh, defTex, defMeshN, defTexN);
  // (and what the counters above left out, 12-04: the remake's own count was a tenth of what a room change left in
  // use) the probe sets kept and the one drawn, the effect models (kept for the run), the textures freed whose GX
  // objects wait for texObjsDrain; Aurora's live GPU textures and its caches; the backend's GPU memory: Dawn's
  // estimate of the textures and buffers alive, and what its allocators use against what they hold (pooled: what
  // gpuMemoryLetGo lets go). On a phone all of it counts against the app's limit; on a computer the GPU's own memory
  // doesn't, its upload heaps do
  size_t giN = 0, fxN = 0, fxBytes = 0, deadObjs = 0;
  const size_t giBytes = giKeptBytes(giN), giNow = giVolumeBytes(sGi);
  rfx3d::fxModelsBytes(fxN, fxBytes);
  {
    std::lock_guard lk(texObjsMu());
    deadObjs = texObjsDead().size();
  }
  AuroraResourceStats ar{};
  AuroraGpuMemoryStats gm{};
  if (aurora_get_backend() != BACKEND_AUTO) {
    AuroraGetResourceStats(&ar);
    AuroraGetGpuMemoryStats(&gm);
  }
  char line[900];
  std::snprintf(line, sizeof(line),
                "remake memory %s: room %zu MB (lists %zu), %zu models %zu MB (lists %zu), %zu textures %zu MB, %zu "
                "texture files %zu MB, deferred %zu meshes %zu MB + %zu maps %zu MB, light probes %zu kept %zu MB + "
                "drawn %zu MB, %zu effect models %zu MB, %zu texture objects to let go | aurora %u textures %llu MB "
                "(content %llu MB, copies %llu MB) | GPU textures %llu MB, buffers %llu MB, allocators %llu MB used of "
                "%llu MB held, %u let-gos (%s)",
                when, roomBytes >> 20, roomLists >> 20, sModels.size(), objBytes >> 20, objLists >> 20, seen.size(),
                texBytes >> 20, filesN, files >> 20, defMeshN, defMesh >> 20, defTexN, defTex >> 20, giN,
                giBytes >> 20, giNow >> 20, fxN, fxBytes >> 20, deadObjs, ar.textures,
                (unsigned long long)(ar.textureBytes >> 20), (unsigned long long)(ar.contentBytes >> 20),
                (unsigned long long)(ar.copyBytes >> 20), (unsigned long long)(gm.textureBytes >> 20),
                (unsigned long long)(gm.bufferBytes >> 20), (unsigned long long)(gm.allocatorUsed >> 20),
                (unsigned long long)(gm.allocatorHeld >> 20), gm.reduces, portMemGuardNowText());
  RLOG("%s", line);
  portFlightMark("%s", line);
}

// the row for a GameCube file (and the animation playing: a row with its prefix first, then the file's own)
const CharRow* charRow(const char* file, const char* anim = nullptr) {
  static std::unordered_map<std::string, const CharRow*> byFile;
  if (byFile.empty()) {
    for (const CharRow& c : kRemakeChars) {
      byFile.emplace(c.prefix != nullptr ? std::string(c.gc) + "|" + c.prefix : std::string(c.gc), &c);
    }
  }
  if (anim != nullptr) {
    // a row for this very animation first (a "prefix" that is a whole name: d_mario's W_2 is Goombella's 8-bit
    // walk, its W_1 Mario's: one GameCube file, a remake model per character)
    auto exact = byFile.find(std::string(file) + "|" + anim);
    if (exact != byFile.end()) {
      return exact->second;
    }
    if (const char* u = std::strchr(anim, '_')) {
      auto it = byFile.find(std::string(file) + "|" + std::string(anim, size_t(u - anim) + 1));
      if (it != byFile.end()) {
        return it->second;
      }
    }
  }
  auto it = byFile.find(file);
  if (it == byFile.end()) {
    return nullptr;
  }
  // a map object (blocks, switches, pipes, chests: the mobj rows, not the battle items' mobj/battle) belongs with the
  // rooms (Remake rooms: remake_look.cpp): with the rooms off the GameCube's draws on the GameCube room
  // (Remake rooms' Objects: portRemakeLookPart; $TTYD_REMAKE_MAPS=1, the tests' rooms without the setting, as before)
  const std::string_view model = it->second->model;
  static const bool mapsForced = envOn("TTYD_REMAKE_MAPS") && !envOff("TTYD_REMAKE_MAPS") &&
                                 portLabStashed("remake_maps") == 0;
  if (model.rfind("mobj/", 0) == 0 && model.rfind("mobj/battle/", 0) != 0 &&
      !(mapsForced || portRemakeLookPart(PORT_RM_OBJECTS) != 0)) {
    return nullptr;
  }
  return it->second;
}

// an object row's texture sets (kLit rows and their extra models): the ones a placed object takes (the room area's
// common set, gobj, common/default), plus the set of an area's own mobj folder ("mobj/kpa/<model>" reads
// common/kpa). Empty with $TTYD_REMAKE_ROWSETS=0 (no sets: the old way)
std::string objectRowSets(const std::string& model) {
  static const bool off = envOff("TTYD_REMAKE_ROWSETS");
  if (off) {
    return std::string();
  }
  const std::string area = sRoomName.substr(0, sRoomName.find('_'));
  std::string sets = "graphics/textures/common/" + area;
  if (model.rfind("mobj/", 0) == 0) {
    const size_t e = model.find('/', 5);
    const std::string folder = e == std::string::npos ? std::string() : model.substr(5, e - 5);
    if (folder.size() == 3 && folder != area) {
      sets += ";graphics/textures/common/" + folder;
    }
  }
  return sets + ";graphics/textures/gobj;graphics/textures/common/default";
}

// a row's front or back model, with its texture sets ("<model>.M"; the back one's, then the front's). A row's own
// set (c.tex: "MAR.L") goes first and keys the model apart ("character/pera/MAR@MAR.L"), so Emblem Mario and plain
// Mario can both be loaded (the Start menu's preview beside the field)
// back: the back model's path, or nullptr for the front
Model* rowModelAt(const CharRow& c, const char* back) {
  std::string own, key;
  if (c.tex != nullptr) {
    const char* slash = std::strrchr(c.model, '/');
    own = (slash != nullptr ? std::string(c.model, size_t(slash - c.model) + 1) : std::string()) + c.tex + ";";
    key = std::string("@") + c.tex;
  }
  // the shared sets after a row's own (missing-texture class, as the swap rows in swapsDraw): a character's decals
  // read the shared decay ramp from common/default (15 models: their footprints went undrawn), and
  // an object row (kLit) had no sets at all, so a shape whose colour lives in the area's set drew nothing (kpa's
  // step pipes' bodies) and the treasure box, switch and block decals lost their footprint.
  // An object row with no set of its own takes the sets a placed object takes, under the same key (one model for
  // both: whichever loaded first used to decide). $TTYD_REMAKE_ROWSETS=0: as before
  static const bool rowSetsOff = envOff("TTYD_REMAKE_ROWSETS");
  const std::string shared = rowSetsOff ? std::string() : std::string(";graphics/textures/common/default");
  if (back != nullptr) {
    const std::string sets = own + back + ".M;" + c.model + ".M" + shared;
    if (Model* m = modelFor(back + key, sets.c_str(), false)) {
      return m;
    }
  }
  if ((c.flags & kLit) != 0) {
    const std::string sets = c.tex == nullptr ? objectRowSets(c.model) : std::string();
    return modelFor(c.model + key, sets.c_str(), true);
  }
  const std::string set = own + c.model + ".M" + shared;
  return modelFor(c.model + key, set.c_str(), false);
}

Model* rowModel(const CharRow& c, bool back) {
  const size_t n = std::strlen(c.gc);
  back = back || (c.flags & kBackFile) != 0 ||
         (n > 2 && std::strcmp(c.gc + n - 2, "_r") == 0); // a back file (a_mario_r): from behind throughout
  return rowModelAt(c, back ? c.back : nullptr);
}

// Peach's ponytail (port/peach_hair.h; the Wardrobe's Hairstyle) on the remake's Peach: she has a stand with her hair
// tied up and one with it down, and the parts the two show differently are the hairstyle. Her stand, idle, walk, run
// and talk play as the tied-up clips by the GameCube's names (peach_hair_pc.c); in every other clip those parts are
// put as the tied-up stand has them. A clip that has any of them otherwise than her stand with it down (the tied-up
// ones, her invisible ones) is left as it is. Read from the player's own model. $TTYD_REMAKE_PONYTAIL=0: off
bool animVis(const Model& m, const Anim& a, size_t bone) {
  bool v = m.bones[bone].visible;
  for (const auto& vb : a.visBase) {
    if (vb.first == int(bone)) {
      v = vb.second;
    }
  }
  return v;
}
void ponytailPose(Model& m, Pose& p) {
  static const bool off = envOff("TTYD_REMAKE_PONYTAIL");
  if (off || portPeachHairPoseOn(sCharInst) == 0) {
    return;
  }
  const auto down = m.animByName.find(rtNameOf("#hc08da950d1a4aa68")), tied = m.animByName.find(rtNameOf("#h731a101549092fef"));
  if (down == m.animByName.end() || tied == m.animByName.end()) {
    return;
  }
  const Anim &d = m.anims[size_t(down->second)], &t = m.anims[size_t(tied->second)];
  std::vector<std::pair<size_t, bool>> parts;
  for (size_t i = 0; i < m.bones.size() && i < p.vis.size(); i++) {
    const bool vd = animVis(m, d, i), vt = animVis(m, t, i);
    if (vd == vt) {
      continue;
    }
    if (p.vis[i] != vd) {
      return;
    }
    parts.emplace_back(i, vt);
  }
  for (const auto& [i, v] : parts) {
    p.vis[i] = v;
  }
  static std::unordered_set<std::string> told;
  if (!parts.empty() && p.anim != nullptr && told.insert(m.file + p.anim->name).second) {
    RLOG("ponytail: %s %s: %zu parts", RK(m.file), p.anim->name.c_str(), parts.size());
  }
}

bool backAnim(const char* n) {
  const size_t k = std::strlen(n);
  return k > 4 && n[k - 1] == 'R' && n[k - 2] != '_';
}

const Anim* animNamed(Model& m, const char* name) {
  auto it = m.animByName.find(rtNameOf(name));
  return it == m.animByName.end() ? nullptr : &m.anims[size_t(it->second)];
}

/* The remake's own animation aliases, read at run time from the player's remake files (port/remake_models.h: every
 * model entry's states -> faces -> groups -> aliases, cached in the user folder; nothing of it is shipped), keyed by
 * the group's model file and the GameCube name, every row's clip kept in the tables' order, so a clip the
 * model lacks falls to the next as the committed tables do. Built once, on first use. Empty without remake files or
 * Zstandard (headless): the committed tables alone, as before.
 *   byContext: the non-battle families' rows as the plain name, the battle family's as "name@b" and, where no
 *     non-battle row has that name, as the plain name too;
 *   field / battle: the non-battle families' rows / the battle family's, by the plain name;
 *   part: the battle family's by the group's key, which is a GameCube file ("c_buki1": Cortez's sword, the battle
 *     unit part that model draws), then the plain name. */
using RtNameMap = std::unordered_map<std::string, std::vector<const char*>>; // name -> clips
using RtAliasMap = std::unordered_map<std::string, RtNameMap>;                 // file -> name -> clips
struct RtAliasSets {
  RtAliasMap byContext, field, battle;
  std::unordered_map<std::string, RtAliasMap> part; // file -> GameCube file -> name -> clips (RtAliasMap's shape)
};
const RtAliasSets& rtAliasSets() {
  static const RtAliasSets sets = [] {
    RtAliasSets out;
    // the models' folder (root(): $TTYD_REMAKE_ROOT or the picked music folder's romfs), else the reader's own
    const int n = rtModelsLoad(root().empty() ? nullptr : root().c_str(), portPracticeUserDir());
    std::set<std::pair<std::string, std::string>> plainNb;
    for (int pass = 0; pass < 3; pass++) { // non-battle plain, battle "@b", battle plain where non-battle has none
      for (int i = 0; i < n; i++) {
        const RtModelAlias* a = rtModelAliasAt(i);
        if (a == nullptr || a->file == nullptr || a->from == nullptr || a->to == nullptr) {
          continue;
        }
        const bool bt = std::strcmp(a->family, "battle") == 0;
        if (pass == 0 && !bt) {
          out.byContext[a->file][a->from].push_back(a->to);
          out.field[a->file][a->from].push_back(a->to);
          plainNb.emplace(a->file, a->from);
        } else if (pass == 1 && bt) {
          out.byContext[a->file][std::string(a->from) + "@b"].push_back(a->to);
          out.battle[a->file][a->from].push_back(a->to);
          if (a->key != nullptr) {
            out.part[a->file][a->key][a->from].push_back(a->to);
          }
        } else if (pass == 2 && bt && plainNb.count({a->file, a->from}) == 0) {
          out.byContext[a->file][a->from].push_back(a->to);
        }
      }
    }
    RLOG("anim aliases: %d from the remake's model tables, %zu model files", n, out.byContext.size());
    return out;
  }();
  return sets;
}

// the clips of `map` under file and name, or nullptr
const std::vector<const char*>* rtFind(const RtAliasMap& map, const std::string& file, const std::string& name) {
  auto f = map.find(file);
  if (f == map.end()) {
    return nullptr;
  }
  auto r = f->second.find(name);
  return r == f->second.end() ? nullptr : &r->second;
}

std::string rtBaseName(const std::string& k) {
  const size_t at = k.find('@');
  return at == std::string::npos ? k : k.substr(0, at);
}

/* A table's rule rows (our side only, never a remake name): {"@part", "<GameCube file>"}: the remake's battle group
 * keyed by that file is the table's part (Cortez's second form, c_korutesu2, plays c_korutesu1's); {"@field",
 * "battle"}: outside battle too the part's clips come first (Cortez's and Kammy's battle models in a cutscene). */
const char* tableRule(const CharRow& t, const char* name) {
  for (size_t i = 0; i < t.nAnims; i++) {
    if (std::strcmp(t.anims[i].gc, name) == 0) {
      return t.anims[i].remake;
    }
  }
  return nullptr;
}

// the first row drawing with this row's table (one table for every Yoshi colour or Vivian's enemy model: the
// remake's aliases are the first row's model's, YOSB, VVA); the row itself without a table
const CharRow& tableHome(const CharRow& t) {
  if (t.nAnims == 0) {
    return t;
  }
  for (const CharRow& c : kRemakeChars) {
    // (the same count too: a table left with no rows of its own is a zero-length array at its neighbour's address,
    // and Bobbery's empty one took Peach's table home: every Peach pick by Bobbery's aliases, none found)
    if (c.anims == t.anims && c.nAnims == t.nAnims) {
      return c;
    }
  }
  return t;
}

// a remake model drawn by rows with different tables (Cortez's or Kammy's sub-parts, a shell and its rider): the
// file's aliases are the whole model's, so such rows take the part's (rtAliasesFor)
bool sharedModel(const CharRow& t) {
  static const std::set<std::string> sharedModels = [] {
    std::map<std::string, std::set<const AnimAlias*>> tables;
    for (const CharRow& c : kRemakeChars) {
      if (c.nAnims != 0) {
        tables[c.model].insert(c.anims);
      }
    }
    std::set<std::string> out;
    for (const auto& [model, ts] : tables) {
      if (ts.size() > 1) {
        out.insert(model);
      }
    }
    return out;
  }();
  return sharedModels.count(t.model) != 0;
}

std::string modelFileOf(const CharRow& t) {
  const char* model = rtNameOf(t.model);
  const char* slash = std::strrchr(model, '/');
  return slash != nullptr ? slash + 1 : model;
}

/* The part of a sub-part row's model: the table's "@part", else the row's own GameCube file when the remake's battle
 * family has a group keyed by it, else the first such file among the rows drawing with the same table (c_karon's
 * table is c_karon_h's too: the field Dull Bones play the battle one's group); nullptr: none */
const RtNameMap* rtPartOf(const CharRow& t, const std::string& file) {
  const auto& parts = rtAliasSets().part;
  auto f = parts.find(file);
  if (f == parts.end()) {
    return nullptr;
  }
  auto keyed = [&](const char* gc) -> const RtNameMap* {
    auto p = f->second.find(gc);
    return p == f->second.end() ? nullptr : &p->second;
  };
  if (const char* pk = tableRule(t, "@part")) {
    return keyed(pk);
  }
  if (const RtNameMap* p = keyed(t.gc)) {
    return p;
  }
  for (const CharRow& c : kRemakeChars) {
    if (c.anims == t.anims && c.nAnims != 0) {
      if (const RtNameMap* p = keyed(c.gc)) {
        return p;
      }
    }
  }
  return nullptr;
}

void appendClips(std::vector<const char*>& out, const std::vector<const char*>* v) {
  if (v != nullptr) {
    out.insert(out.end(), v->begin(), v->end());
  }
}

/* The run-time aliases of a row for a key ("M_W_1" or "M_W_1@b"), in the order they are tried: the remake's own
 * pairs for the table's model file (tableHome), by context; a sub-part's model (sharedModel) its part's battle
 * clips in battle, and outside battle the field families' then the part's ("@field battle": the part's first).
 * Empty: none (objects keep their resting state: no alias table) */
std::vector<const char*> rtAliasesFor(const CharRow& t, const std::string& k) {
  std::vector<const char*> out;
  if ((t.flags & kPaper) == 0) {
    return out;
  }
  const CharRow& home = tableHome(t);
  const std::string file = modelFileOf(home);
  const RtAliasSets& sets = rtAliasSets();
  if (!sharedModel(home)) {
    appendClips(out, rtFind(sets.byContext, file, k));
    return out;
  }
  const std::string name = rtBaseName(k);
  const RtNameMap* part = rtPartOf(t, file);
  const std::vector<const char*>* own = nullptr;
  if (part != nullptr) {
    auto p = part->find(name);
    own = p == part->end() ? nullptr : &p->second;
  }
  if (k.size() > 2 && k.compare(k.size() - 2, 2, "@b") == 0) {
    appendClips(out, own);
    return out;
  }
  const char* fieldRule = tableRule(t, "@field");
  const bool partFirst = fieldRule != nullptr && std::strcmp(fieldRule, "battle") == 0;
  if (partFirst) {
    appendClips(out, own);
  }
  appendClips(out, rtFind(sets.field, file, name));
  if (!partFirst) {
    appendClips(out, own);
  }
  return out;
}

/* A committed row's rule for one of the remake's own aliases, by our side only: "=" [FILE] ["/b" | "/f" [N]], the
 * remake's alias for the row's own GameCube name g (without "@b") in model file FILE (default: the table's), by
 * context (as rtAliasesFor; another FILE: its plain or "@b" pairs as g says), or from the battle (/b) or field (/f)
 * families only, N: the N-th distinct clip of those (0 first). No remake name is committed: the rows that keep a
 * pick the run-time rule would not make say how to find it (Bowser's battle stand takes Mario's field one,
 * "=MAR/f"; Mario's hammer moves the hammer file's, "=<file>"). */
std::vector<const char*> rtAliasToken(const CharRow& t, const char* g, const char* tok) {
  std::vector<const char*> out;
  std::string body = rtNameOf(tok) + 1;
  char fam = 0;
  int nth = -1;
  const size_t slash = body.find('/');
  if (slash != std::string::npos) {
    fam = slash + 1 < body.size() ? body[slash + 1] : 0;
    if (slash + 2 < body.size()) {
      nth = std::atoi(body.c_str() + slash + 2);
    }
    body.resize(slash);
  }
  const std::string own = modelFileOf(tableHome(t));
  const std::string file = body.empty() ? own : body;
  const RtAliasSets& sets = rtAliasSets();
  if (fam == 'b' || fam == 'f') {
    const std::vector<const char*>* v = rtFind(fam == 'b' ? sets.battle : sets.field, file, rtBaseName(g));
    std::vector<const char*> distinct;
    if (v != nullptr) {
      for (const char* c : *v) {
        if (std::find_if(distinct.begin(), distinct.end(), [&](const char* d) { return std::strcmp(c, d) == 0; }) ==
            distinct.end()) {
          distinct.push_back(c);
        }
      }
    }
    if (nth < 0) {
      return distinct;
    }
    if (size_t(nth) < distinct.size()) {
      out.push_back(distinct[size_t(nth)]);
    }
    return out;
  }
  if (file == own) {
    return rtAliasesFor(t, g);
  }
  appendClips(out, rtFind(sets.byContext, file, g));
  return out;
}

// whether a row's committed table has a GameCube name (with or without "@b"): then it alone answers for that name
// (our own rows, and the rule rows beside them in their order); the "@" rule rows are no names
bool tableHasName(const CharRow& t, const std::string& k) {
  const size_t at = k.find('@');
  const size_t n = at == std::string::npos ? k.size() : at;
  for (size_t i = 0; i < t.nAnims; i++) {
    const char* g = t.anims[i].gc;
    if (g[0] != '@' && std::strncmp(g, k.c_str(), n) == 0 && (g[n] == '\0' || g[n] == '@')) {
      return true;
    }
  }
  return false;
}

// the remake animation for the GameCube one, in battle or not (and how it was found, for the log)
const Anim* pickAnimFor(Model& m, const CharRow& c, const char* gc, bool battle, const char** how) {
  const bool hashed = gc[0] == '#'; // (one of the remake's names asked for by the port: remake_3d_pc.c's stills)
  gc = rtNameOf(gc); // (a remake battle pose table's own names: "*" + an alias, or a clip)
  std::string key = battle ? std::string(gc) + "@b" : std::string(gc);
  auto cached = m.animPick.find(key);
  if (cached != m.animPick.end()) {
    *how = cached->second.second;
    return cached->second.first;
  }
  const Anim* a = nullptr;
  *how = "table";
  const CharRow* also = c.also != nullptr ? charRow(c.also) : nullptr;
  // a row's own: its committed rows for k, else (no committed row of that name) the remake's aliases of its model
  auto byRow = [&](const CharRow& t, const std::string& k) -> const Anim* {
    for (size_t i = 0; i < t.nAnims; i++) {
      if (k != t.anims[i].gc) {
        continue;
      }
      if (t.anims[i].remake[0] != '=') {
        if (const Anim* f = animNamed(m, t.anims[i].remake)) {
          return f;
        }
        continue;
      }
      for (const char* to : rtAliasToken(t, t.anims[i].gc, t.anims[i].remake)) { // a rule row: by our side only
        if (const Anim* f = animNamed(m, to)) {
          return f;
        }
      }
    }
    if (!tableHasName(t, k)) {
      for (const char* to : rtAliasesFor(t, k)) {
        if (const Anim* f = animNamed(m, to)) {
          return f;
        }
      }
    }
    return nullptr;
  };
  auto byTable = [&](const std::string& k) -> const Anim* {
    if (const Anim* f = byRow(c, k)) {
      return f;
    }
    return also != nullptr ? byRow(*also, k) : nullptr;
  };
  if (battle) {
    a = byTable(key);
  }
  if (a == nullptr) {
    a = byTable(gc);
  }
  if (a == nullptr) {
    std::string bare = gc;
    if (bare.size() > 1 && bare.back() == 'R' && bare[bare.size() - 2] != '_') {
      bare.pop_back(); // a back model's "M_W_1R" is the front's "M_W_1"
      a = byTable(bare);
    }
  }
  if (a == nullptr && (gc[0] == '*' || hashed || (gc[0] == 'N' && gc[1] == '_' && gc[2] >= 'A' && gc[2] <= 'Z'))) {
    // one of the remake's own names (a remake battle pose table's: animdrv.c's remake-only names) no table or alias
    // answers: the model's clip of that name ("*<name>" is the model tables' alias, else its clip <name>)
    if ((a = animNamed(m, gc[0] == '*' ? gc + 1 : gc)) != nullptr) {
      *how = "own";
    }
  }
  if (a == nullptr) {
    *how = "kind";
    a = animNamed(m, kindStandIn(gc));
    if (a == nullptr) {
      a = animNamed(m, "N_WaitA1");
    }
    if (a == nullptr) {
      a = animNamed(m, "C1"); // an object's resting state
    }
    if (a == nullptr && !m.anims.empty()) {
      a = &m.anims[0];
    }
  }
  m.animPick[key] = {a, *how};
  return a;
}

const Anim* pickAnim(Model& m, const CharRow& c, const char* gc, const char** how) {
  return pickAnimFor(m, c, gc, (c.flags & kBattle) != 0 || sInBattle, how);
}

// Mario's animations (field, then battle: anim_parity.py cnames), every one a Play-as pick can play
const struct {
  const char* name;
  int battle;
} kMarioAnimNames[] = {
#include "../../src/common/play_as_mario_anims.inc"
};

/* Whether a Play-as row (one with "also": Luigi, Peach, Bowser, Brothers Luigi and the Bros. Attacks on
 * c_luigi_pc) draws its remake model at all: only when every one of Mario's animations has a real
 * or mapped remake clip on it. Otherwise the GameCube model plays every move for the whole session, so a pick never
 * flips models mid-move. Decided once per row and logged once, tagged "rowcover".
 * M_H_12 (Hammer Throw's flight) is never drawn as the pick (luigi_pc.c thrownDraw), so it doesn't count. */
std::unordered_map<const CharRow*, bool> sRowCovered; // (namesRetry forgets it when the names arrive)
bool rowCovered(const CharRow& c) {
  auto& decided = sRowCovered;
  auto it = decided.find(&c);
  if (it != decided.end()) {
    return it->second;
  }
  int missing = 0, total = 0;
  std::string names;
  bool model = true;
  for (const auto& n : kMarioAnimNames) {
    if (std::strcmp(n.name, "M_H_12") == 0) {
      continue;
    }
    total++;
    Model* m = rowModel(c, backAnim(n.name));
    if (m == nullptr) {
      model = false;
      break;
    }
    const char* how = "";
    pickAnimFor(*m, c, n.name, n.battle != 0 || (c.flags & kBattle) != 0, &how);
    if (std::strcmp(how, "kind") == 0 && !retargetCovers(c.gc, n.name)) {
      missing++;
      if (missing <= 12) {
        names += std::string(" ") + n.name + (n.battle ? "@b" : "");
      }
    }
  }
  const bool ok = model && missing == 0;
  decided[&c] = ok;
  if (!model) {
    RLOG("rowcover %s: GameCube model all session (no remake model %s)", c.gc, c.model);
  } else if (ok) {
    RLOG("rowcover %s: remake model %s, all %d of Mario's animations have a remake clip", c.gc, c.model, total);
  } else {
    RLOG("rowcover %s: GameCube model all session; %d of Mario's %d animations have no remake clip on %s:%s%s", c.gc,
         missing, total, c.model, names.c_str(), missing > 12 ? " ..." : "");
  }
  return ok;
}

/* $TTYD_REMAKE_ANIM_DUMP=1 (tests): once, every one of Mario's animations as his own rows pick it (a_mario, from
 * behind a_mario_r, in battle b_mario), one "[remake3d] mariopick" line each with how it was found. A "kind" pick
 * the retarget doesn't pose is a move the GameCube model plays mid-walk (gcMove): a model flip on screen. */
void marioPickDump() {
  static bool done = false;
  if (done || !envOn("TTYD_REMAKE_ANIM_DUMP")) {
    return;
  }
  done = true;
  int flips = 0;
  for (const auto& n : kMarioAnimNames) {
    const char* file = n.battle ? "b_mario" : backAnim(n.name) ? "a_mario_r" : "a_mario";
    const CharRow* c = charRow(file);
    Model* m = c != nullptr ? rowModel(*c, backAnim(n.name)) : nullptr;
    if (m == nullptr) {
      RLOG("mariopick %s %s: no model", file, n.name);
      continue;
    }
    const char* how = "";
    const Anim* a = pickAnimFor(*m, *c, n.name, n.battle != 0, &how);
    const bool rt = retargetCovers(file, n.name);
    const bool flip = std::strcmp(how, "kind") == 0 && !rt;
    flips += flip ? 1 : 0;
    RLOG("mariopick %s %s -> %s %s (%s%s)%s", file, n.name, m->file.c_str(), a != nullptr ? a->name.c_str() : "-", how,
         rt ? ", retarget" : "", flip ? " FLIP" : "");
  }
  RLOG("mariopick done: %d of Mario's animations flip to the GameCube model", flips);
}

/* How far a character that floats is lifted off the floor, as a share of its model's height (bounds, as rowScale
 * takes them). None by default: the remake's VVA clips already hang Vivian's tail down to the place the game hands
 * over, which is how the remake draws her; the GameCube's hover (a third of her height) added on top left her
 * floating well above the floor (playtest 1, Rogueport plaza, 11-23). $TTYD_REMAKE_LIFT=<share> lifts the VVA /
 * enemy rows for a side-by-side check against the GameCube (0.30 = its hover). */
float rowLift(const CharRow& c, const Model& m) {
  static const char* env = envGet("TTYD_REMAKE_LIFT");
  if (env == nullptr || c.model == nullptr ||
      (std::strcmp(rtNameOf(c.model), "character/pera/VVA") != 0 &&
       std::strcmp(rtNameOf(c.model), rtNameOf("character/pera/#ha5c27f6e64a0b48c")) != 0)) {
    return 0.0f;
  }
  return float(std::atof(env)) * std::fmax(m.maxY - std::fmin(m.minY, 0.0f), 0.01f);
}

/* Whether a character row is drawn at the one size every character shares, 5.00 GameCube units per remake unit (Mario
 * 1.3 x 23.5 over his 6.11, the partners' measured fits): the remake's own characters stand to each other as they do
 * in the remake, so lookalike NPCs match whatever their GameCube models' heights. Not: rows sized by another's model or a set height (Mario's files, the paper forms), the sub-parts of a
 * model other tables share (Cortez's, Kammy's ...: the GameCube part's height is no measure of the whole), the 8-bit
 * models, and the rows below whose GameCube model holds something else than the remake one at the same scale (a
 * shadow card, a crowd, a model of two: by their measured k far from 5, kept as fitted).
 * $TTYD_REMAKE_UNIFORM=0: every row by its fit (as before) */
/* A sub-part row whose remake model is the whole rig with every piece on its own bones, shown by the clip: drawn at
 * the whole's size (the shared 5.00), so every piece stands where the whole has it. Cortez's #h269f609bf01632d2 holds his forms,
 * the bone pile, his four weapons and the falling sword; each row fitted to its own GameCube piece drew the whole rig
 * 242-925 units tall, once per piece (11-27 audit A2). Measured against its piece's GameCube bounds such a row is
 * meaningless, so the size log says "part" */
bool wholeScalePart(const CharRow& c) {
  // (his third form is his skull and hands alone: 58 units on the GameCube, the whole rig's size on the remake).
  // The Shadow Queen's true form alike: #hb092a152977b88ad holds her body, tiara, faces and hair, which the GameCube splits
  // into c_q_kage_b / _f / _h; each fitted to its own piece drew three tiaras at three sizes
  static const char* const kParts[] = {"c_korutesu3", "c_honezuka", "c_buki1",   "c_buki2",   "c_buki3",
                                       "c_buki4",     "c_otitabuki", "c_q_kage_b", "c_q_kage_f", "c_q_kage_h"};
  for (const char* p : kParts) {
    if (std::strcmp(c.gc, p) == 0) {
      return true;
    }
  }
  return false;
}

bool uniformSize(const CharRow& c) {
  static const bool off = envOff("TTYD_REMAKE_UNIFORM");
  // (not here any more: the Bob-omb enemy, fitted at 7.6: half as tall again as the GameCube's, in battle and on its
  // Tattle card)
  static const char* const kOwnFit[] = {
      "c_gonbaba3",  // Hooktail's shadow card
      "c_gonbaba4",  // the audience Hooktail eats
      "c_bom_sen",   // the parachuting Bob-omb (its rest pose holds the parachute)
      "c_sinemon_a", // the Iron Clefts: their clips hold the 1.5 the GameCube's battle scales them by, so they are
      "c_sinemon_m", // fitted at the other Clefts' 5.00 less that (0.747: at 0.59 their Tattle cards' stood small)
      "c_koopa2",    // Bowser in the side-view stages
      // the three dragons: at the shared 5.00 Hooktail stood 1.6x the GameCube's on the battle stage, her head over
      // the battle menu and through the proscenium (11-27 audit A1); fitted to the GameCube model's bounds by eye
      // (GBB, #he5a23fff269e24c9, #h85ccd07d598ab770: 41 remake units, k 3.8 against the GameCube's 174: her head as wide as the GameCube's)
      "c_gonbaba",   // Hooktail
      "c_gonbaba_b", // Gloomtail
      "c_gonbaba_z", // Bonetail
  };
  // Play as Luigi, Peach and Bowser too ("shared scale": each the same size as the remake's own model
  // beside Mario, front and back, never a second size of the same character)
  static const char* const kPlayAsShared[] = {"c_peach_pc", "c_peach_r_pc", "c_koopa_pc", "c_koopa_r_pc", "c_luigi_pc"};
  if (!off && (c.flags & kPaper) != 0) {
    for (const char* pa : kPlayAsShared) {
      if (std::strcmp(c.gc, pa) == 0) {
        return true;
      }
    }
  }
  // whole characters whose remake model other rows' tables also draw (field and battle tables, a family's forms): the
  // GameCube file holds the whole character, so it shares the size as well. Their siblings already did (a Paragoomba at
  // 5.00 beside a Goomba at 6.02, a Parabuzzy at 5.00 beside a Buzzy at 3.07, Red/Dark Bones beside Dull Bones at
  // 4.5-6.0, the Elite X-Naut beside X-Nauts at 3.8). The sub-part rows of such models stay fitted: thrown bones,
  // Hooktail's flying card, a Koopa's lone shell, a lit bomb, Smorg's bone body (Cortez's and the Shadow Queen's
  // pieces are one rig: wholeScalePart)
  static const char* const kSharedWhole[] = {
      "c_kuribo",     "c_kuri_kn",                     // Goombas, field and 2D (KUR)
      "c_met",        "c_met_h",                       // Buzzy Beetles, Spike Tops
      "c_karon",      "c_karon_h",  "c_karon_g", "c_karon_g_h", // Dull Bones
      "c_zako_n",     "c_zako_kn",  "c_zako_m",  "c_zako_km",   // X-Nauts
      "c_kanbu",      "c_kanbu_ibt",                   // Lord Crump (PKD)
      "c_kamek_bb",   "c_kamek_be",                    // Kammy on her broom
      "c_gonbaba",                                     // Hooktail (GBB)
      "c_gesso",      "c_gesso4",                      // Blooper (GES)
      "c_gesso2",     "c_gesso3",                      // Blooper's feet (the left's GameCube box is 0.1 tall)
      "c_mb_robo_1a", "c_mb_robo_1b", "c_mb_robo_2a", "c_mb_robo_2b", // Magnus von Grapple 1.0, 2.0 (BTD, BTDS)
      "c_mb_robo_c",                                   // Magnus 1.0's cross mark (mri_01; never drawn: kCarried)
      "c_q_kage",     "c_q_kage_m",                    // the Shadow Queen (KAG)
      "c_b_hand",     "c_s_hand",                      // her hands
      "c_n_moa_a",    "c_n_moa_b",  "c_moa_a",   "c_moa_b",     // Smorg's Moamoas (MOA, MOAB)
      "c_bteresa",    "c_bteresa2",                    // the Boo clerk, JP and US models (TRSC)
      // Cortez's first two forms (#h269f609bf01632d2, 42 remake units: 210 at 5.00 against form 1's 215 on the GameCube)
      "c_korutesu1",  "c_korutesu2",
  };
  bool shared = sharedModel(tableHome(c));
  if (shared) {
    for (const char* w : kSharedWhole) {
      if (std::strcmp(c.gc, w) == 0) {
        shared = false;
        break;
      }
    }
    if (wholeScalePart(c)) {
      shared = false;
    }
  }
  if (off || (c.flags & kPaper) == 0 || (c.flags & kLit) != 0 || c.also != nullptr || c.sizeOf != nullptr ||
      c.gcHeight > 0.0f || shared) {
    return false;
  }
  const char* cm = rtNameOf(c.model);
  const size_t n = std::strlen(cm), g = std::strlen(c.gc);
  if ((n > 4 && std::strcmp(cm + n - 4, "_Dot") == 0) || (g > 3 && std::strcmp(c.gc + g - 3, "_pc") == 0)) {
    return false;
  }
  for (const char* own : kOwnFit) {
    if (std::strcmp(c.gc, own) == 0) {
      return false;
    }
  }
  return true;
}

// remake units to GameCube ones for a row: its GameCube height over the size model's, times the fit
float rowScale(const CharRow& c, Model& m, float gcH) {
  if ((c.flags & kLit) && !(c.flags & kFitHeight)) {
    // objects: mobjdrv's own 10x comes in as the draw's scale, and the GameCube MOBJ_* models and the remake's
    // mobjs share units (the ? block is 2.5 tall on both); their own bounds hold far-off helper bones
    return c.fit;
  }
  if (uniformSize(c) && envGet("TTYD_REMAKE_MODEL_FIT") == nullptr) {
    return 5.0f;
  }
  Model* sz = &m;
  if (c.sizeOf != nullptr) {
    const CharRow* so = charRow(c.sizeOf);
    if (Model* o = so != nullptr ? rowModel(*so, false) : nullptr) {
      sz = o;
    }
  }
  const float h = std::fmax(sz->maxY - std::fmin(sz->minY, 0.0f), 0.01f);
  float fit = c.fit;
  if (const char* e = envGet("TTYD_REMAKE_MODEL_FIT"); e != nullptr && (c.flags & kPaper)) {
    fit = float(std::atof(e));
  }
  return fit * (c.gcHeight > 0.0f ? c.gcHeight : gcH) / h;
}

bool sCapture = false; // portRemake3dCharCapture's draw is under way
int sCaptureSide = -1; // the paper form it is for shows it as taken (0) or mirrored (1); -1 not known yet
void lookFog();             // (with the rooms, below)
extern bool sInBattleStage; // (remake_3d_stage.inc)
extern std::string sTheatreName; // (remake_3d_stage.inc)

// the GameCube drawn with the remake look on ("are we rendering both the GC and remake assets?"):
// one line per room, kind, name and reason, "gcdraw <room> <kind> <name>: <reason>", read by remake_gates.py into
// REMAKE_COVERAGE.md's GameCube inventory. Kinds: room (no remake room: all of it), part (a map part), stage (a
// battle stage object), char (a character or object model), prop (a GameCube part over a remake model)
void gcDrawLog(const char* kind, const std::string& name, const std::string& reason) {
  static std::set<std::string> said;
  const std::string room = sInBattleStage ? "battle:" + sTheatreName : sRoomName.empty() ? "-" : sRoomName;
  if (said.size() < 50000 && said.insert(room + "|" + kind + "|" + name + "|" + reason).second) {
    RLOG("gcdraw %s %s %s: %s", room.c_str(), kind, name.c_str(), reason.c_str());
  }
}
// ------------------------------------------------------------------------- the retarget (prototype) ---
// the retarget (remake_retarget.h, on unless $TTYD_REMAKE_RETARGET=0): one of our own motions the map names (Play
// as Luigi's hammer, spin jump, battle guard) drawn on the remake model from the GameCube pose the game's side hands
// over just before the draw (portRemake3dRetargetPose), posed in memory each draw; with the map's held model (the
// remake's hammer)
rtgt::GcPose sRtPose;
std::string sRtFile; // the GameCube file the pose is of
// the GameCube group the last char draw keeps over its retargeted remake model (portRemake3dRetargetKeepPart)
const char* sRtKeep = nullptr;
// where that draw's remake hand holding it is, in the world (portRemake3dRetargetKeepAt)
float sRtKeepAt[3];
bool sRtKeepAtOk = false;

// the retarget move for this draw, or nullptr (the usual way)
void lookDraw(Model& m, const Pose& p, const std::vector<std::array<float, 12>>& world, Mtx place, const DrawOpts& o,
              Mtx view); // (drawModel with a fighter's looks on it: remake_3d_unitlook.inc)

const rtgt::MoveRow* retargetMove(const CharRow& c, Model& m, const char* file, const char* gcName,
                                  const rtgt::CharMap** map) {
  if (!rtgt::on() || sRtPose.n <= 0 || sRtFile != file) {
    return nullptr;
  }
  const rtgt::CharMap* rt = rtgt::charFor(file);
  if (rt == nullptr) {
    return nullptr;
  }
  *map = rt;
  const bool battle = (c.flags & kBattle) != 0 || sInBattle;
  const rtgt::MoveRow* mv = rtgt::moveFor(*rt, gcName, battle);
  if (mv == nullptr) {
    // a name the map lists for the other context only (a field move played in a battle, versus or a mode), here
    // with no remake clip: rowCovered counted it covered (field or battle), so it's posed rather than flipped to the
    // GameCube model mid-session. A name with a clip of its own here keeps it (Peach's field M_J_1D, M_Z_10/11)
    const char* how = "";
    pickAnimFor(m, c, gcName, battle, &how);
    if (std::strcmp(how, "kind") == 0) {
      mv = rtgt::moveFor(*rt, gcName, !battle);
    }
  }
  return mv;
}

rtgt::M34 m34(const std::array<float, 12>& a) {
  rtgt::M34 r;
  std::memcpy(r.m, a.data(), sizeof r.m);
  return r;
}

bool retargetDraw(const CharRow& c, Model& m, const rtgt::CharMap& rt, const rtgt::MoveRow& mv, const char* file,
                  const char* gcName, float (*matrix)[4], float (*view)[4], float gcH, float rotY, float scale,
                  const unsigned char* tint, bool draw = true) {
  const auto t0 = std::chrono::steady_clock::now();
  if (!(gcH > 0.5f && gcH < 5000.0f)) {
    gcH = 32.0f;
  }
  // the base clip's frame 0: the bones and drawings the map leaves alone ($TTYD_REMAKE_RETARGET_BASE: one for every
  // move, for tests)
  const char* baseName = envGet("TTYD_REMAKE_RETARGET_BASE");
  const Anim* base = animNamed(m, baseName != nullptr && *baseName ? baseName : mv.base);
  if (base == nullptr) {
    base = animNamed(m, "N_WaitA1");
  }
  Pose p, rp;
  std::vector<std::array<float, 12>> world, restWorld;
  poseEval(m, nullptr, 0.0f, rp, restWorld);
  poseEval(m, base, 0.0f, p, world);
  ponytailPose(m, p);
  const size_t nb = m.bones.size();
  std::vector<std::string> names(nb);
  std::vector<int> parent(nb);
  std::vector<rtgt::M34> local(nb), rest(nb), out;
  for (size_t i = 0; i < nb; i++) {
    names[i] = m.bones[i].name;
    parent[i] = m.bones[i].parent;
    const auto& l = p.local[i];
    const float s[3] = {l[0], l[1], l[2]}, r[3] = {l[3], l[4], l[5]}, t[3] = {l[7], l[8], l[9]};
    Mtx lm;
    eulerMtx(s, r, t, lm);
    std::memcpy(local[i].m, lm, sizeof(Mtx));
    rest[i] = m34(restWorld[i]);
  }
  const float k = rowScale(c, m, gcH);
  if (!rtgt::solve(rt, sRtPose, k, names, parent, local, rest, out)) {
    return false;
  }
  for (size_t i = 0; i < nb; i++) {
    std::memcpy(world[i].data(), out[i].m, sizeof(Mtx));
  }
  for (const auto& d : rtgt::drawings(rt, sRtPose)) {
    for (size_t mi = 0; mi < m.mats.size(); mi++) {
      if (m.mats[mi].name == d.first) {
        p.texName.resize(m.mats.size());
        p.texName[mi] = d.second;
      }
    }
  }
  static std::string lastLogged;
  if (lastLogged != std::string(file) + gcName) {
    lastLogged = std::string(file) + gcName;
    RLOG("retarget %s %s -> %s (base %s)", file, gcName, m.file.c_str(), base != nullptr ? base->name.c_str() : "-");
  }
  // the animation audit ($TTYD_REMAKE_RETARGET_PARTS=1): once per move, the GameCube groups it shows (with their
  // drawing) that the map carries to no remake bone or drawing: a part that moves or swaps on the GameCube and sits
  // still on the remake (Peach's raised arm and puffed skirt in her battle jump, r65)
  static const bool partsLog = envOn("TTYD_REMAKE_RETARGET_PARTS");
  if (partsLog) {
    static std::unordered_map<std::string, bool> said;
    if (!said[std::string(file) + gcName]) {
      said[std::string(file) + gcName] = true;
      std::string un, mapped;
      for (int g = 0; g < sRtPose.n; g++) {
        if (!rtgt::gcShown(sRtPose, g) || sRtPose.names[g] == nullptr || sRtPose.tex == nullptr ||
            sRtPose.tex[g] < 0) {
          continue;
        }
        bool part = false, draw = false;
        for (size_t i = 0; i < rt.nParts; i++) {
          part = part || std::strcmp(rt.parts[i].gc, sRtPose.names[g]) == 0;
        }
        for (size_t i = 0; i < rt.nDraws; i++) {
          draw = draw || (std::strcmp(rt.draws[i].gc, sRtPose.names[g]) == 0 && rt.draws[i].gcTex == sRtPose.tex[g]);
        }
        (part ? mapped : un) += std::string(" ") + sRtPose.names[g] + ":" + std::to_string(sRtPose.tex[g]) +
                                (part && !draw ? "(no drawing row)" : "");
      }
      RLOG("retarget parts %s %s: unmapped%s; mapped%s", file, gcName, un.empty() ? " -" : un.c_str(),
           mapped.empty() ? " -" : mapped.c_str());
    }
  }
  // placed as the usual draw places it
  Mtx place, t;
  PSMTXCopy(matrix, place);
  PSMTXRotRad(t, 'y', rotY * 3.14159265f / 180.0f);
  PSMTXConcat(place, t, place);
  PSMTXScale(t, scale * k, scale * k, scale * k);
  PSMTXConcat(place, t, place);
  if (const float lift = rowLift(c, m); lift != 0.0f) {
    PSMTXTrans(t, 0.0f, lift, 0.0f);
    PSMTXConcat(place, t, place);
  }
  // the hand that holds a kept GameCube part (the hammer, Peach's parasol), in the world: the game's side draws the
  // part at its depth (remake_3d_pc.c keepPartDraw), in every pass, so this is worked out in the passes the model
  // isn't drawn in too
  sRtKeepAtOk = false;
  if ((mv.flags & rtgt::kHammer) && rt.attach != nullptr && rt.attach->model == nullptr && rt.attach->hand != nullptr) {
    for (size_t i = 0; i < nb; i++) {
      if (rtNameEq(rt.attach->hand, names[i].c_str())) {
        Vec hl = {out[i].m[0][3], out[i].m[1][3], out[i].m[2][3]}, hw;
        PSMTXMultVec(place, &hl, &hw);
        sRtKeepAt[0] = hw.x;
        sRtKeepAt[1] = hw.y;
        sRtKeepAt[2] = hw.z;
        sRtKeepAtOk = true;
        break;
      }
    }
  }
  if (!draw) {
    return true;
  }
  DrawOpts o;
  o.paper = (c.flags & kPaper) != 0;
  o.character = !envOn("TTYD_REMAKE_CHARSHADOW");
  o.capture = sCapture; // (a paper form's picture: drawn as in the room, Peach's leap on the plane came out pale)
  if (tint != nullptr) {
    o.tint = GXColor{tint[0], tint[1], tint[2], tint[3]};
  }
  lookDraw(m, p, world, place, o, view);
  // the held model (the hammer), while its GameCube part shows
  if ((mv.flags & rtgt::kHammer) && rt.attach != nullptr && rt.attach->model != nullptr) {
    const std::string set = std::string(rt.attach->model) + ".M";
    Model* h = modelFor(rt.attach->model, set.c_str(), false);
    size_t hb = nb;
    for (size_t i = 0; i < nb; i++) {
      if (rtNameEq(rt.attach->hand, names[i].c_str())) {
        hb = i;
      }
    }
    rtgt::M34 hw;
    const float height = std::fmax(m.maxY - std::fmin(m.minY, 0.0f), 0.01f);
    if (h != nullptr && hb < nb &&
        rtgt::attachWorld(rt, sRtPose, k, out[hb], rest[hb], height, h->bbMin, h->bbMax, hw)) {
      Pose hp;
      std::vector<std::array<float, 12>> hWorld;
      poseEval(*h, nullptr, 0.0f, hp, hWorld);
      const std::string tex = rtgt::attachDrawing(*rt.attach, sRtPose, gcName);
      if (!tex.empty()) {
        hp.texName.assign(h->mats.size(), tex);
      }
      Mtx hm, hplace;
      std::memcpy(hm, hw.m, sizeof(Mtx));
      PSMTXConcat(place, hm, hplace);
      lookDraw(*h, hp, hWorld, hplace, o, view);
    }
  }
  sModelAcc += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
  return true;
}

} // namespace

#include "remake_3d_charmove.inc" // (how they turn and move)
#include "remake_3d_sideclips.inc" // (Luigi's L: a sheet's clips for its other side)
#include "remake_3d_skin.inc" // (a skinned shape posed)
#include "remake_3d_unitlook.inc" // (a fighter's status looks)

extern "C" {

void portRemake3dSetBattle(int battle) {
  if (battle == 0 && sInBattle) {
    lookForget(); // (the fight's grey pictures go with it)
  }
  sInBattle = battle != 0;
  if (sInBattle) {
    sToRemakeOk = false; // the field room's probes don't light a battle
  }
}

void portRemake3dSetRetargetCovers(int (*covers)(const char* file, const char* anim)) { sRetargetCovers = covers; }

void portRemake3dHoldModels(int on) {
  if ((on != 0) != sHold) {
    sHold = on != 0;
    sHeld.clear();
  }
}

int portRemake3dRetargetWants(const char* file) { return rtgt::on() && rtgt::charFor(file) != nullptr ? 1 : 0; }

const char* portRemake3dRetargetKeepPart(void) { return sRtKeep; }

int portRemake3dRetargetKeepAt(float out[3]) {
  if (sRtKeep == nullptr || !sRtKeepAtOk) {
    return 0;
  }
  out[0] = sRtKeepAt[0];
  out[1] = sRtKeepAt[1];
  out[2] = sRtKeepAt[2];
  return 1;
}

void portRemake3dRetargetPose(const char* file, int n, const char* const* names, const float (*now)[3][4],
                              const float (*rest)[3][4], const int* tex) {
  if (n <= 0 || file == nullptr) {
    sRtPose = rtgt::GcPose();
    sRtFile.clear();
    return;
  }
  sRtPose.n = n;
  sRtPose.names = names;
  sRtPose.now = now;
  sRtPose.rest = rest;
  sRtPose.tex = tex;
  sRtFile = file;
}

int portRemakeRetargetCovers(const char* file, const char* anim) {
  if (!rtgt::on()) {
    return 0;
  }
  const rtgt::CharMap* rt = rtgt::charFor(file);
  return rt != nullptr && (rtgt::moveFor(*rt, anim, false) != nullptr || rtgt::moveFor(*rt, anim, true) != nullptr)
             ? 1
             : 0;
}

int portRemakeModelsOn(void) { return modelsOn() ? 1 : 0; }
int portRemakeMapsOn(void) { return mapsOn() ? 1 : 0; }

// the PM64 sprites' light in the remake look (pm64_partner_pc.c, pm64_enemy_pc.c): charColorAt at worldPos (the
// character's middle); 0 none (no remake room or stage drawn, no probes): the GameCube light stays
int portRemake3dRoomActive(void);
int portRemakeCharLight(const float worldPos[3], unsigned char rgbOut[3]) {
  // (lighting #9: no "no probes" gate of its own. charColorAt decides for both, so a PM64 sprite and a remake model
  // side by side take the same light: in a battle stage, which never has probes, the sprites took the GameCube's
  // light when the field room before it had none and the stage's when it had some, while the remake models always
  // took the stage's)
  if (worldPos == nullptr || rgbOut == nullptr || !portRemake3dRoomActive()) {
    return 0;
  }
  const Vec at = {worldPos[0], worldPos[1], worldPos[2]};
  GXColor c;
  if (!charColorAt(at, c)) {
    return 0;
  }
  rgbOut[0] = c.r;
  rgbOut[1] = c.g;
  rgbOut[2] = c.b;
  return 1;
}
int portRemakeMapsChosen(void) { return mapsChosen() && !root().empty() ? 1 : 0; } // (no folder: nothing to load)
int portRemakeLookParts(void) {
  if (root().empty()) {
    return 0;
  }
  return (modelsChosen() ? 1 : 0) | (mapsChosen() ? 2 : 0);
}

// ---------------------------------------------------------------------------- field items (packet F4) ---
// remake_items_pc.c's half: the size of an item row's model as it is seen, and the picture for the common item model's
// card. A field item's model is sized by what shows of it, as the GameCube picture's is (the drawn texels, not the
// frame): the heart and flower items are paper cards (the item program) whose picture has margins,
// and sizing their whole card (or the coin) to the GameCube icon's whole frame drew them about twice the size.

const char* portRemake3dRowModel(const char* row) {
  const CharRow* c = row != nullptr ? charRow(row) : nullptr;
  return c != nullptr ? rtNameOf(c->model) : nullptr;
}

void portRemake3dItemAlbedo(const void* texObj) { sItemAlbedo = static_cast<const GXTexObj*>(texObj); }
void portRemake3dItemPicture(const PortTexInfo* tex) { sItemPicture = tex; }

int portRemake3dItemBox(const char* row, float* full, float* lo, float* hi) {
  struct Box {
    float full = 0, lo = 1e30f, hi = -1e30f;
    bool ok = false;
  };
  static std::unordered_map<std::string, Box> cache;
  if (row == nullptr) {
    return 0;
  }
  auto it = cache.find(row);
  if (it == cache.end()) {
    const CharRow* c = charRow(row);
    Model* m = c != nullptr ? rowModel(*c, false) : nullptr;
    if (m == nullptr) {
      return 0; // (not cached: the folder may come later)
    }
    Box b;
    b.full = std::fmax(m->maxY - std::fmin(m->minY, 0.0f), 0.01f); // (rowScale's height)
    // its pose as drawn ("C1" through the row's aliases: a bomb item's Broken card hidden), its first frame
    const char* how = "";
    const Anim* a = pickAnim(*m, *c, "C1", &how);
    Pose p;
    std::vector<std::array<float, 12>> world;
    poseEval(*m, a, 0.0f, p, world);
    visInherit(*m, p); // (as portRemake3dCharDraw draws the row)
    // a paper card's picture: the first and last rows (0..1 from the top) with a texel at the alpha test
    auto opaqueRows = [&](const std::string& name, int ref, float& top, float& bottom) {
      for (const auto& bx : m->bntx) {
        for (const auto& bt : bx.textures) {
          if (bt.name != name) {
            continue;
          }
          hd::Image im;
          std::string err;
          if (!rtex::decodeTexture(bx, bt, im, err) || im.w <= 0 || im.h <= 0) {
            return false;
          }
          int first = -1, last = -1;
          for (int y = 0; y < im.h; y++) {
            for (int x = 0; x < im.w; x++) {
              if (im.at(x, y)[3] >= ref) {
                first = first < 0 ? y : first;
                last = y;
                break;
              }
            }
          }
          if (first < 0) {
            return false;
          }
          top = float(first) / float(im.h);
          bottom = float(last + 1) / float(im.h);
          return true;
        }
      }
      return false;
    };
    for (const Shape& s : m->shapes) {
      const Material& mt = m->mats[size_t(s.mat)];
      if (s.idx.empty() || mt.helper || mt.noDraw || mt.cls.kind != rmc::Kind::Surface ||
          size_t(s.bone) >= world.size() || !p.vis[size_t(s.bone)]) {
        continue; // (the shadow caster material, stand-ins, decals, hidden parts)
      }
      const auto& w = world[size_t(s.bone)];
      const size_t nv = s.pos.size() / 3;
      auto vy = [&](size_t v) {
        const float* q = &s.pos[v * 3];
        return s.skin >= 2 ? q[1] : w[4] * q[0] + w[5] * q[1] + w[6] * q[2] + w[7];
      };
      float slo = 1e30f, shi = -1e30f;
      for (size_t v = 0; v < nv; v++) {
        slo = std::fmin(slo, vy(v));
        shi = std::fmax(shi, vy(v));
      }
      float top = 0, bottom = 1;
      if (rtNameEq("#h37ece27eac0612c8/#h1ca6a21bed950a6f", mt.cls.program.c_str()) && !mt.tex.empty() && s.uv.size() >= nv * 2 && nv > 0 &&
          mt.tex[size_t(mt.texA0)].find("Dummy") == std::string::npos &&
          opaqueRows(mt.tex[size_t(mt.texA0)], mt.cls.alphaTest ? mt.cls.alphaRef : 128, top, bottom)) {
        // the card's height runs along its v: the vertex at its least v and the one at its most
        size_t v0 = 0, v1 = 0;
        for (size_t v = 1; v < nv; v++) {
          v0 = s.uv[v * 2 + 1] < s.uv[v0 * 2 + 1] ? v : v0;
          v1 = s.uv[v * 2 + 1] > s.uv[v1 * 2 + 1] ? v : v1;
        }
        const float va = s.uv[v0 * 2 + 1], vb = s.uv[v1 * 2 + 1];
        if (vb - va > 1e-4f) {
          auto at = [&](float v) { return vy(v0) + (v - va) / (vb - va) * (vy(v1) - vy(v0)); };
          // (a texel row's place in the picture is its v, 0 at the top)
          const float y0 = at(std::clamp(top, va, vb)), y1 = at(std::clamp(bottom, va, vb));
          slo = std::fmin(y0, y1);
          shi = std::fmax(y0, y1);
        }
      }
      b.lo = std::fmin(b.lo, slo);
      b.hi = std::fmax(b.hi, shi);
      b.ok = true;
    }
    RLOG("item %s -> %s: drawn %.2f..%.2f of its %.2f (%s)", row, RK(m->file), double(b.lo), double(b.hi),
         double(b.full), b.ok ? "sized by what shows" : "nothing drawn");
    it = cache.emplace(row, b).first;
  }
  if (!it->second.ok || it->second.hi - it->second.lo < 1e-3f) {
    return 0;
  }
  *full = it->second.full;
  *lo = it->second.lo;
  *hi = it->second.hi;
  return 1;
}

int portRemake3dSameClip(const char* file, const char* a, const char* b) {
  const CharRow* c = file != nullptr && a != nullptr && b != nullptr ? charRow(file) : nullptr;
  Model* m = c != nullptr && (c->flags & kPaper) != 0 ? rowModel(*c, false) : nullptr;
  if (m == nullptr) {
    return 0;
  }
  const char* howA = "";
  const char* howB = "";
  const Anim* pa = pickAnimFor(*m, *c, a, true, &howA);
  const Anim* pb = pickAnimFor(*m, *c, b, true, &howB);
  return pa != nullptr && pa == pb && std::strcmp(howA, "kind") != 0 && std::strcmp(howB, "kind") != 0;
}

// the row drawn now is one Remake characters' Custom keeps (remake_look.h): a map object's went by Objects (charRow)
bool lookPartOn(const CharRow& c) {
  const std::string_view model = c.model;
  int part = portRemakeDrawingEnemy() ? PORT_RM_ENEMIES : PORT_RM_PEOPLE;
  if (model.rfind("mobj/", 0) == 0) {
    if (model.rfind("mobj/battle/", 0) != 0) {
      return true;
    }
    part = PORT_RM_ITEMS;
  }
  if (portRemakeLookPart(part) != 0) {
    return true;
  }
  static std::unordered_map<std::string, bool> said; // (once a model and part: the tests' proof)
  const char* what = part == PORT_RM_ENEMIES ? "Enemies" : part == PORT_RM_ITEMS ? "Items" : "Characters";
  bool& done = said[std::string(c.model) + "|" + what];
  if (!done) {
    done = true;
    RLOG("%s: the GameCube's (Remake characters: %s off)", c.model, what);
  }
  return false;
}

/* $TTYD_REMAKE_SIZE_DUMP=1 (tests, tools/port/remake_size_check.py): once, every character row's remake model loaded
 * and one "[remake3d] rowsize" line each: its k at a GameCube height of 1 (a fitted row's k grows with the GameCube
 * height; a shared or set-height one's is final) and the remake model's height, so the check can put each row's
 * drawn height beside its GameCube model's bounds (read from the disc). $TTYD_REMAKE_SIZE_BONES=<file>,<file> (the
 * remake model files, "#h269f609bf01632d2"): those models' bones and shapes too, "[remake3d] rowbone" / "rowshape" lines */
void rowSizeDump() {
  static bool done = false;
  if (done || !envOn("TTYD_REMAKE_SIZE_DUMP")) {
    return;
  }
  done = true;
  const char* bonesOf = envGet("TTYD_REMAKE_SIZE_BONES");
  std::set<std::string> boned;
  int n = 0;
  for (const CharRow& c : kRemakeChars) {
    if ((c.flags & kPaper) == 0 || (c.flags & kLit) != 0) {
      continue;
    }
    Model* m = rowModel(c, false);
    if (m == nullptr) {
      RLOG("rowsize %s %s: no model", c.gc, c.model);
      continue;
    }
    const float h = std::fmax(m->maxY - std::fmin(m->minY, 0.0f), 0.01f);
    const bool fixed = uniformSize(c) || c.gcHeight > 0.0f;
    RLOG("rowsize %s %s: %s k1 %.5f h %.3f", c.gc, modelFileOf(c).c_str(), fixed ? "final" : "pergc",
         rowScale(c, *m, 1.0f), h);
    n++;
    const std::string mf = modelFileOf(c);
    if (bonesOf != nullptr && nameInList(mf.c_str(), bonesOf) && boned.insert(mf).second) {
      for (size_t i = 0; i < m->bones.size(); i++) {
        RLOG("rowbone %s %zu %s parent %d %s", mf.c_str(), i, m->bones[i].name.c_str(), m->bones[i].parent,
             m->bones[i].visible ? "shown" : "hidden");
      }
      for (const Shape& s : m->shapes) {
        RLOG("rowshape %s %s bone %s skin %d mat %s lo %.1f %.1f %.1f hi %.1f %.1f %.1f", mf.c_str(), s.name.c_str(),
             size_t(s.bone) < m->bones.size() ? m->bones[size_t(s.bone)].name.c_str() : "-", s.skin,
             m->mats[size_t(s.mat)].name.c_str(), s.lo[0], s.lo[1], s.lo[2], s.hi[0], s.hi[1], s.hi[2]);
      }
      for (const Anim& a : m->anims) {
        RLOG("rowanim %s %s frames %.0f vis %zu", mf.c_str(), a.name.c_str(), a.frames, a.visCurves.size());
      }
    }
  }
  RLOG("rowsize done: %d rows", n);
}

extern "C" float portRemake3dFeetOffset(float x, float y, float z); // (remake_autofit.inc)

#include "remake_queen.inc"

int portRemake3dCharDraw(const char* file, const char* gcName, float frame, float (*matrix)[4], float (*view)[4],
                         float gcH, float rotY, float scale, const unsigned char* tint) {
  sRtKeep = nullptr;
  sRtKeepAtOk = false;
  const CharRow* c = charRow(file, gcName);
  // Remake characters' Custom (remake_look.cpp): a character's or an enemy's draw (the field and battle draws say
  // which: portRemakeDrawingEnemy), the battle items' objects by Items; map objects went by Objects above (charRow)
  if (c != nullptr && !lookPartOn(*c)) {
    return 0;
  }
  if (c == nullptr) {
    if (envOn("TTYD_REMAKE_MODEL_LOG")) {
      static std::unordered_map<std::string, bool> seen;
      if (!seen[file]) {
        seen[file] = true;
        RLOG("no remake model for GameCube model %s (%s; height %.1f)", file, gcName, gcH);
      }
    }
    if (view != nullptr) {
      gcDrawLog("char", file, "no remake row");
    }
    return 0;
  }
  // a GameCube piece drawn as a model of its own that the remake's model carries itself: answered drawn, nothing
  // drawn. Magnus von Grapple's chest frame (the X, 2.0's "2"; the battle's part 3 "waku" and the field's frame NPCs,
  // L_1 / MGN_L_1 kept at the body's locator17 by the game; mri_01's cross mark c_mb_robo_c, any animation, drawn at
  // locator23): the remake's BTD / BTDS have it on the chest box, and the remake clip drawn a second time stood a lone
  // X on the stage floor (11-27 audit B1), the cross mark a whole second robot. $TTYD_REMAKE_CARRIED=0: drawn.
  // (Rows listed here keep their table: a size check, the anim gates still see them)
  static const bool carriedOn = !envOff("TTYD_REMAKE_CARRIED");
  static const char* const kCarried[][2] = {{"c_mb_robo_1a", "L_1"}, {"c_mb_robo_1b", "MGN_L_1"},
                                            {"c_mb_robo_2a", "L_1"}, {"c_mb_robo_2b", "MGN_L_1"},
                                            {"c_mb_robo_c", "*"},
                                            // the Shadow Queen's head and hair, only with $TTYD_REMAKE_QUEENPARTS=0
                                            // (remake_queen.inc)
                                            {"c_q_kage_f", "*"}, {"c_q_kage_h", "*"}};
  const queen::Part queenPart = queen::partOf(c->gc);
  for (const auto& cp : kCarried) {
    if (queenPart == queen::kNone && carriedOn && std::strcmp(c->gc, cp[0]) == 0 &&
        (cp[1][0] == '*' || std::strcmp(gcName, cp[1]) == 0)) {
      return 1;
    }
  }
  // Remake characters swaps characters alone, never a projectile or a prop (only the character
  // models are swapped, not projectiles and effects): the GameCube's draws. Two kinds: a part thrown apart from its unit
  // (battle_disp.c: no main part, untargetable, placed in the world; it plays its thrower's file, so the remake drew
  // the thrower's whole model where its hammer, magic or bone flew: Hammer, Fire and Boomerang Bros, Magikoopas, Dry
  // Bones, Piders, Yux rings, X-Naut PhDs' potions, Dark Craws, a Pokey's thrown segment, Mario's thrown hammer, the
  // PM64 enemies' hosts' thrown parts), but a Chain Chomp's chain links (its body) and the Shadow Queen's head and hair;
  // and the files that only ever hold a projectile or a prop: Yoshi's eggs, Bobbery's bombs, Koops's Shell Shield shell, the thrown bones, Cortez's
  // weapons and falling bones. $TTYD_REMAKE_PROPS=1: drawn as before (A/B)
  static const bool propsOn = envOn("TTYD_REMAKE_PROPS");
  if (!propsOn) {
    static const char* const kPropFiles[] = {"c_tamago",     "c_bakudan",    "c_koura",      "c_nagehone",
                                             "c_nagehone_b", "c_nagehone_g", "c_nagehone_r", "c_buki1",
                                             "c_buki2",      "c_buki3",      "c_buki4",      "c_otitabuki"};
    const char* why = nullptr;
    for (const char* p : kPropFiles) {
      if (std::strcmp(c->gc, p) == 0) {
        why = "a projectile's or prop's file";
      }
    }
    if (why == nullptr && queenPart == queen::kNone && portRemakeDrawingThrown() &&
        std::strcmp(c->gc, "c_wanwan") != 0 && std::strcmp(c->gc, "c_wanwan_a") != 0) {
      why = "a part thrown apart from its unit";
    }
    if (why != nullptr) {
      static std::set<std::string> said;
      if (said.size() < 512 && said.insert(std::string(file) + "|" + gcName).second) {
        RLOG("not a character: %s %s (%s): the GameCube's", file, gcName, why);
      }
      if (view != nullptr) {
        gcDrawLog("char", std::string(file) + " " + gcName, std::string("not a character (") + why + ")");
      }
      return 0;
    }
  }
  // a remake model that is only a skeleton the remake hangs other models on, drawn here as nothing: the GameCube's.
  // Smorg (c_g_moamoa, _b: #hfd34289554cbbe0b, 66 bones and one 0.1-unit helper shape; the remake places a Moamoa on each bone)
  // stood invisible on the battle stage (11-27). $TTYD_REMAKE_RIGONLY=1: drawn anyway (tests)
  static const bool rigOnly = envOn("TTYD_REMAKE_RIGONLY");
  if (!rigOnly && (std::strcmp(c->gc, "c_g_moamoa") == 0 || std::strcmp(c->gc, "c_g_moamoa_b") == 0)) {
    if (view != nullptr) {
      gcDrawLog("char", file, "remake model is a bare skeleton (its models placed on it are not drawn here)");
    }
    return 0;
  }
  // objects (O1's fits and state aliases); $TTYD_REMAKE_NOOBJECTS=1 leaves them the GameCube's, for tests
  static const bool objects = !envOn("TTYD_REMAKE_NOOBJECTS");
  if ((c->flags & kLit) && !objects) {
    return 0;
  }
  if (std::strncmp(c->gc, "a_mario", 7) == 0) {
    marioPickDump();
  }
  rowSizeDump();
  // a Play-as pick: the remake model only if it has every one of Mario's animations, else GameCube all session
  // ($TTYD_REMAKE_STANDINS=1 draws the remake with its stand-ins anyway, for checking them)
  static const bool keepStandIns = envOn("TTYD_REMAKE_STANDINS");
  if ((c->flags & kPaper) && c->also != nullptr && !keepStandIns && !rowCovered(*c)) {
    if (view != nullptr) {
      gcDrawLog("char", file, "play-as pick lacks remake animations (GameCube all session)");
    }
    return 0;
  }
  // the model's own sets, then the row's; the size model's is loaded by rowScale
  // (whose sides the turn works out: the front first, its clip picked on it, then the back's of the same name, below)
  const bool sided = sMove != nullptr && sMove->back >= 0;
  Model* m = sided ? rowModelAt(*c, nullptr) : rowModel(*c, backAnim(gcName));
  if (m == nullptr) {
    if (view != nullptr) {
      gcDrawLog("char", file, std::string("remake model file missing (") + c->model + ")");
    }
    return 0;
  }
  if ((c->flags & kLit) && envOn("TTYD_REMAKE_NOSKIN")) {
    // (tests, skinning off: a skinned object, the ? and brick blocks' folded sheet or the springs, is the GameCube's)
    for (const Shape& s : m->shapes) {
      if (s.skin > 0 && !m->mats[size_t(s.mat)].helper) {
        return 0;
      }
    }
  }
  // Wardrobe colours (portRemake3dCharTint): the remake's model always wears them, retargeted moves too
  // (remake_tint.cpp: a slot with no rule for this model takes the generic one, logged); never the GameCube body
  // for a colour. $TTYD_REMAKE_TINT=0 (a debug switch): the remake's own colours
  std::string tintKey;
  if (sTintGiven && rtint::covers(c->model, sTintColours)) {
    tintKey = rtint::key(c->model, sTintColours);
    // (whose colours they are now, by the first slot: "own", or "player N's" while another player plays that
    // character here in co-op: tests tell this player's colours on a character another player holds from the
    // same colours once the seat is free again)
    const int whose = tintKey.empty() ? 0 : portCosmeticsSlotPlayer(std::atoi(tintKey.c_str()));
    const std::string tag = whose > 0 ? "(player " + std::to_string(whose) + "'s)" : std::string("(own)");
    // logged each time a model's colours change: a set of colours is logged again once it hasn't been drawn on that
    // model for half a second (a colour that went wrong and came back, the guest's Goombella in the host's pink for
    // a shared battle's first frames, was never logged a second time when each set was logged once); two of a model
    // drawn every frame in different colours (two Marios) stay one line each
    static std::map<std::string, std::chrono::steady_clock::time_point> seen;
    if (!tintKey.empty()) {
      const auto now = std::chrono::steady_clock::now();
      const std::string k = std::string(c->model) + "|" + tintKey + tag;
      const auto it = seen.find(k);
      if (it == seen.end() || now - it->second > std::chrono::milliseconds(500)) {
        RLOG("tint: %s wears %s %s", c->model, tintKey.c_str(), tag.c_str());
      }
      if (seen.size() >= 1024) {
        seen.clear(); // (a long session's many colours: forget, at worst one line again each)
      }
      seen[k] = now;
    }
  }
  // a mode host Toad's spots (port/include/port/toad_spots.h): the GameCube's Toad drawn as the remake's (not another
  // model swapped in for it), its colours keyed apart
  const bool toadKeyed =
      tintKey.empty() && sToadHue > PORT_TOAD_SPOTS_NONE + 1.0f && std::strcmp(file, "c_kinopio") == 0;
  if (toadKeyed) {
    char k[48];
    std::snprintf(k, sizeof(k), "toad%+.0f/%.2f", sToadHue, sToadValue);
    tintKey = k;
  }
  if (sPipeTint != 0 && tintKey.empty()) {
    tintKey = "pipe" + std::to_string(sPipeTint);
  }
  // the retarget (on by default; $TTYD_REMAKE_RETARGET=0 off): one of our motions the map plays from the GameCube pose
  {
    const rtgt::CharMap* rt = nullptr;
    if (const rtgt::MoveRow* mv = retargetMove(*c, *m, file, gcName, &rt)) {
      // the GameCube's own part kept over the remake model (the hammer, Peach's parasol: the remake has no hammer
      // of their own), drawn by the game's side after this (portRemake3dRetargetKeepPart)
      const char* keep = (mv->flags & rtgt::kHammer) && rt->attach != nullptr && rt->attach->model == nullptr
                             ? rt->attach->gc
                             : nullptr;
      if (view == nullptr) {
        // (a pass it isn't drawn in; a kept part may be: posed without a draw for where its hand is)
        if (keep != nullptr) {
          retargetDraw(*c, *m, *rt, *mv, file, gcName, matrix, nullptr, gcH, rotY, scale, tint, false);
        }
        sRtKeep = keep;
        return 1;
      }
      sTintKey = tintKey;
      sTintRow = c->model;
      sToadKeyed = toadKeyed;
      const bool drawn = retargetDraw(*c, *m, *rt, *mv, file, gcName, matrix, view, gcH, rotY, scale, tint);
      sTintKey.clear();
      sToadKeyed = false;
      if (drawn && toadKeyed) {
        portToadSpotsDrawn(1);
      }
      if (!drawn) {
        gcDrawLog("char", std::string(file) + " " + gcName, "retarget did not draw (GameCube for this move)");
        return 0;
      }
      if (keep != nullptr) {
        gcDrawLog("prop", std::string(file) + " " + keep, "GameCube part over the remake model (no remake prop)");
      }
      sRtKeep = keep;
      return 1;
    }
  }
  const char* how = "";
  const Anim* a = queen::own(*m, queenPart, pickAnim(*m, *c, gcName, &how));
  // a character move the remake has no animation for (Play as Luigi's hammer): the GameCube model plays it,
  // not a stand-in pose ($TTYD_REMAKE_STANDINS=1 keeps the stand-ins, for checking them)
  // (a move the Luigi retarget draws, unless $TTYD_REMAKE_RETARGET=0, isn't one: the retarget poses the remake model)
  const bool gcMove =
      (c->flags & kPaper) && std::strcmp(how, "kind") == 0 && !keepStandIns && !retargetCovers(c->gc, gcName);
  if (sHold && (c->flags & kPaper)) {
    // in a Bros. Attack or duo move (Mario and his brother): the model it started the attack with, all through it;
    // a remake one plays a move it has no clip for by its kind's stand-in rather than flipping to the GameCube's
    auto held = sHeld.emplace(file, !gcMove);
    if (held.second) {
      RLOG("rowcover hold %s: the %s model through the attack (first %s)", file, held.first->second ? "remake" :
           "GameCube", gcName);
    } else if (held.first->second && gcMove) {
      static std::unordered_map<std::string, bool> said;
      if (!said[std::string(file) + gcName]) {
        said[std::string(file) + gcName] = true;
        RLOG("rowcover hold %s %s: no remake clip, its kind's stand-in (no flip mid-attack)", file, gcName);
      }
    }
    if (!held.first->second) {
      if (view != nullptr) {
        gcDrawLog("char", std::string(file) + " " + gcName, "held GameCube through a Bros. attack (no remake clip)");
      }
      return 0;
    }
  } else if (gcMove) {
    if (view != nullptr) {
      gcDrawLog("char", std::string(file) + " " + gcName, "no remake clip for this move");
    }
    return 0;
  }
  if (view == nullptr) {
    return 1; // (a pass it isn't drawn in)
  }
  Model* const front = m; // (sizes him, both sides alike)
  a = sideClip(*m, a, false);
  if (sided && sMove->back == 1) {
    moveBack(*c, m, a, file);
  }
  const Anim* const action = a; // (one movement whichever side of it shows: a turn neither restarts nor fades it)
  a = sideClip(*m, a, sideShown(*m, sheetMirrored(matrix, rotY, view)));
  if (!sInBattleStage && portRemake3dRoomActive()) {
    lookFog(); // (over the fog remake_3d_pc.c set for this model: the room's, as the room has it)
  }
  const auto t0 = std::chrono::steady_clock::now();
  if (!(gcH > 0.5f && gcH < 5000.0f)) {
    gcH = 32.0f;
  }
  float f = frame;
  // a looping clip by the pose's own clock (portRemake3dCharClock), not by the GameCube's frame: that one wraps at the
  // GameCube loop's length, and a clip of another length (a Goomba's run loops in 20 GameCube frames, the remake's
  // #h7e2726eb49dfb9fd in 16; Luigi's wait in 80, N_WaitA1 in 480) was cut there and begun again mid-step, once a cycle, the feet
  // jumping and sliding back (Discord playtest-reports and support, 0.7.0: "npc buffer when walking", NPCs gliding).
  // Wrapped at its own length it runs through.
  // $TTYD_REMAKE_WALKCLOCK=0: the GameCube's frame (as before). $TTYD_REMAKE_WALK_TRACE=1 (tests): a line a draw of
  // each of the field's characters (a pose: not an item): its GameCube animation and frame, the clip and the frame
  // shown, and where it stands (tools/port/walktrace.py reads them)
  static const bool walkClock = !envOff("TTYD_REMAKE_WALKCLOCK");
  const bool clocked = walkClock && a != nullptr && a->loop && a->frames > 0 && sCharClock >= 0.0f;
  if (clocked) {
    f = sCharClock;
    // and through the same clip begun again on the next draw: the GameCube asking for its animation anew (Mario's
    // back-facing stand, M_S_1 -> M_S_1R, restarts each second: the remake's N_WaitA1, 480 frames, only ever showed
    // its first 60) plays on where it was
    struct Run {
      std::string a; // (by name: his back's clip of the same name is the same action, played on)
      float raw = 0.0f, step = 1.0f, base = 0.0f;
      unsigned at = 0;
    };
    static std::unordered_map<int, Run> runs;
    const int runKey = moveKey();
    if (runKey >= 0 && !sInBattle) {
      if (runs.size() > 4096) {
        runs.clear();
      }
      Run& r = runs[runKey];
      const unsigned now = drawFrame();
      if (r.a == action->name && now - r.at <= 2 && sCharClock + 0.5f < r.raw) {
        r.base = std::fmod(r.base + r.raw + r.step * static_cast<float>(now - r.at) - sCharClock, a->frames);
      } else if (r.a != action->name || now - r.at > 2) {
        r.base = 0.0f;
      } else if (now != r.at) {
        r.step = std::clamp((sCharClock - r.raw) / static_cast<float>(now - r.at), 0.0f, 4.0f);
      }
      r.a = action->name;
      r.raw = sCharClock;
      r.at = now;
      f = sCharClock + r.base;
    }
    static std::set<std::string> told;
    if (told.size() < 4096 && std::fabs(sCharGcLoop - a->frames) > 0.5f &&
        told.insert(std::string(file) + "|" + gcName + "|" + a->name).second) {
      RLOG("walk clock: %s %s -> %s: the GameCube loop %.1f frames, the clip's %.1f: played by the pose's clock", file,
           gcName, a->name.c_str(), sCharGcLoop, a->frames);
    }
  }
  if (queenPart == queen::kBody && a != nullptr && a->loop && a->frames > 0) {
    f = static_cast<float>(rdef::logicTick() % static_cast<uint64_t>(a->frames)); // (the GameCube's holds one pose)
  }
  if (a != nullptr && a->frames > 0) {
    f = a->loop ? std::fmod(f, a->frames) : std::fmin(f, a->frames);
  }
  if (static const bool trace = envOn("TTYD_REMAKE_WALK_TRACE"); trace && !sInBattle && sCharInst >= 0) {
    std::printf("[walktrace] d %u i %d %s %s gc %.2f -> %s %.2f/%.1f%s at %.1f %.1f %.1f\n", drawFrame(), sCharInst, file,
                gcName, frame, a != nullptr ? a->name.c_str() : "-", f, a != nullptr ? a->frames : 0.0f,
                clocked ? " clock" : "", matrix[0][3], matrix[1][3], matrix[2][3]);
  }
  // once per mapping (a model's animation and the clip it came to), not on every change between the last one and this
  // one: several models alternate in a frame, and a line per frame is a log growing with the play
  static std::unordered_set<std::string> sLoggedMaps;
  if (envOn("TTYD_REMAKE_MODEL_LOG") &&
      sLoggedMaps.insert(std::string(file) + "|" + gcName + "|" + m->file + "|" + (a ? a->name : "-") + "|" + how).second) {
    RLOG("%s %s -> %s %s (%s)", file, gcName, RK(m->file), a ? a->name.c_str() : "-", how);
  }
  Pose p;
  std::vector<std::array<float, 12>> world;
  {
    // cross-fades: the player's rows (Mario, the Play-as picks) and the partner out with him (never an NPC), in the
    // field, a change of clip on the same model into its wait, walk or run fades $TTYD_REMAKE_XFADE frames (default 4; 0 = a cut, the old way); every other
    // change cuts. In battle a battle character's change between its talk and stay poses (GameCube T_ and S_) fades
    // $TTYD_REMAKE_XFADE_BTL frames (default 30; 0 = a cut); every other pose change cuts
    struct CharBlend {
      const Model* m = nullptr;
      const Anim* a = nullptr;
      char kind = 0; // the GameCube name's kind letter (T talk, S stay...)
      std::vector<std::array<float, 10>> last, from;
      int left = 0, n = 0;
      ClipFade fade; // (the clip it comes from plays on through the fade: remake_3d_charmove.inc)
    };
    static std::unordered_map<std::string, CharBlend> blends;
    auto envFrames = [](const char* name, int def) {
      const char* e = envGet(name);
      return e == nullptr || e[0] == '\0' ? def : std::max(0, std::atoi(e));
    };
    static const int fadeN = envFrames("TTYD_REMAKE_XFADE", 4);
    static const int fadeBtl = envFrames("TTYD_REMAKE_XFADE_BTL", 30);
    const char* us = std::strchr(gcName, '_');
    const char kind = us != nullptr && us[1] != '\0' ? us[1] : gcName[0];
    const bool player = std::strncmp(c->gc, "a_mario", 7) == 0 || (c->also != nullptr && std::strcmp(c->also, "a_mario") == 0);
    auto loco = [&](const Anim* x) {
      if (x == nullptr) {
        return false;
      }
      static const char* const kLoco[] = {"N_WaitA1", "#h83f8958fca94a795", "#h7e2726eb49dfb9fd", "#h8f8375eb07db803e",
                                          "#h402e08771180932e", "#ha47fa75a3e88d34e", "#h7060694f846f5ab8"};
      for (const char* n : kLoco) {
        if (rtNameEq(n, x->name.c_str())) {
          return true;
        }
      }
      // the back model's ヘロヘロ wait
      return x->name == "N_WaitB1" && m->file.find(rtNameOf("#ha3f8b6ccb37afa4d")) != std::string::npos;
    };
    const bool battle = sInBattle || (c->flags & kBattle) != 0;
    static const bool partnerFade = !envOff("TTYD_REMAKE_XFADE_PARTNER"); // (=0: partners cut, as before)
    const bool partner = !battle && !player && partnerFade && sCharInst >= 0 && portRemakePosePartner(sCharInst) != 0;
    CharBlend* st = nullptr;
    static const bool playOn = !envOff("TTYD_REMAKE_BLENDPLAY");
    const ClipNow clip{action, f, sMove != nullptr ? sMove->now : double(drawFrame()), sMove == nullptr || sMove->commit != 0};
    ClipFade fade;
    if ((c->flags & kPaper) && ((!battle && (player || partner) && fadeN > 0) || (battle && fadeBtl > 0))) {
      char key[64];
      // (one the turn follows is one character whichever of his files the game plays: his front's, his back's)
      std::snprintf(key, sizeof key, "|%p|%d", static_cast<void*>(view), moveKey());
      st = &blends[sided ? std::string(key) : std::string(file) + key];
      if (playOn) {
        const bool same = st->m == m;
        const bool talk = (kind == 'T' || kind == 'S') && (st->kind == 'T' || st->kind == 'S');
        fade = clipFade(same ? st->fade : ClipFade{}, clip, battle ? (talk ? fadeBtl : 0) : (loco(a) ? fadeN : 0));
        if (static const bool trace = envOn("TTYD_REMAKE_WALK_TRACE"); trace && clip.commit && fade.from != nullptr &&
            fade.t0 == clip.now && st->fade.t0 != clip.now) {
          std::printf("[walktrace] %s %s fades into %s over %d frames\n", partner ? "partner" : "player", file,
                      a != nullptr ? a->name.c_str() : "-", fade.n);
        }
      } else if (st->m != m) {
        st->left = 0; // another model (front/back, a pick): a cut, as a new chr
      } else if (st->a != action && !st->last.empty()) {
        const bool talk = (kind == 'T' || kind == 'S') && (st->kind == 'T' || st->kind == 'S');
        const int n = battle ? (talk ? fadeBtl : 0) : (loco(a) ? fadeN : 0);
        if (n > 0) {
          st->from = st->last;
          st->left = st->n = n;
          if (static const bool trace = envOn("TTYD_REMAKE_WALK_TRACE"); trace) {
            std::printf("[walktrace] %s %s fades into %s over %d frames\n", partner ? "partner" : "player", file,
                        a != nullptr ? a->name.c_str() : "-", n);
          }
        } else {
          st->left = 0; // a cut, as the remake's
        }
      }
    }
    const bool fading = !playOn && st != nullptr && st->left > 0;
    const float w = fading ? float(st->n - st->left + 1) / float(st->n + 1) : 1.0f;
    if (fade.from != nullptr) {
      static Pose old; // (scratch: one draw at a time)
      static std::vector<std::array<float, 12>> oldWorld;
      poseEval(*m, fade.from, clipFadeFrame(fade, clip.now), old, oldWorld);
      poseEval(*m, a, f, p, world, nullptr, 0, &old.local, clipFadeWeight(fade, clip.now));
    } else {
      poseEval(*m, a, f, p, world, nullptr, 0, fading ? &st->from : nullptr, w);
    }
    ponytailPose(*m, p);
    visInherit(*m, p); // (a character: a hidden group hides its parts)
    moveRock(*c, *m, a, p, world);
    if (queenPart != queen::kNone) {
      queen::compose(*m, queenPart, a, f, p, world);
    }
    if (st != nullptr && playOn) {
      if (clip.commit) {
        st->fade = fade;
        st->m = m;
        st->kind = kind;
      }
    } else if (st != nullptr) {
      if (fading) {
        st->left--;
      }
      st->m = m;
      st->a = action;
      st->kind = kind;
      st->last = p.local;
    }
  }
  // a map object's extras (remake_3d_objs.inc pass 3: the goal flag's two halves, colour variants, a lift);
  // $TTYD_REMAKE_OBJEXTRA=0 leaves them out (every colour kind the list's first, the goal pole drawn twice), for A/B
  static const bool extrasOn = [] {
    const char* e = envGet("TTYD_REMAKE_OBJEXTRA");
    return e == nullptr || e[0] != '0';
  }();
  if ((c->flags & kLit) && std::strcmp(c->gc, "MOBJ_Lock") == 0) {
    // the padlock's sixteen keyholes and their plates are parts of the one model, each picked by an animation that
    // hides the others and gives the body its picture: the first of them, the common one. With none the plate was blank
    for (const Anim& ptn : m->anims) {
      if (!ptn.visBase.empty() && rtNameEq("#h9e00801a2c453c84", ptn.name.c_str())) {
        for (const auto& [bone, shown] : ptn.visBase) {
          if (bone >= 0 && size_t(bone) < p.vis.size()) {
            p.vis[size_t(bone)] = shown;
          }
        }
        for (size_t i = 0; i < m->bones.size(); i++) {
          const int par = m->bones[i].parent;
          if (par >= 0 && size_t(par) < i && !p.vis[size_t(par)]) {
            p.vis[i] = false;
          }
        }
        for (const TexPat& tp : ptn.pats) {
          if (tp.mat >= 0 && size_t(tp.mat) < p.texOverride.size() && tp.slot == 0) {
            p.texOverride[size_t(tp.mat)] = tp.hasCurve ? int(tp.curve.eval(0.0f)) : tp.constIdx;
            p.texFrom[size_t(tp.mat)] = &ptn;
          }
        }
        break;
      }
    }
  }
  const ObjExtra* x = (c->flags & kLit) && extrasOn ? objExtra(c->gc) : nullptr;
  if (x != nullptr && (x->only != nullptr || x->hide != nullptr)) {
    // (parents come before their children in the remake's skeletons, as poseEval takes them)
    std::vector<bool> inOnly(m->bones.size()), hidden(m->bones.size());
    for (size_t i = 0; i < m->bones.size(); i++) {
      const int par = m->bones[i].parent;
      const bool hasPar = par >= 0 && size_t(par) < i;
      inOnly[i] = x->only == nullptr || nameInList(m->bones[i].name, x->only) || (hasPar && inOnly[size_t(par)]);
      hidden[i] = nameInList(m->bones[i].name, x->hide) || (hasPar && hidden[size_t(par)]);
      if (!inOnly[i] || hidden[i]) {
        p.vis[i] = false;
      }
    }
  }
  // the remake's model at the GameCube model's place: its size, standing on its feet, turned as the game turns it
  const float k = rowScale(*c, *front, gcH);
  static std::set<std::string> sized;
  if (envOn("TTYD_REMAKE_MODEL_LOG") && sized.size() < 4096 && sized.insert(c->gc).second) {
    // each row's size once (judging sizes: drawn height in GameCube units = k x the remake model's height), beside
    // the GameCube model's own bounds: "FAR" outside 0.6-1.6x of them (the boss-size rows fail on it; a row sized by
    // a set height or another's model is measured against that)
    const float h = std::fmax(m->maxY - std::fmin(m->minY, 0.0f), 0.01f);
    const float ref = c->gcHeight > 0.0f ? c->gcHeight : gcH, ratio = k * h / ref;
    RLOG("size %s: k %.3f (%s), remake height %.2f, drawn %.2f GameCube units, GameCube height %.2f, ratio %.2f %s",
         c->gc, k, uniformSize(*c) ? "shared" : "fit", h, k * h, ref, ratio,
         wholeScalePart(*c) ? "part" : ratio >= 0.6f && ratio <= 1.6f ? "ok" : "FAR");
  }
  Mtx place, t;
  PSMTXCopy(matrix, place);
  if (queenPart == queen::kBody) {
    PSMTXCopy(matrix, queen::sBodyAt);
    queen::sBodyFrame = drawFrame();
  } else if ((queenPart == queen::kHead || queenPart == queen::kHair) && drawFrame() - queen::sBodyFrame <= 2) {
    // the remake's head and hair stand on the coil's own foot (the GameCube's on the coil's top), facing as theirs do
    for (int i = 0; i < 3; i++) {
      place[i][3] = queen::sBodyAt[i][3];
    }
  }
  // on stairs the automatic floor fit left as drawn (remake treads on a GameCube ramp): the feet on the visible tread;
  // on a placed object (a lift, a crate) on its visible top, eased per pose (remake_autofit.inc, remake_objfeet.inc;
  // 0 elsewhere, and with $TTYD_REMAKE_AUTOFIT off)
  place[1][3] += objfeetDrawn(place[0][3], place[1][3], place[2][3]);
  PSMTXRotRad(t, 'y', rotY * 3.14159265f / 180.0f);
  PSMTXConcat(place, t, place);
  PSMTXScale(t, scale * k, scale * k, scale * k);
  PSMTXConcat(place, t, place);
  if (const float lift = rowLift(*c, *m); lift != 0.0f) {
    PSMTXTrans(t, 0.0f, lift, 0.0f);
    PSMTXConcat(place, t, place);
  }
  if (x != nullptr && x->dy != 0.0f) {
    PSMTXTrans(t, 0.0f, x->dy, 0.0f);
    PSMTXConcat(place, t, place);
  }
  moveTail(*m, place, world);
  DrawOpts o;
  o.paper = (c->flags & kPaper) != 0;
  o.soft = queenPart != queen::kNone;
  o.lit = (c->flags & kLit) != 0;
  o.object = o.lit;
  o.character = !envOn("TTYD_REMAKE_CHARSHADOW"); // (=1: the remake's own shadow decal too, the old way)
  o.capture = sCapture;
  if (tint != nullptr) {
    o.tint = GXColor{tint[0], tint[1], tint[2], tint[3]};
  }
  // the colour variant as a placed record's ("_red": shapeTexName picks the red albedo from the pattern list)
  const bool variant = x != nullptr && x->variant != nullptr && sDrawVariant.empty();
  if (variant) {
    sDrawVariant = std::string("_") + rtNameOf(x->variant);
  }
  sTintKey = tintKey;
  sTintRow = c->model;
  sToadKeyed = toadKeyed;
  lookDraw(*m, p, world, place, o, view);
  if (o.object && !o.capture && view != nullptr) {
    switchLamps(c->model, *m, p, world, place);
  }
  sTintKey.clear();
  sToadKeyed = false;
  if (toadKeyed && view != nullptr) {
    portToadSpotsDrawn(1);
  }
  if (x != nullptr && x->with != nullptr) {
    if (Model* w = modelFor(x->with, objectRowSets(x->with).c_str(), true)) {
      Pose wp;
      std::vector<std::array<float, 12>> ww;
      poseEval(*w, animNamed(*w, "C1"), 0.0f, wp, ww);
      drawModel(*w, wp, ww, place, o, view);
    }
  }
  if (variant) {
    sDrawVariant.clear();
  }
  sModelAcc += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
  return 1;
}

void portRemake3dCaptureSide(int side) { sCaptureSide = side; }

int portRemake3dCharCapture(const char* file, const char* anim, float frame, float (*matrix)[4], float (*view)[4],
                            float gcH, float scale) {
  // (a character row only: an object's lit draw has no paper form)
  const CharRow* c = charRow(file, anim);
  if (c == nullptr || !(c->flags & kPaper) || view == nullptr) {
    return 0;
  }
  static const unsigned char white[4] = {0xFF, 0xFF, 0xFF, 0xFF};
  sCapture = true;
  const int drawn = portRemake3dCharDraw(file, anim, frame, matrix, view, gcH, 0.0f, scale, white);
  sCapture = false;
  sCaptureSide = -1;
  if (drawn && envOn("TTYD_REMAKE_MODEL_LOG")) {
    static std::unordered_map<std::string, bool> said;
    if (!said[std::string(file) + anim]) {
      said[std::string(file) + anim] = true;
      RLOG("paper capture %s %s: the remake model in the paper form", file, anim);
    }
  }
  return drawn;
}

void portRemake3dToadHue(float hue, float value) {
  sToadHue = hue;
  sToadValue = value;
}

void portRemake3dCharTint(const int* rgb, int n) {
  sToadHue = PORT_TOAD_SPOTS_NONE; // (a mode host's spots: set again after this, portRemake3dToadHue)
  sToadValue = 1.0f;
  sPipeTint = 0; // (set again after this, portRemake3dPipeTint)
  sTintGiven = rgb != nullptr && n > 0;
  for (int i = 0; i < rtint::kSlots; i++) {
    sTintColours[i] = sTintGiven && i < n ? rgb[i] : -1;
  }
}

void portRemake3dPipeTint(int tint) { sPipeTint = tint; }

void portRemake3dCharInstance(int id) { sCharInst = id; }

void portRemake3dCharClock(float frames, float gcLoop) {
  sCharClock = frames;
  sCharGcLoop = gcLoop;
}

void portRemake3dStats(double* modelUs, double* mapUs) {
  if (modelUs) *modelUs = sModelUs;
  if (mapUs) *mapUs = sMapUs;
}

} // extern "C"
