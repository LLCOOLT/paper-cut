// The remake room's water, for the ground effects (port/src/common/remake_ground_pc.c): every collision surface the
// player's files mark as water, the room's own and its placed objects', in a list of its own. Nothing walks on it
// and no other row's box reads it. Read and unpacked on a thread when the room is set (its files are the room's
// collision and each placed object's), looked up a few times a frame after.
//
// What a surface is made of: 10 and 99 are water and deep water, the numbers the walking collision tells water by
// (remake_collision_pc.c); any other marked surface only where its own name or its object's says so in a word (kWord).
// The rest are left out and said once, by their number.
// REMAKE_GAP(row 25): an object that moves keeps its surfaces where it rests; running water isn't told apart.
#include "ground.h"

} // extern "C" (C++ helpers below; reopened before the entry points)

#include "port/remake_ground_math.h"

namespace {

struct GroundFile {
  std::string path, object; // (object "": the room's own)
  float place[3][4];
  int index; // sDispos', -1 the room's
};
struct GroundJob {
  std::vector<GroundFile> files;
  rgnd::Surfaces water, floor;
  std::set<unsigned> unknown; // marked as water, of nothing known
  std::atomic<bool> stop{false}, done{false};
};
constexpr size_t kGroundTris = 120000; // ours: the most kept a room (5 MB); past it the farthest objects have none

std::shared_ptr<GroundJob> sGround;
std::vector<std::pair<std::shared_ptr<GroundJob>, std::future<void>>> sGroundJobs; // (running, or not yet let go)
std::string sGroundRoom;

// the words that say what a surface is, anywhere in its name (keys: port/remake_names.h rtNamePrefixIs)
int groundWord(const char* s) {
  static const rgnd::Word kWord[] = {{"#p50e5035a65b2eee6", 6, PORT_GROUND_FLOWERS},
                                     {"#pf3b651ef02e38d30", 5, PORT_GROUND_WHEAT},
                                     {"#p56f40668fbd7abf9", 6, PORT_GROUND_PUDDLE},
                                     {"#p8ab5d824f22002d6", 4, PORT_GROUND_SOAP}};
  for (; *s != '\0'; s++) {
    for (const rgnd::Word& w : kWord) {
      if (rgnd::startsWith(s, w)) {
        return w.value;
      }
    }
  }
  return -1;
}

void groundFaces(GroundJob& j, const GroundFile& f, const std::string& name, uint32_t kind, bool water,
                 const uint8_t* verts, uint32_t vcount, const uint8_t* faces, uint32_t fcount) {
  // (a tub's or a bowl's water isn't marked: its number and its own name say it, ours to read so)
  static const rgnd::Word kWater = {"#p938ab4b2f4fb10d0", 5, 0};
  if (!water && f.index >= 0 && (kind == 10 || kind == 99)) {
    for (const char* s = name.c_str(); *s != '\0' && !water; s++) {
      water = rgnd::startsWith(s, kWater);
    }
  }
  int surface = kind == 10 ? PORT_GROUND_WATER : kind == 99 ? PORT_GROUND_DEEP : -1;
  if (surface < 0) {
    surface = groundWord(name.c_str());
    if (surface < 0 && water) {
      surface = groundWord(f.object.c_str());
    }
    if (surface < 0 || (!water && surface != PORT_GROUND_PUDDLE)) {
      if (water) {
        j.unknown.insert(kind);
      }
      return;
    }
  }
  std::vector<rgnd::Tri>& out = water ? j.water.tris : j.floor.tris;
  for (uint32_t i = 0; i < fcount && j.water.tris.size() + j.floor.tris.size() < kGroundTris; i++) {
    rgnd::Tri t;
    t.surface = uint8_t(surface);
    t.object = int16_t(f.index);
    bool ok = true;
    for (int c = 0; c < 3 && ok; c++) {
      const uint32_t v = remakeCsbU32(faces + size_t(i) * 24 + size_t(c) * 4);
      ok = v < vcount;
      if (ok) {
        float p[3];
        std::memcpy(p, verts + size_t(v) * 12, sizeof p);
        for (int k = 0; k < 3; k++) {
          t.v[c][k] = f.place[k][0] * p[0] + f.place[k][1] * p[1] + f.place[k][2] * p[2] + f.place[k][3];
          ok = ok && std::isfinite(t.v[c][k]);
        }
      }
    }
    if (ok) {
      out.push_back(t);
    }
  }
}

// the room's file: one mesh, its faces in runs a node (port/remake_csb.h); a node's flags are 64 bits, bit 31 water
void groundRoomFile(GroundJob& j, const GroundFile& f, const std::vector<uint8_t>& d) {
  RemakeCsb c;
  if (!remakeCsbOpen(d.data(), d.size(), &c)) {
    return;
  }
  const size_t n = c.nodes, base = c.header + 8;
  for (size_t i = 0; i < n; i++) {
    const uint32_t name = remakeCsbU32(&d[base + 4 * i]), f0 = remakeCsbU32(&d[base + 4 * (n + i)]);
    const uint32_t f1 = i + 1 < n ? remakeCsbU32(&d[base + 4 * (n + i + 1)]) : c.fcount;
    const uint32_t kind = remakeCsbU32(&d[base + 4 * (5 * n + i)]);
    const bool water = (remakeCsbU32(&d[base + 12 * n + 8 * i]) >> 31) != 0;
    if (f0 >= f1 || f1 > c.fcount || name >= c.namesSize) {
      continue;
    }
    const char* s = reinterpret_cast<const char*>(&d[c.names + name]);
    groundFaces(j, f, std::string(s, strnlen(s, c.namesSize - name)), kind, water, c.verts, c.vcount,
                c.faces + size_t(f0) * 24, f1 - f0);
  }
}

// a placed object's: an empty mesh, then one mesh a bone with its flags and number (remake_collision_pc.c
// rcolParsePlaced tells the layout)
void groundObjectFile(GroundJob& j, const GroundFile& f, const std::vector<uint8_t>& d) {
  static const char kMark[] = "DEADBEEF";
  const auto it = std::search(d.begin(), d.end(), kMark, kMark + 8);
  size_t p = size_t(it - d.begin());
  if (p + 0x88 > d.size()) {
    return;
  }
  p += 0x88 + size_t(remakeCsbU32(&d[p + 0x44])) * 12 + size_t(remakeCsbU32(&d[p + 0x48])) * 24;
  if (p + 36 > d.size()) {
    return;
  }
  const uint32_t subs = remakeCsbU32(&d[p + 8]);
  p += 36;
  for (uint32_t s = 0; s < subs && p + 24 + 0x88 <= d.size(); s++) {
    const uint32_t flags = remakeCsbU32(&d[p + 8]), kind = remakeCsbU32(&d[p + 16]);
    const uint8_t* rec = &d[p + 24];
    const uint32_t vc = remakeCsbU32(rec + 0x44), fc = remakeCsbU32(rec + 0x48);
    const size_t at = p + 24 + 0x88;
    if (uint64_t(vc) * 12 + uint64_t(fc) * 24 > d.size() - at) {
      return;
    }
    const char* nm = reinterpret_cast<const char*>(rec);
    p = at + size_t(vc) * 12 + size_t(fc) * 24;
    groundFaces(j, f, std::string(nm, strnlen(nm, 64)), kind, (flags >> 31) != 0, rec + 0x88, vc,
                rec + 0x88 + size_t(vc) * 12, fc);
  }
}

void groundRead(GroundJob& j) {
  for (const GroundFile& f : j.files) {
    std::vector<uint8_t> d;
    if (j.stop) {
      break;
    }
    if (!rtex::exists(f.path) || !rtex::readFile(f.path, d) || d.empty()) {
      continue; // (an object nobody bumps into has none)
    }
    if (f.index < 0) {
      groundRoomFile(j, f, d);
    } else {
      groundObjectFile(j, f, d);
    }
  }
  if (!j.stop) {
    j.water.build();
    j.floor.build();
  }
  j.done.store(true, std::memory_order_release);
}

void groundStart() {
  auto j = std::make_shared<GroundJob>();
  float a[5] = {sRoom->scale, sRoom->tx, sRoom->ty, sRoom->tz, sRoom->rotY};
  if (const char* e = envGet("TTYD_REMAKE_MAP_FIT"); e != nullptr) {
    std::sscanf(e, "%f %f %f %f %f", &a[0], &a[1], &a[2], &a[3], &a[4]);
  }
  Mtx room, t;
  PSMTXTrans(room, a[1], a[2], a[3]);
  PSMTXRotRad(t, 'y', a[4] * 3.14159265f / 180.0f);
  PSMTXConcat(room, t, room);
  PSMTXScale(t, a[0], a[0], a[0]);
  PSMTXConcat(room, t, room);
  GroundFile f;
  f.path = (fs::path(root()) / "map" / "field" / (std::string(sRoom->remake) + ".csb.zst")).string();
  f.index = -1;
  std::memcpy(f.place, room, sizeof f.place);
  j->files.push_back(f);
  for (size_t i = 0; i < sDispos.size() && i < 32000; i++) {
    const Dispos& d = sDispos[i];
    if (d.model.empty() || !d.attach.empty()) {
      continue; // (one that hangs on another's bone has no place of its own here)
    }
    const float one[3] = {1.0f, 1.0f, 1.0f};
    const float rad[3] = {d.rot[0] * 3.14159265f / 180.0f, d.rot[1] * 3.14159265f / 180.0f,
                          d.rot[2] * 3.14159265f / 180.0f};
    Mtx local, place;
    eulerMtx(one, rad, d.pos, local);
    PSMTXConcat(room, local, place);
    const std::string model = rtNameOf(d.model.c_str());
    f.path = (fs::path(root()) / (model + ".csb.zst")).string();
    f.object = model.substr(model.rfind('/') + 1);
    f.index = int(i);
    std::memcpy(f.place, place, sizeof f.place);
    j->files.push_back(f);
  }
  sGround = j;
  sGroundJobs.emplace_back(j, std::async(std::launch::async, [j] { groundRead(*j); }));
}

} // namespace

