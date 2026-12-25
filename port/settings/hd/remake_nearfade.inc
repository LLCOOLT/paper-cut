/* Remake rooms: objects that fade while the camera is near them (included in remake_3d.cpp before disposDraw; the
 * maths and the guards: port/include/port/remake_nearfade_math.h).
 *
 * The player's copy says which of a room's placed objects do (Dispos::nearFade), how near (nearDist), and which take
 * another's fade as their own (fadeParent: a bridge's boards, a house's furniture, people on a ship). Only the picture
 * goes: collision, lamps and everything the game knows of it stay. What hangs on such an object with no word of its
 * own (a ship's door, a house's flower pots) goes with it: ours, it would be left in the air.
 *
 * Any other object the camera stands in was left out from one picture to the next (eyeclear); it takes the same fade.
 *
 * Guards of our own, as the GameCube's camera may stand where the remake's never does: nothing Mario stands on fades,
 * nor what lies wholly beyond him, nor the house he is in; and in the rooms whose scenes switch the fade off, what
 * doesn't stand between the camera and him comes back while a scene has him.
 *
 * A frame's cost: a few comparisons per fading object (a few dozen in the fullest rooms). While something
 * fades (8 frames): its shapes drawn twice in one more pass over the lit frame, with a copy of its depth
 * (room_chars.inc). Off, or split screen: $TTYD_REMAKE_NEARFADE=0, objects near the camera as before. */

struct NearRec {
  int root = -1;             // the record whose distance counts (itself, a parent), -1: only eyeclear
  bool want = false;         // (a root) near, this frame
  bool box = false;          // its box is known
  float lo[3]{}, hi[3]{};    // world, at rest
  unsigned shownAt = ~0u;    // the last drawFrame() it showed anything
  unsigned eyeFrame = ~0u;   // (eyeclear's) the game frame last stepped
  rnear::State st;
  int kept = 0;              // (the log) the guard that holds it
};
struct NearNpc {
  std::string name; // as the GameCube's NPC names (Shift-JIS)
  int root = -1;
  rnear::State st;
};
std::vector<NearRec> sNear; // beside sDispos
std::vector<NearNpc> sNearNpcs;
unsigned sNearFrame = ~0u;
bool sNearOn = false, sNearScenes = false;
int sNearLines = 0;
extern bool sPlayerStop; // (remake_3d_deferred.inc: an event has the player)
extern bool sMarioOk;    // (below: sMarioAt known this frame)

bool nearFadeOff() {
  static const bool off = envOff("TTYD_REMAKE_NEARFADE");
  return off;
}

