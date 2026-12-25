// The remake look's light moving to a sub-params slot during play (port/include/port/remake_subparams.h): the blend
// from the light as it is to the slot's, the slot a room holds through its reloads, the switches due later, a battle
// stage's timed switches and the camera-height blend. What to switch to and when comes from the callers and the
// switch table (the player's own remake scripts); this file only blends, as the remake blends its categories
// (room_params.h): straight over its time in game frames at 60 a second, an on/off value on from the first frame
// and off only at the end, names at the middle.
//
// A change inside the set already loaded reads nothing again: the render params' live block moves (rset::change,
// rprm::tick) and the whole light is taken from it each game frame, so the first frame is one step from the old light
// and the last is what a fresh load of the slot gives. What it costs, on a phone too: while a change runs (0.1 to 3 s)
// the light's numbers made again once a game frame (no pass, no draw, no file); at rest nothing. A house's probes,
// read ahead with the room, swap at the middle. $TTYD_REMAKE_SUBBLEND=0: the set read again and mixLook, as before.

} // extern "C" (C++ helpers below; reopened before the entry points)

#include "sublight_finale.h"
extern "C" void portShotRequest(const char* name); // (port/platform.h: a capture of the next frame)
extern "C" BOOL portIsPaused(void);                // (port/platform.h)
extern "C" BOOL winCheck(void);                    // (the pause menu)