extern "C" {

float portRemake3dGroundUnit(void) {
  return portRemake3dRoomActive() != 0 && sRoom != nullptr ? roomScale() : 0.0f;
}

int portRemake3dGroundReady(void) {
  for (size_t i = 0; i < sGroundJobs.size();) {
    if (sGroundJobs[i].first->done.load(std::memory_order_acquire)) {
      sGroundJobs.erase(sGroundJobs.begin() + std::ptrdiff_t(i));
    } else {
      i++;
    }
  }
  if (portRemake3dRoomActive() == 0 || sRoom == nullptr || root().empty()) {
    return 0;
  }
  const std::string room = sRoomName + "/" + sDisposRoom + "/" + std::to_string(sDispos.size());
  if (room != sGroundRoom) {
    if (sGround) {
      sGround->stop = true; // (the last room's, if it still reads)
    }
    sGround.reset();
    sGroundRoom = room;
    groundStart();
  }
  static const GroundJob* told = nullptr;
  if (!sGround->done.load(std::memory_order_acquire)) {
    told = nullptr;
    return 0;
  }
  if (told != sGround.get()) {
    told = sGround.get();
    std::string un;
    for (unsigned k : sGround->unknown) {
      un += " " + std::to_string(k);
    }
    RLOG("ground: %s, %zu faces of water, %zu of patches from %zu files%s%s", sRoomName.c_str(),
         sGround->water.tris.size(), sGround->floor.tris.size(), sGround->files.size(),
         un.empty() ? "" : "; marked as water, not known:", un.c_str());
  }
  return 1;
}

int portRemake3dGroundAt(int water, float x, float z, float y0, float y1, PortGroundHit* out) {
  if (!sGround || !sGround->done.load(std::memory_order_acquire)) {
    return 0;
  }
  const auto shown = [](int object) {
    if (object < 0) {
      return true;
    }
    if (size_t(object) >= sDispos.size()) {
      return false;
    }
    const Dispos& d = sDispos[size_t(object)];
    return !d.stateHidden && (!d.scripted || d.evtOnly || d.followed);
  };
  static std::string name;
  const rgnd::Tri* t = (water != 0 ? sGround->water : sGround->floor).at(x, z, y0, y1, out->y, shown);
  if (t == nullptr) {
    return 0;
  }
  out->surface = t->surface;
  name.clear();
  for (const GroundFile& f : sGround->files) {
    if (f.index == int(t->object)) {
      name = f.object;
      break;
    }
  }
  out->object = name.c_str();
  return 1;
}
