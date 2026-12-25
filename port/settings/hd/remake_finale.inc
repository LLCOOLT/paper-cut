// The finale's light: the scenes of the world going dark and of everyone's voices, in the nine rooms the GameCube game
// shows them in, on the player's own remake sets for them. Which scene it is comes from the entrance alone (never the
// story), so the same room entered any other way is untouched, and leaving it ends everything here.
//
// - The room's light state is the scene's set, read with the room behind its black screen; one room changes to a second
//   set later, at a camera cut (read ahead at the load, so the cut reads no file).
// - The voices scenes are dark outside the circles of the set's own flame lamps (room_lamps.cpp's darkness filter);
//   in the first room the lamps' share comes up with the stars.
// - A set's own timed list moves the light between its categories while a counter runs: one step every second game
//   frame, started where the GameCube scene plays its darkness sound (four rooms; elsewhere it stands at 0).
// - The same list brings hands of shadow over the far view and the floor (features/room_hands.inc); with them the
//   room's figures darken with it, not by the GameCube's tint. The first room for now, all four with
//   $TTYD_REMAKE_HANDS=2. $TTYD_REMAKE_HANDS=0, or a copy without the hands' pictures: the tint as before.
//   REMAKE_GAP: the shapes a room marks as far or near by name aren't, the distance alone tells; its solid hands
//   (models of their own) aren't drawn.
// What it costs, on a phone too: one full-screen pass with a loop over the flame lamps (16 at most) in a voices scene, the
// light's numbers again on a frame the counter moves them; the hands' own cost is in room_hands.inc; nothing in any other room. A copy without the sets, no linked copy, or $TTYD_REMAKE_FINALE=0: the GameCube scene as before.
// Included by remake_3d.cpp in its anonymous namespace, before the room's light is loaded.
#include "port/remake_finale_math.h"
#include "port/remake_hands_math.h"

struct FinaleRoom {
  const char* room;
  bool dark;   // the darkness scene is shown there
  bool counts; // ... its counter runs, and the GameCube's tint stays on its characters
  bool stars;  // the voices scene's lamps come up with the stars
  bool late;   // the voices scene takes its second set late, not from the start
  bool hands;  // the hands of shadow are shown there (elsewhere only with $TTYD_REMAKE_HANDS=2)
};
constexpr FinaleRoom kFinaleRooms[] = {
    {"gor_01", true, true, true, false, true},     {"nok_01", true, true, false, false, false},
    {"mri_00", true, true, false, false, false},   {"tou_01", true, true, false, false, false},
    {"bom_01", false, false, false, false, false}, {"bom_02", true, false, false, false, false},
    {"muj_01", true, false, false, false, false},  {"pik_01", true, false, false, false, false},
    {"usu_00", true, false, false, true, false},
};
constexpr float kFinaleStarsMs = 3000.0f; // (the GameCube scene's own rise: gor_01.c)

// the set's timed list, by the settings file's own numbers: how many, then each one's begin, end, category, whether
// that value is held, its start and its end
constexpr uint32_t kFinCount = 0x48f4d937u;
constexpr uint32_t kFinEvent[rfin::kMaxEvents][6] = {
    {0xb90f03eau, 0x5c3ecc64u, 0x796c9f11u, 0x28379faeu, 0x422f3c31u, 0xb6fb8960u},
    {0x7881dc2au, 0x4b45d827u, 0x9e713986u, 0x26d0777fu, 0xe7a4ac3fu, 0x1370196eu},
    {0xe163ba2bu, 0x72c8e4e2u, 0x6c26d47eu, 0x35f84e0cu, 0xd2491a6cu, 0x269daf3du},
    {0x20ed65ebu, 0x65b3f0a1u, 0x8b3b72e9u, 0x3b1fa6ddu, 0x77c28a62u, 0x83163f33u},
    {0x09d67068u, 0x01d29d68u, 0x53f809cfu, 0x13a83ceau, 0xb99276cau, 0x4d46c39bu},
    {0xc858afa8u, 0x16a9892bu, 0xb4e5af58u, 0x1d4fd43bu, 0x1c19e6c4u, 0xe8cd5395u},
};