namespace subp {

constexpr float kFrameMs = 1000.0f / 60.0f; // (the GameCube's frame: blends and waits keep step with the game)

float nowMs() { return float(sStatFrame) * kFrameMs; }

float mixf(float a, float b, float t) { return a + (b - a) * t; }
float mixAngle(float a, float b, float t) {
  float d = std::fmod(b - a, 360.0f);
  d = d > 180.0f ? d - 360.0f : d < -180.0f ? d + 360.0f : d;
  return a + d * t;
}
void mix3(float* o, const float* a, const float* b, float t) {
  for (int i = 0; i < 3; i++) {
    o[i] = mixf(a[i], b[i], t);
  }
}

// an on/off value t of the way: on wherever the blend of 0 and 1 is not exactly 0
bool mixOn(bool a, bool b, float t) { return mixf(a ? 1.0f : 0.0f, b ? 1.0f : 0.0f, t) != 0.0f; }

// b's set, its numbers taken t of the way from a's (on/off values by mixOn; names and files: b's past halfway)
rset::Set mixLook(const rset::Set& a, const rset::Set& b, float t) {
  if (t >= 1.0f) {
    return b;
  }
  rset::Set o = t < 0.5f ? a : b;
  o.shadow = mixOn(a.shadow, b.shadow, t);
  o.bloom = mixOn(a.bloom, b.bloom, t);
  o.vignette = mixOn(a.vignette, b.vignette, t);
  o.paper = mixOn(a.paper, b.paper, t);
  o.sunUp = mixAngle(a.sunUp, b.sunUp, t);
  o.sunTurn = mixAngle(a.sunTurn, b.sunTurn, t);
  mix3(o.sunRgb, a.sunRgb, b.sunRgb, t);
  // fog: a side without it fades from (or to) the other's at no colour
  {
    rset::Set fa = a, fb = b;
    if (!fa.fog && fb.fog) {
      fa.fogNear = fb.fogNear, fa.fogFar = fb.fogFar;
      std::fill(fa.fogRgb, fa.fogRgb + 3, 0.0f);
    } else if (fa.fog && !fb.fog) {
      fb.fogNear = fa.fogNear, fb.fogFar = fa.fogFar;
      std::fill(fb.fogRgb, fb.fogRgb + 3, 0.0f);
    }
    o.fog = a.fog || b.fog;
    o.fogNear = mixf(fa.fogNear, fb.fogNear, t);
    o.fogFar = mixf(fa.fogFar, fb.fogFar, t);
    mix3(o.fogRgb, fa.fogRgb, fb.fogRgb, t);
  }
  o.bloomCut = mixf(a.bloomCut, b.bloomCut, t), o.bloomGain = mixf(a.bloomGain, b.bloomGain, t);
  mix3(o.skyRgb, a.skyRgb, b.skyRgb, t);
  mix3(o.cubeRgb, a.cubeRgb, b.cubeRgb, t);
  mix3(o.flat, a.flat, b.flat, t);
  o.bounce = mixf(a.bounce, b.bounce, t), o.stops = mixf(a.stops, b.stops, t);
  o.vigSize = mixf(a.vigSize, b.vigSize, t), o.vigSoft = mixf(a.vigSoft, b.vigSoft, t);
  o.chIndirect = mixf(a.chIndirect, b.chIndirect, t), o.chDirect = mixf(a.chDirect, b.chDirect, t);
  o.chLit = mixf(a.chLit, b.chLit, t), o.chFloor = mixf(a.chFloor, b.chFloor, t), o.chWrap = mixf(a.chWrap, b.chWrap, t);
  mix3(o.chAdd, a.chAdd, b.chAdd, t);
  o.shadowDark = mixf(a.shadowDark, b.shadowDark, t);
  return o;
}

struct Blend {
  bool on = false;
  bool battle = false;
  bool live = false; // (rprm's own run; false: from and to by mixLook)
  rset::Set from, to;
  float t0 = 0, ms = 0;
  std::string slot;
};
// $TTYD_REMAKE_SUBPARAMS_SHOTS=1 (rows): a capture as each blend starts and as it ends, "sub_<slot>_before/_after"
bool shotsOn() {
  static const bool on = envOn("TTYD_REMAKE_SUBPARAMS_SHOTS");
  return on;
}
void shot(const std::string& slot, const char* when) {
  if (shotsOn()) {
    portShotRequest(("sub_" + slot + "_" + when).c_str());
  }
}
Blend sBlend;
std::string sNow = "default", sPrev = "default";
std::string sHeldRoom, sHeldSlot; // the slot the field room holds ("" none; "default" the set itself)
struct Later {
  std::string room, slot;
  float ms, due;
};
std::vector<Later> sLater;
// the battle stage's timed switches (portRemakeSubSwitchStage), from when its set loaded
std::string sStageFor;
std::vector<PortSubSwitch> sStage;
size_t sStageNext = 0;
float sStage0 = 0;
// the camera-height blend (portRemakeSubEyeRule) of the room it was asked for
const Room* sEyeRoom = nullptr;
int sEyeRule = -1;
std::string sEyeSlot;
float sEyeBase = 0, sEyeSpan = 1, sEyeT = -1;
rset::Set sEyeLo, sEyeHi;
float sEyeSet[2] = {0, 0}; // (what the last apply left: a reload of the room's light puts the set back)
// the camera-height blend takes the render params' live block along with the set (the light pass's fog, exposure
// and the probes' strength read it): reading the slot left them on the slot's whole while the set showed the rest.
// $TTYD_REMAKE_EYEPARAMS=0: the set alone, as before
bool eyeParamsOn() {
  static const bool on = !envOff("TTYD_REMAKE_EYEPARAMS");
  return on;
}

// sLight again from look(), as the room's light keeps it (the bake's turned sun, the sky's share)
void relight(bool battle) {
  if (battle || sRoom == nullptr) {
    lookLight(0.0f);
    return;
  }
  const float sky = sLight.skyScale;
  lookLight(sRoom->rotY + (sSunTurned ? 180.0f : 0.0f));
  for (float& v : sLight.sky) {
    v *= sky;
  }
  sLight.skyScale = sky;
}

// the field room's light loaded again with the held slot (lookLoad asks fieldSlot), as a set change does
void fieldReload() {
  lookLoad(sLightSet, sRoom->rotY, sRoom->remake, sLightState);
  roomLightFit(sRoom->rotY);
  lampsAttach();
}

// the drawn light after the live block moved; whole: at a change's end, or with another probe set in (the sky's share
// made again from the probes)
void settle(bool battle, bool whole) {
  rset::adoptNow(root());
  if (battle || sRoom == nullptr || !whole) {
    relight(battle);
    return;
  }
  sSunTurned = false;
  lookLight(sRoom->rotY);
  roomLightFit(sRoom->rotY);
}

// (rows, $TTYD_REMAKE_SUBPARAMS_LOG: whether a change moved evenly. The light's plain numbers each frame, each as a
// share of its whole way (none of them has a way to go: "unmeasured", which proves
// nothing); the biggest step of any against one frame's share, and the drawn set against the live block. Not the
// probes' strength: it dips on purpose where the probes change)
constexpr int kTracked = 31;
struct Track {
  float first[kTracked], last[kTracked], end[kTracked], most = 0;
  int frames = 0, apart = 0;
} sTrack;
void trackRead(const rprm::Block& b, float* v) {
  const float now[kTracked] = {
      b.exposure, b.ambient[0], b.ambient[1], b.ambient[2], b.sunRgb[0], b.sunRgb[1], b.sunRgb[2],
      b.diffIbl[0], b.diffIbl[1], b.diffIbl[2], b.specAmb[0], b.specAmb[1], b.specAmb[2],
      b.bakeSunMul[0], b.bakeSunMul[1], b.bakeSunMul[2], b.bakedShade, b.bloom[0], b.bloom[1], b.bloom[2],
      b.tone.maxBright, b.tone.contrast, b.tone.linStart, b.tone.linLength, b.tone.blackTight,
      b.fogDistStart, b.fogDistEnd, b.fogIntensity, b.fogRgb[0], b.fogRgb[1], b.fogRgb[2]};
  std::copy(now, now + kTracked, v);
}
void trackStart(const rprm::Block& from, const rprm::Block& to) {
  sTrack = Track{};
  trackRead(from, sTrack.first);
  trackRead(to, sTrack.end);
  std::copy(sTrack.first, sTrack.first + kTracked, sTrack.last);
}
void track(bool done) {
  float v[kTracked];
  const rprm::Block& b = rprm::live();
  trackRead(b, v);
  sTrack.frames++;
  for (int i = 0; i < kTracked; i++) {
    const float way = std::fabs(sTrack.end[i] - sTrack.first[i]);
    sTrack.most = way > 1e-4f ? std::fmax(sTrack.most, std::fabs(v[i] - sTrack.last[i]) / way) : sTrack.most;
    sTrack.last[i] = v[i];
  }
  sTrack.apart += rset::now().bounce != b.indirect || rset::now().stops != b.exposure ? 1 : 0;
  if (done) {
    const float one = 1.0f / float(std::max(sTrack.frames, 1));
    const char* how = sTrack.most > 1.5f * one || sTrack.apart != 0 ? "UNEVEN" : sTrack.most > 0.0f ? "even" : "unmeasured";
    std::printf("[subparams] blend %s %s: biggest step %.4f of the way, a frame's share %.4f, %d frames, the drawn set "
                "apart from the live light in %d\n",
                sBlend.slot.c_str(), how, sTrack.most, one, sTrack.frames, sTrack.apart);
  }
}

// blendTo inside the loaded set. false: not possible here (no render params for it), nothing done
bool changeLive(const std::string& slot, float ms, bool battle, int ease) {
  const rprm::Room& r = rprm::room();
  if (!rprm::blendNew() || !r.ok || r.name != rset::now().name) {
    return false;
  }
  const std::string before = rprm::target();
  const std::string want = rprm::categoryIndex(slot) >= 0 ? slot : std::string("default"); // (an unknown name: the set)
  const bool running = rprm::blending();
  if (want == before && !running) {
    return true; // (there already: at rest nothing happens)
  }
  if (want == before) {
    rprm::finish(); // (asked again on the way: at its end now)
  } else {
    sPrev = before;
    sNow = want;
    rset::change(root(), want, ms / 1000.0f, ease);
    trackStart(rprm::live(), rprm::ends());
  }
  settle(battle, placeProbes() || !rprm::blending());
  RLOG("sub params: %s over %.0f ms ease %d (%s, before %s%s)", want.c_str(), ms, ease, battle ? "battle" : "field",
       before.c_str(), running ? ", which was still on its way" : "");
  std::printf("[subparams] blend %s over %.0f ms starts at frame %u\n", want.c_str(), double(ms), sStatFrame);
  sBlend.on = rprm::blending();
  if (sBlend.on) {
    sBlend.live = true;
    sBlend.slot = want;
    sBlend.battle = battle;
    sBlend.t0 = nowMs();
    sBlend.ms = ms;
    shot(want, "before");
  }
  return true;
}

// the light to a slot over ms; hold: the field room keeps the slot through its reloads (an event's change; a house's
// door doesn't hold its own, the house he's in finds it again)
void blendTo(const std::string& slotIn, float ms, int ease = 0, bool hold = true) {
  const std::string slot = slotIn.empty() ? "default" : slotIn;
  if (!mapsOn() || root().empty()) {
    return;
  }
  const bool battle = sInBattleStage;
  if (!battle && (sRoom == nullptr || !sRoomModel)) {
    return;
  }
  if (!battle && hold) {
    sHeldRoom = sRoom->remake;
    sHeldSlot = slot;
  }
  if (changeLive(slot, ms, battle, ease)) {
    return;
  }
  const rset::Set from = rset::now();
  sPrev = sNow;
  sNow = slot;
  if (battle) {
    const std::string set = from.name;
    if (set.empty() || !rset::read(root(), set)) {
      return;
    }
    if (slot != "default") {
      rset::slot(root(), slot);
    }
  } else {
    fieldReload();
  }
  RLOG("sub params: %s over %.0f ms (%s, before %s)", slot.c_str(), ms, battle ? "battle" : "field", sPrev.c_str());
  std::printf("[subparams] blend %s over %.0f ms starts at frame %u\n", slot.c_str(), double(ms), sStatFrame);
  if (ms <= 0.0f) {
    sBlend.on = false;
    if (battle) {
      relight(true);
    }
    return;
  }
  sBlend.on = true;
  sBlend.live = false;
  sBlend.slot = slot;
  shot(slot, "before");
  sBlend.battle = battle;
  sBlend.from = from;
  sBlend.to = rset::now();
  sBlend.t0 = nowMs();
  sBlend.ms = ms;
  rset::put(from);
  relight(battle);
}

void blendTick() {
  if (!sBlend.on) {
    return;
  }
  if (sBlend.battle != sInBattleStage) { // (the battle began or ended under it: its end state stands)
    sBlend.on = false;
    return;
  }
  if (sBlend.live) {
    if (!rprm::blending()) { // (the room's light loaded again under it: already at its end)
      sBlend.on = false;
      return;
    }
    if (portIsPaused() || winCheck()) {
      return;
    }
    rprm::tick(1.0f);
    const bool done = !rprm::blending();
    settle(sBlend.battle, placeProbes() || done);
    if (envOn("TTYD_REMAKE_SUBPARAMS_LOG")) {
      track(done);
    }
    if (done) {
      sBlend.on = false;
      std::printf("[subparams] blend %s done after %.0f ms (frame %u)\n", sBlend.slot.c_str(),
                  double(nowMs() - sBlend.t0), sStatFrame);
      shot(sBlend.slot, "after");
    }
    return;
  }
  const float u = std::clamp((nowMs() - sBlend.t0) / sBlend.ms, 0.0f, 1.0f);
  const float t = u; // (the remake's ease 0: straight)
  rset::put(mixLook(sBlend.from, sBlend.to, t));
  relight(sBlend.battle);
  if (u >= 1.0f) {
    sBlend.on = false;
    std::printf("[subparams] blend %s done after %.0f ms (frame %u)\n", sBlend.slot.c_str(),
                double(nowMs() - sBlend.t0), sStatFrame);
    shot(sBlend.slot, "after");
    if (!sBlend.battle && sRoom != nullptr) {
      roomLightFit(sRoom->rotY);
    }
  }
}

// a placed record's fade clip in ms by the remake's frame (the clip whose name marks it as the fade), -1 none
float recordFadeMs(const char* record) {
  const float frameMs = portRemakeSubFrameMs();
  if (record == nullptr || frameMs <= 0.0f) {
    return -1.0f;
  }
  for (const Dispos& d : sDispos) {
    if (d.record != record) {
      continue;
    }
    Model* m = modelFor(d.model, "", true);
    if (m == nullptr) {
      return -1.0f;
    }
    for (const auto& kv : m->animByName) {
      if (kv.first.find(portRemakeSubName(PORT_SUBNAME_FADE_CLIP)) != std::string::npos &&
          m->anims[size_t(kv.second)].frames > 0.0f) {
        return m->anims[size_t(kv.second)].frames * frameMs;
      }
    }
  }
  return -1.0f;
}

void stageTick() {
  if (!sInBattleStage || sSubStage.empty()) {
    sStageFor.clear();
    sStage.clear();
    return;
  }
  if (sSubStageNew || sStageFor != sSubStage) {
    if (!portRemakeSubSwitchReady()) {
      return; // (asked again next frame: the stage's set already loaded, its switches start once they are read)
    }
    sSubStageNew = false;
    sStageFor = sSubStage;
    PortSubSwitch buf[32];
    const int n = portRemakeSubSwitchStage(sSubStage.c_str(), buf, 32);
    sStage.assign(buf, buf + n);
    sStageNext = 0;
    sStage0 = nowMs();
    RLOG("sub params: battle stage %s, %d timed switch(es) from the player's scripts", sSubStage.c_str(), n);
  }
  while (sStageNext < sStage.size()) {
    const PortSubSwitch& s = sStage[sStageNext];
    const float at = s.atMs >= 0.0f ? s.atMs : PORT_SUBPARAMS_DEFAULT_DELAY_MS;
    if (nowMs() - sStage0 < at) {
      break;
    }
    sStageNext++;
    if (std::strcmp(s.slot, "?") != 0) {
      blendTo(s.slot, s.ms >= 0.0f ? s.ms : PORT_SUBPARAMS_DEFAULT_MS);
    }
  }
}

void laterTick() {
  const float now = nowMs();
  for (size_t i = 0; i < sLater.size();) {
    if (sRoom == nullptr || sLater[i].room != sRoom->remake) {
      sLater.erase(sLater.begin() + long(i)); // (Mario left the room)
    } else if (now >= sLater[i].due) {
      const Later l = sLater[i];
      sLater.erase(sLater.begin() + long(i));
      if (l.slot != sHeldSlot || sHeldRoom != sRoom->remake) {
        blendTo(l.slot, l.ms);
      }
    } else {
      i++;
    }
  }
}

// the houses of the room (port/remake_lightfade_math.h rlfade::DoorLights): which lamps are on and when the light goes to a
// house's slot and back, by the player's own door table (houseDoorTimes)
rlfade::DoorLights sHouseLight;
std::vector<rlfade::DoorTimes> sHouseTimes;
rlfade::RoomSlot sRoomSlot; // (the room's own light, for the way out)
bool sHousesNew = false;

void housesReset() { sHousesNew = true; }

int houseIndex(const char* state) {
  for (size_t i = 0; state != nullptr && i < sHouses.size(); i++) {
    if (sHouses[i].state == state) {
      return int(i);
    }
  }
  return -1;
}

// a house as its door names it: the back door's is the house's
std::string doorName(const std::string& state) {
  return state.size() > 5 && state.compare(state.size() - 5, 5, "_back") == 0 ? state.substr(0, state.size() - 5) : state;
}

void houseTick() {
  if (sRoom == nullptr || !sRoomModel || sInBattleStage || !mapsOn()) {
    return;
  }
  const std::string room = sRoom->remake;
  if (sHousesNew) {
    sHousesNew = false;
    sHouseTimes.clear();
    for (const HouseBox& h : sHouses) {
      const HouseDoorTimes& t = houseDoorTimes(room, h.state);
      rlfade::DoorTimes d;
      d.start = t.darken + t.reveal + t.bake1Wait + t.bake1Len; // (where the bake's second step begins)
      d.lampWait = t.lampWait, d.lampLen = t.lampLen, d.subWait = t.subWait, d.subLen = t.subLen;
      d.closeLampWait = t.closeLampWait, d.closeLampLen = t.closeLampLen;
      d.closeSubWait = t.closeSubWait, d.closeSubLen = t.closeSubLen;
      sHouseTimes.push_back(d);
    }
    sHouseLight.reset(int(sHouses.size()));
    sRoomSlot.outside();
  }
  if (sHouses.empty() || portIsPaused() || winCheck()) {
    return;
  }
  const char* in = houseInside();
  sHouseLight.step(houseIndex(in), in != nullptr ? -1 : houseIndex(houseNear()), sHouseTimes);
  for (const rlfade::DoorLights::Change& c : sHouseLight.take()) {
    const std::string& house = sHouses[size_t(c.house >= 0 ? c.house : c.from)].state;
    const std::string slot = housePlace(room, house);
    // (gor_01's inn: its room script's own floors change its light, portEvtRemakeSubHotel)
    const bool inn = room == "gor_01" && rtNameEq("#h026ad6e1b9e28fbd", house.c_str());
    RLOG("house light %s %s: %s over %d frames%s", room.c_str(), RK(house),
         c.house < 0 ? "back to the room's own" : slot.empty() ? "no slot of its own" : slot.c_str(), c.frames,
         inn ? " (left to its floors' switches)" : "");
    if (inn || slot.empty() || !rprm::blendNew()) {
      continue;
    }
    const float ms = float(c.frames) * 1000.0f / 60.0f;
    const std::string held = fieldSlot(room);
    if (c.house >= 0) {
      sRoomSlot.enter(held);
      blendTo(slot, ms, 0, false);
    } else {
      // (the light it had when he went in; held as before: by an event's switch only)
      const std::string own = sRoomSlot.leave();
      RLOG("house light %s: the room's own is %s", room.c_str(), own.c_str());
      blendTo(own, ms, 0, !held.empty());
    }
  }
}

bool housePlay(const std::string& house, rlamp::ObjectPlay& out) {
  const std::string room = sRoom != nullptr ? sRoom->remake : "";
  if (house.size() <= room.size() + 1 || house.compare(0, room.size(), room) != 0 || house[room.size()] != '_' ||
      sHousesNew || sHouseLight.count() != int(sHouses.size())) {
    return false;
  }
  const std::string name = doorName(house.substr(room.size() + 1));
  const rlfade::DoorLights::Lamps* best = nullptr;
  for (size_t i = 0; i < sHouses.size(); i++) {
    if (doorName(sHouses[i].state) == name) {
      const rlfade::DoorLights::Lamps& l = sHouseLight.lamps(int(i));
      best = best == nullptr || l.serial > best->serial || l.fading ? &l : best; // (of two doors, the last used)
    }
  }
  if (best == nullptr) {
    return false;
  }
  out.clip = room + "_" + name + (best->in ? "_C1" : "_C2");
  out.value = best->value;
  out.serial = best->serial;
  out.fading = best->fading;
  out.fade = best->fade;
  return true;
}

std::string fieldSlot(const std::string& room) {
  return !sHeldRoom.empty() && room == sHeldRoom ? sHeldSlot : std::string();
}
void roomSlotLoad(const std::string& slot) { sRoomSlot.load(slot); }
bool slotWaits(const std::string& held) { return sRoomSlot.waits(held); }

} // namespace subp