// the room's records are in (disposLoad's end): whose fade each takes, and the people who fade with one
void nearLoad(const std::string& room) {
  sNear.assign(sDispos.size(), {});
  sNearNpcs.clear();
  sNearFrame = ~0u;
  sNearLines = 0;
  // (the rooms whose scenes ignore the fade: the harbour's two ships, the gallows, the bridge)
  sNearScenes = room == "gor_00" || room == "gor_01" || room == "muj_04";
  if (nearFadeOff()) {
    return;
  }
  auto find = [](const std::string& name) {
    for (size_t i = 0; !name.empty() && i < sDispos.size(); i++) {
      if (sDispos[i].record == name) {
        return int(i);
      }
    }
    return -1;
  };
  auto rootOf = [&](int i) {
    for (int n = 0; i >= 0 && n < 8; n++) {
      const Dispos& d = sDispos[size_t(i)];
      if (d.nearFade && d.fadeParent.empty()) {
        return sNearHalf.count(d.record) != 0 ? -1 : i;
      }
      i = find(d.nearFade ? d.fadeParent : d.attach);
    }
    return -1;
  };
  int own = 0, with = 0;
  for (size_t i = 0; i < sDispos.size(); i++) {
    const Dispos& d = sDispos[i];
    if (!d.nearFade && d.attach.empty()) {
      continue;
    }
    const int root = rootOf(int(i));
    sNear[i].root = root;
    own += root == int(i) ? 1 : 0;
    with += root >= 0 && root != int(i) ? 1 : 0;
    if (d.nearFade && root < 0) {
      RLOG("near fade %s: %s stays: %s", room.c_str(), RK(d.record),
           d.fadeParent.empty() ? "its pieces are the GameCube's" : "what it fades with isn't drawn here");
    }
  }
  if (own == 0) {
    return;
  }
  // the room's people (its NPC table: 0x180-byte rows, +8 the name, +0x114 the switch, +0x118 whose fade)
  std::vector<uint8_t> raw;
  std::map<std::string, ElfSym> syms;
  if (rtex::readFile((fs::path(root()) / "data" / "map" / mapDataRoom(room) / rtNameOf("#h0c66a7c19822db89.elf.zst"))
                         .string(),
                     raw) &&
      elfSyms(raw, syms)) {
    constexpr uint64_t kRow = 0x180;
    for (const auto& [name, es] : syms) {
      if (name.size() < 12 || name.compare(name.size() - 12, 12, "s_disposNpcE") != 0 || es.size % kRow != 0) {
        continue;
      }
      for (uint64_t b = 0; b + kRow <= es.size; b += kRow) {
        const auto nm = es.strs.find(b + 8), pn = es.strs.find(b + 0x118);
        if (raw[size_t(es.off + b + 0x114)] == 0 || nm == es.strs.end() || pn == es.strs.end()) {
          continue;
        }
        const int at = find(pn->second);
        const int root = at >= 0 ? sNear[size_t(at)].root : -1;
        char sjis[64];
        portTextSjis(nm->second.c_str(), sjis, sizeof(sjis));
        if (root >= 0 && sjis[0] != '\0') {
          sNearNpcs.push_back({sjis, root, {}});
        }
      }
    }
  }
  RLOG("near fade %s: %d objects fade by the camera, %d with them, %zu people", room.c_str(), own, with,
       sNearNpcs.size());
}

// a record's box at rest, once its model is in
bool nearBox(size_t i, Mtx room, const char* tex) {
  NearRec& r = sNear[i];
  const Dispos& d = sDispos[i];
  if (r.box || (!d.attach.empty() && d.pos[0] == 0.0f && d.pos[1] == 0.0f && d.pos[2] == 0.0f)) {
    return r.box; // (one that hangs on a bone has its parent's)
  }
  Model* m = modelFor(d.model, tex, true);
  if (m == nullptr) {
    return false;
  }
  const float one[3] = {1.0f, 1.0f, 1.0f};
  const float rad[3] = {d.rot[0] * 3.14159265f / 180.0f, d.rot[1] * 3.14159265f / 180.0f,
                        d.rot[2] * 3.14159265f / 180.0f};
  Mtx local, place;
  eulerMtx(one, rad, d.pos, local);
  PSMTXConcat(room, local, place);
  worldBox(place, m->bbMin, m->bbMax, r.lo, r.hi);
  r.box = true;
  return true;
}

// why a near object stays all the same (0: it goes)
int nearKeep(size_t root, Mtx room, const char* tex, const float eye[3]) {
  if (!sMarioOk) {
    return 0;
  }
  const float feet[3] = {sMarioAt[0], sMarioAt[1], sMarioAt[2]};
  const float body[3] = {sMarioAt[0], sMarioAt[1] + 20.0f, sMarioAt[2]};
  bool any = false, before = false, between = false;
  for (size_t i = 0; i < sNear.size(); i++) {
    if (sNear[i].root != int(root) || !nearBox(i, room, tex)) {
      continue;
    }
    const NearRec& r = sNear[i];
    any = true;
    if (rnear::standsOn(r.lo, r.hi, feet)) {
      return 1;
    }
    before = before || rnear::before(r.lo, r.hi, eye, body);
    between = between || rnear::between(r.lo, r.hi, eye, body);
  }
  return any && !before ? 2 : sNearScenes && sPlayerStop && !between ? 3 : 0;
}