// the hands: each of the list's events for the two far shadows and the floor's (held, start, end), then the set's own
constexpr uint32_t kHandEvent[rfin::kMaxEvents][3][3] = {
    {{0x480e44a7u, 0x0a596b67u, 0xfe8dde36u}, {0xa75cf246u, 0x91fc2708u, 0x65289259u}, {0x6975bbfau, 0x3fb3e4b3u, 0xcb6751e2u}},
    {{0xb9d4410du, 0xed44cdf0u, 0x199078a1u}, {0x5686f7ecu, 0x76e1819fu, 0x823534ceu}, {0x551558f2u, 0xbe968194u, 0x4a4234c5u}},
    {{0x70cb49b2u, 0x1f132008u, 0xebc79559u}, {0x9f99ff53u, 0x84b66c67u, 0x7062d936u}, {0x11b47deau, 0xe68828bcu, 0x125c9dedu}},
    {{0x81114c18u, 0xf80e869fu, 0x0cda33ceu}, {0x6e43faf9u, 0x63abcaf0u, 0x977f7fa1u}, {0x2dd49ee2u, 0x67ad4d9bu, 0x9379f8cau}},
    {{0x39845e8du, 0x20cdfdb9u, 0xd41948e8u}, {0xd6d6e86cu, 0xbb68b1d6u, 0x4fbc0487u}, {0x98f637dau, 0x56b57aecu, 0xa261cfbdu}},
    {{0xc85e5b27u, 0xc7d05b2eu, 0x3304ee7fu}, {0x270cedc6u, 0x5c751741u, 0xa8a1a210u}, {0xa496d4d2u, 0xd7901fcbu, 0x2344aa9au}},
};
constexpr uint32_t kHandStand0 = 0x90a037ffu, kHandStand1 = 0x7f625cc1u, kHandStandFloor = 0xb3cf9ff5u;
constexpr uint32_t kHandFarSlow = 0x87a18db6u, kHandFarFast = 0x3e8716c7u, kHandFloorSlow = 0x5716ba34u;
constexpr uint32_t kHandFloorFast = 0xee302145u, kHandSplit = 0x15866159u, kHandFixedEye = 0x46edc1deu;
constexpr uint32_t kHandEye = 0x90dd1419u, kHandWide0 = 0x55208fcbu, kHandTall0 = 0x2227bf5du;
constexpr uint32_t kHandWide1 = 0x94ae500bu, kHandTall1 = 0xe3a9609du, kHandTurn0 = 0xf424fc22u;
constexpr uint32_t kHandTurn1 = 0x3f782f87u, kHandFloorAngle = 0xca20c9ddu, kHandFloorWide = 0xb5d6097du;
constexpr uint32_t kHandFloorTall = 0xc2d139ebu, kHandFloorHigh = 0xfe25f461u, kHandSteps = 0x6918cf29u;
constexpr uint32_t kHandFarRows = 0x4669699eu, kHandFloorRows = 0x627f6a93u, kHandTint = 0x9ca8b654u;
constexpr uint32_t kHandTintFigure = 0x43e35a4eu, kHandTintFar = 0xb7491e59u;

struct Finale {
  bool fresh = true;                  // a room was loaded: which scene it is isn't asked yet
  bool moved = false;                 // the room's light is to look at the scene again now
  const FinaleRoom* room = nullptr;   // the scene's room (null: no scene)
  bool voices = false;                // everyone's voices; else the world going dark
  bool second = false;                // the late set's moment has come
  bool counting = false, on = false;  // the counter runs; the room's light is on the scene's set
  int frames = 0, counter = 0;        // game frames since it started; its step
  int starFrames = -1;                // game frames since the stars began to rise (-1 not yet)
  int last = 0;                       // the step after which nothing in the list moves
  rfin::Event ev[rfin::kMaxEvents];
  int n = 0;
  rfin::State st;
  rdef::Hands hands;                  // the set's hands (on: it moves some, and their pictures are read)
  bool handMoves[3] = {};             // which of the three an event moves
};
Finale sFinale;