extern "C" {

void portRemake3dSubParams(const char* slot, float ms) { subp::blendTo(slot != nullptr ? slot : "", ms); }

const char* portRemake3dSubParamsPrev(void) { return subp::sPrev.c_str(); }

const char* portRemake3dBattleStage(void) { return sInBattleStage ? sSubStage.c_str() : ""; }

void portRemakeSubParamsField(const char* slot, float ms, const char* record) {
  const std::string s = slot == nullptr || *slot == '\0' ? "default" : slot;
  if (sInBattleStage || sRoom == nullptr) {
    return;
  }
  if (subp::sHeldRoom == sRoom->remake && subp::sHeldSlot == s && !(rprm::blendNew() && rprm::target() != s)) {
    // (the same slot again: nothing, or, with the change to it still on its way, its end now)
    if (rprm::blendNew() && subp::sBlend.on && subp::sBlend.live) {
      subp::blendTo(s, 0.0f);
    }
    return;
  }
  const float clip = subp::recordFadeMs(record);
  subp::blendTo(s, clip >= 0.0f ? clip : ms);
}

void portRemakeSubParamsFieldLater(const char* slot, float ms, float delayMs) {
  if (sRoom == nullptr || sInBattleStage) {
    return;
  }
  subp::sLater.push_back(subp::Later{sRoom->remake, slot != nullptr && *slot != '\0' ? slot : "default", ms,
                                     subp::nowMs() + delayMs});
}

void portRemakeSubParamsRoomLoad(void) {
  portRemake3dFinaleLoad();
  subp::sHeldRoom.clear();
  subp::sHeldSlot.clear();
  subp::sLater.clear();
  subp::sBlend.on = false;
  subp::sNow = subp::sPrev = "default";
  subp::sEyeRoom = nullptr;
}

void portRemake3dSubParamsEye(const float* eye) {
  using namespace subp;
  if (eye == nullptr || sRoom == nullptr || !sRoomModel || sInBattleStage || !sToRemakeOk || sBlend.on ||
      !mapsOn()) {
    return;
  }
  if (sEyeRoom != sRoom || sEyeRule < 0) {
    char slot[16] = "";
    sEyeRule = portRemakeSubEyeRule(sRoom->remake, slot, int(sizeof(slot)), &sEyeBase, &sEyeSpan);
    sEyeRoom = sRoom;
    sEyeSlot = slot;
    sEyeT = -1.0f;
    if (sEyeRule != 1) {
      return;
    }
    sEyeLo = rset::now();
    const std::string rest = rprm::target();
    if (!rset::slot(root(), sEyeSlot)) {
      sEyeRule = 0;
      return;
    }
    sEyeHi = rset::now();
    rset::put(sEyeLo);
    if (eyeParamsOn()) {
      rprm::toCategory(rest, 0.0f, 0); // (the render params back on the rest category too: the slot's read moved them)
    }
    RLOG("sub params: %s by the camera's height (%.2f + %.2f) from the player's scripts", sEyeSlot.c_str(), sEyeBase,
         sEyeSpan);
  }
  if (sEyeRule != 1) {
    return;
  }
  const float y = sToRemake[1][0] * eye[0] + sToRemake[1][1] * eye[1] + sToRemake[1][2] * eye[2] + sToRemake[1][3];
  const float t = std::clamp((y - sEyeBase) / sEyeSpan, 0.0f, 1.0f);
  const rset::Set& k = rset::now();
  const bool reloaded = k.fogNear != sEyeSet[0] || k.sunUp != sEyeSet[1];
  if (!reloaded && sEyeT >= 0.0f && std::fabs(t - sEyeT) < 0.005f) {
    return;
  }
  sEyeT = t;
  rset::put(mixLook(sEyeLo, sEyeHi, t));
  if (eyeParamsOn()) {
    rprm::direct(sEyeSlot, t, false); // (the render params' live block the same share of the way)
  }
  relight(false);
  sEyeSet[0] = rset::now().fogNear;
  sEyeSet[1] = rset::now().sunUp;
}

void portRemake3dSubParamsTick(void) {
  portRemake3dFinaleTick();
  seaTick(portIsPaused() || winCheck()); // (the moving sea's clock: remake_sea.inc)
  subp::houseTick();
  subp::laterTick();
  subp::stageTick();
  subp::blendTick();
}