// a new game frame's fades, before the room's objects draw. The first view alone (stereo's second eye takes them as
// they are)
void nearStep(Mtx room, const char* tex, const float eye[3]) {
  sNearOn = !nearFadeOff() && sNear.size() == sDispos.size() && portSplitScreenActive() == 0;
  if (!sNearOn || sNearFrame == sStatFrame) {
    return;
  }
  const bool cut = sNearFrame == ~0u || coverArmedNow(); // (behind the room's cover: as they'll stand)
  const int frames = sNearFrame == ~0u ? 1 : int(std::min(sStatFrame - sNearFrame, 30u));
  const bool fresh = sNearFrame == ~0u;
  sNearFrame = sStatFrame;
  Mtx inv;
  Vec e = {eye[0], eye[1], eye[2]}, er;
  if (!PSMTXInverse(room, inv)) {
    return;
  }
  PSMTXMultVec(inv, &e, &er);
  const float eyeRoom[3] = {er.x, er.y, er.z};
  static const char* const kKept[] = {"", ", he stands on it", ", it lies beyond him", ", a scene"};
  for (size_t i = 0; i < sNear.size(); i++) {
    NearRec& r = sNear[i];
    if (r.root != int(i)) {
      continue;
    }
    const Dispos& d = sDispos[i];
    const bool shown = fresh || (r.shownAt != ~0u && r.shownAt + 1 >= drawFrame());
    const bool in = shown && rnear::within(eyeRoom, d.pos, d.nearDist);
    const int kept = in ? nearKeep(i, room, tex, eye) : 0;
    const bool want = in && kept == 0;
    if ((want != r.want || kept != r.kept) && sNearLines < 60) {
      sNearLines++;
      const float dx = eyeRoom[0] - d.pos[0], dz = eyeRoom[2] - d.pos[2];
      RLOG("near fade %s %s: %s, the camera %.1f of %.1f away%s (frame %u)", sRoomName.c_str(), RK(d.record),
           want ? "goes" : in ? "stays" : "back", std::sqrt(dx * dx + dz * dz), d.nearDist, kKept[kept], sStatFrame);
    }
    r.want = want;
    r.kept = kept;
  }
  for (size_t i = 0; i < sNear.size(); i++) {
    if (NearRec& r = sNear[i]; r.root >= 0) {
      const bool was = rnear::visible(r.st) > 0.0f && r.st.seen;
      rnear::step(r.st, sNear[size_t(r.root)].want, frames, cut);
      if (r.root == int(i) && was && rnear::visible(r.st) <= 0.0f && sNearLines < 60) {
        sNearLines++;
        RLOG("near fade %s %s: gone (frame %u)", sRoomName.c_str(), RK(sDispos[i].record), sStatFrame);
      }
    }
  }
  for (NearNpc& n : sNearNpcs) {
    // (nobody goes while a scene has the player: he may be talking to them)
    rnear::step(n.st, sNear[size_t(n.root)].want && !sPlayerStop, frames, cut);
  }
}

// how much of a record is seen now. inside: the camera stands in its box (eyeclear)
float nearSeen(size_t i, bool inside) {
  if (!sNearOn) {
    return inside ? 0.0f : 1.0f;
  }
  NearRec& r = sNear[i];
  if (r.root >= 0) {
    return rnear::visible(r.st);
  }
  if (r.eyeFrame != sStatFrame) {
    const int frames = r.eyeFrame == ~0u ? 1 : int(std::min(sStatFrame - r.eyeFrame, 30u));
    r.eyeFrame = sStatFrame;
    rnear::step(r.st, inside, frames, coverArmedNow());
  }
  return rnear::visible(r.st);
}
// (a record whose own distance counts)
bool nearRoot(size_t i) { return sNearOn && sNear[i].root == int(i); }
bool nearRuled(size_t i) { return sNearOn && sNear[i].root >= 0; }

// an NPC's by the GameCube's name for him: 1 seen, 0 gone with what he stands on
float nearNpcSeen(const char* name) {
  if (sNearNpcs.empty() || !sNearOn || name == nullptr || sNearFrame == ~0u || sNearFrame + 2 < sStatFrame) {
    return 1.0f;
  }
  for (const NearNpc& n : sNearNpcs) {
    if (n.name == name) {
      return rnear::visible(n.st);
    }
  }
  return 1.0f;
}