// the moving hands' pictures: kFrames of each of the two, one byte a pixel, at their half size
std::shared_ptr<const std::vector<uint8_t>> handPictures(int& w, int& h) {
  const char* name = rtNameOf("#he6958c8aa77ffecf.bntx.zst");
  std::vector<uint8_t> bytes;
  rtex::Bntx b;
  std::string err;
  if (name == nullptr || name[0] == '#' ||
      !rtex::readFile((fs::path(root()) / "graphics" / "textures" / name).string(), bytes) ||
      !rtex::parseBntx(bytes.data(), bytes.size(), b, err)) {
    return nullptr;
  }
  auto out = std::make_shared<std::vector<uint8_t>>();
  for (const char* key : {"#h9dc564bb4f59e383", "#h9dc565bb4f59e536"}) {
    const rtex::Texture* t = nullptr;
    for (const rtex::Texture& x : b.textures) {
      t = rtNameEq(key, x.name.c_str()) ? &x : t;
    }
    if (t == nullptr || t->arrays < 1 || t->mips < 2 || t->mipOffsets.size() < 2) {
      return nullptr;
    }
    const size_t layer = t->dataSize / size_t(t->arrays);
    for (int f = 0; f < rhand::kFrames; f++) {
      rtex::Texture one = *t;
      const size_t at = layer * size_t(f * t->arrays / rhand::kFrames);
      one.arrays = 1;
      one.dataSize = layer;
      one.dataOffset += at;
      for (size_t& o : one.mipOffsets) {
        o += at;
      }
      hd::Image im;
      if (!rtex::decodeTextureLevel(b, one, 1, im, err) || (w != 0 && (im.w != w || im.h != h))) {
        return nullptr;
      }
      w = im.w;
      h = im.h;
      const size_t from = out->size(), n = size_t(w) * size_t(h);
      out->resize(from + n);
      for (size_t i = 0; i < n; i++) {
        (*out)[from + i] = im.px[i * 4];
      }
    }
  }
  return out;
}

// one of the set's own numbers for the hands
void handValue(uint32_t k, const std::string& v) {
  rdef::Hands& h = sFinale.hands;
  switch (k) {
  case kHandStand0: h.nearP = rset::value(v); break;
  case kHandStand1: h.farP = rset::value(v); break;
  case kHandStandFloor: h.floorP = rset::value(v); break;
  case kHandFarSlow: h.farSpeed[0] = rset::value(v); break;
  case kHandFarFast: h.farSpeed[1] = rset::value(v); break;
  case kHandFloorSlow: h.floorSpeed[0] = rset::value(v); break;
  case kHandFloorFast: h.floorSpeed[1] = rset::value(v); break;
  case kHandSplit: h.split = rset::value(v); break;
  case kHandFixedEye: h.fixedEye = rset::value(v) != 0.0f; break;
  case kHandEye: rset::values(v, h.eye, 3); break;
  case kHandWide0: h.nearSize[0] = rset::value(v); break;
  case kHandTall0: h.nearSize[1] = rset::value(v); break;
  case kHandWide1: h.farSize[0] = rset::value(v); break;
  case kHandTall1: h.farSize[1] = rset::value(v); break;
  case kHandTurn0: h.nearTurned = rset::value(v) == 1.0f; break;
  case kHandTurn1: h.farTurned = rset::value(v) == 1.0f; break;
  case kHandFloorAngle: h.floorAngle = rset::value(v); break;
  case kHandFloorWide: h.floorSize[0] = rset::value(v); break;
  case kHandFloorTall: h.floorSize[1] = rset::value(v); break;
  case kHandFloorHigh: h.floorHeight = rset::value(v); break;
  case kHandSteps: h.steps = rset::value(v); break;
  case kHandFarRows: h.farRows = int(rset::value(v)); break;
  case kHandFloorRows: h.floorRows = int(rset::value(v)); break;
  case kHandTint: rset::values(v, h.tint, 3); break;
  case kHandTintFigure: rset::values(v, h.tintFigure, 3); break;
  case kHandTintFar: rset::values(v, h.tintFar, 3); break;
  default: break;
  }
}

// the hands as they stand now (the light pass's, each frame)
rdef::Hands finaleHands() {
  const Finale& f = sFinale;
  rdef::Hands h = f.hands;
  h.on = h.on && f.on;
  if (!h.on) {
    h.pics = nullptr;
    return h;
  }
  h.nearP = f.st.given[rfin::kFarA] ? f.st.value[rfin::kFarA] : h.nearP;
  h.farP = f.st.given[rfin::kFarB] ? f.st.value[rfin::kFarB] : h.farP;
  h.floorP = f.st.given[rfin::kFloor] ? f.st.value[rfin::kFloor] : h.floorP;
  // (one shadow no event moves is not drawn; the near part of a room without a floor row takes the far's then)
  h.floorOn = f.handMoves[2];
  if (!f.handMoves[0]) {
    h.nearP = h.farP;
    std::copy(h.farSize, h.farSize + 2, h.nearSize);
    h.nearTurned = h.farTurned;
  }
  h.counter = float(f.frames) * 0.5f;
  return h;
}

bool finaleOff() {
  static const bool off = envOff("TTYD_REMAKE_FINALE");
  return off;
}

// (asked by the room's light, once a room load)
void finaleEnter(const std::string& room) {
  if (!sFinale.fresh) {
    return;
  }
  // (a mark the scene's script made since the load, before the room's first draw, stays: portRemake3dFinaleLoad)
  sFinale.fresh = false;
  sFinale.moved = true;
  const char* in = portRemake3dEntryBero();
  const bool voices = in != nullptr && std::strcmp(in, "minnnanokoe") == 0;
  const bool dark = in != nullptr && (std::strcmp(in, "sekai_yami1") == 0 || std::strcmp(in, "sekai_yami2") == 0);
  if (finaleOff() || (!voices && !dark)) {
    return;
  }
  for (const FinaleRoom& r : kFinaleRooms) {
    if (room == r.room && (voices || r.dark)) {
      sFinale.room = &r;
      sFinale.voices = voices;
    }
  }
}

// the finale's state as the player's files name it; the voices' own is the same with a 2 after it
std::string finaleSet(bool second) { return rtNameOf("#h50cb5019d1815ca2") + std::string(second ? "2" : ""); }

// the scene's state of the room's set ("" none). has: whether the player's copy holds a state of this room
template <class Has>
std::string finaleState(const Has& has) {
  if (sFinale.room == nullptr) {
    return std::string();
  }
  const bool second = sFinale.voices && (!sFinale.room->late || sFinale.second);
  if (second && has(finaleSet(true))) {
    return finaleSet(true);
  }
  return has(finaleSet(false)) ? finaleSet(false) : std::string();
}

std::string finaleCategory(int n) { return n > 0 ? "C" + std::to_string(n) : std::string("default"); }

// the lamps' share of the voices scene (1 anywhere else), and whether the darkness round the flame lamps is drawn
float finaleLamps() {
  const Finale& f = sFinale;
  return f.on && f.voices && f.room->stars ? rfin::lampShare(float(f.starFrames) * 1000.0f / 60.0f, kFinaleStarsMs) : 1.0f;
}
bool finaleDark() { return sFinale.on && sFinale.voices; }

// the live light where the list has it (the set just read, or a step on)
void finaleApply() {
  const rfin::State& s = sFinale.st;
  if (rprm::target() != finaleCategory(s.reached)) {
    rprm::direct(finaleCategory(s.reached), 1.0f, true);
  }
  if (s.toward >= 0) {
    rprm::direct(finaleCategory(s.toward), s.share, false);
  }
}

// the scene's set was just read: its list, and the light where the counter already stands
void finaleRead(const std::string& set) {
  Finale& f = sFinale;
  f.n = f.last = 0;
  f.st = rfin::State{};
  f.hands = rdef::Hands{};
  std::fill(f.handMoves, f.handMoves + 3, false);
  for (rfin::Event& e : f.ev) {
    e = rfin::Event{};
  }
  const rset::Entries* in = rset::raw(root(), rset::Src::Room, rset::crc(set.c_str()));
  if (in == nullptr) {
    return;
  }
  for (const auto& [k, v] : *in) {
    handValue(k, v);
    if (k == kFinCount) {
      f.n = std::clamp(int(rset::value(v)), 0, rfin::kMaxEvents);
      continue;
    }
    for (int i = 0; i < rfin::kMaxEvents; i++) {
      const uint32_t* w = kFinEvent[i];
      rfin::Event& e = f.ev[i];
      for (int s = 0; s < 3; s++) { // (rfin::kFarA, kFarB, kFloor)
        const uint32_t* hw = kHandEvent[i][s];
        if (k == hw[0]) {
          e.locked[s] = rset::value(v) != 0.0f;
        } else if (k == hw[1]) {
          e.from[s] = rset::value(v);
        } else if (k == hw[2]) {
          e.to[s] = rset::value(v);
        }
      }
      if (k == w[0]) {
        e.begin = rset::value(v);
      } else if (k == w[1]) {
        e.end = rset::value(v);
      } else if (k == w[2]) {
        e.category = int(rset::value(v));
      } else if (k == w[3]) {
        e.locked[rfin::kCategory] = rset::value(v) != 0.0f;
      } else if (k == w[4]) {
        e.from[rfin::kCategory] = rset::value(v);
      } else if (k == w[5]) {
        e.to[rfin::kCategory] = rset::value(v);
      }
    }
  }
  const char* he = envGet("TTYD_REMAKE_HANDS");
  const bool handsOff = he != nullptr && he[0] != '\0' ? he[0] == '0' || (he[0] != '2' && !f.room->hands) : !f.room->hands;
  for (int i = 0; i < f.n; i++) {
    for (int s = 0; s < 3; s++) {
      f.ev[i].locked[s] = f.ev[i].locked[s] || handsOff || f.voices || !f.room->counts;
      f.handMoves[s] = f.handMoves[s] || !f.ev[i].locked[s];
    }
  }
  if (f.handMoves[0] || f.handMoves[1] || f.handMoves[2]) {
    f.hands.pics = handPictures(f.hands.w, f.hands.h);
    f.hands.on = f.hands.pics != nullptr;
    RLOG("light %s: the finale's hands: %s", set.c_str(), f.hands.on ? "read" : "no pictures of them");
  }
  for (int i = 0; i < f.n; i++) {
    const bool* l = f.ev[i].locked;
    const bool moves = !l[rfin::kCategory] || (f.hands.on && (!l[0] || !l[1] || !l[2]));
    f.last = std::max(f.last, moves ? int(std::ceil(f.ev[i].end)) : 0);
    static const bool log = envOn("TTYD_REMAKE_FINALE_LOG");
    if (log) {
      const rfin::Event& e = f.ev[i];
      RLOG("finale list %d: %.0f to %.0f, category %d, held %d %d %d %d, far %.2f>%.2f %.2f>%.2f, floor %.2f>%.2f, light "
           "%.2f>%.2f", i, e.begin, e.end, e.category, e.locked[0], e.locked[1], e.locked[2], e.locked[3], e.from[0],
           e.to[0], e.from[1], e.to[1], e.from[2], e.to[2], e.from[3], e.to[3]);
    }
  }
  for (int c = 0; c <= f.counter; c++) {
    rfin::step(f.st, f.ev, f.n, float(c));
  }
  finaleApply();
  rset::adoptNow(root());
}
