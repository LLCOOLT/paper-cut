// Spring Jump ceilings (port/spring_ceiling.h): a room's roofs, read on the player's device from the linked remake's
// own collision for the room. Nothing measured from it is kept in the source: the rows this file uses are our own
// fits of each room's file to the GameCube room (remake_3d_rooms.inc).
//
// The rule (ours): the faces of a ceiling part that look straight down are grouped by part and height (to the
// nearest 10); a group makes one roof, the box around it, when it fills most of the box and is big enough to matter.
// spring_ceiling_pc.c leaves out the roofs beside a thing the GameCube game places at their height.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <future>
#include <map>
#include <string>
#include <vector>

#include "port/remake_collision_ceilings.h"
#include "port/remake_elf.h"
#include "port/remake_music.h"
#include "port/remake_names.h"
#include "port/spring_ceiling.h"

namespace {

// remake_3d_rooms.inc's rows, for their file and fit alone (what the drawer keeps, hides or swaps is dropped)
struct Swap {
  const char* part;
  const char* model;
  const char* tex;
  float scale, rotY, dy, dx, dz;
};
struct HideLink {
  const char* part;
  const char* bone;
};
struct Room {
  const char* map;
  const char* file;
  float fit[5];
  template <class... Rest>
  constexpr Room(const char* m, const char* f, float scale, float x, float y, float z, float turn, Rest...)
      : map(m), file(f), fit{scale, x, y, z, turn} {}
};
#define REMAKE_ROOM_HIDE 1
#define REMAKE_ROOM_CLAIMS 1
#define REMAKE_ROOM_SHOWS 1
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-const-variable"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "remake_3d_rooms.inc"

using Roofs = std::vector<PortSpringRoof>;
constexpr float kMinArea = 3000.0f; // (smaller ones are lintels and shelves: Mario slips past them)

const Room* rowOf(const char* map) {
  for (const Room& r : kRemakeRooms) {
    if (r.map[0] != '\0' && std::strcmp(r.map, map) == 0) {
      return &r;
    }
  }
  return nullptr;
}

bool linked() {
  const char* root = std::getenv("TTYD_REMAKE_ROOT"); // ($TTYD_REMAKE_ROOT as the other readers take it)
  return (root != nullptr && root[0] != '\0') || portRemakeMusicFolder()[0] != '\0';
}

Roofs readRoofs(const std::string& file, const Room* row) {
  Roofs out;
  size_t size = 0;
  const int held = rtRemakeHoldLinkedRoot(1);
  void* data = rtRemakeReadFile(("map/field/" + file + ".csb.zst").c_str(), &size);
  if (held) {
    rtRemakeHoldLinkedRoot(0);
  }
  if (data == nullptr) {
    return out;
  }
  float* faces = nullptr;
  int* parts = nullptr;
  const int n = portRemakeColCeilings(static_cast<unsigned char*>(data), size, row->fit, &faces, &parts);
  for (int i = 0; i < n;) { // (a part's faces are together)
    int j = i;
    while (j < n && parts[j] == parts[i]) {
      j++;
    }
    PortSpringRoof found[64];
    const int k = portSpringRoofsOf(faces + i * 9, j - i, kMinArea, found, 64);
    out.insert(out.end(), found, found + k);
    i = j;
  }
  std::free(faces);
  std::free(parts);
  std::free(data);
  return out;
}

// the room's roofs, read on a thread from its load; taken by the first jump there
std::string sMap;
std::future<Roofs> sReading;
Roofs sRoofs;
int sLinked;

} // namespace

extern "C" int portSpringRoofsOf(const float* faces, int count, float minArea, PortSpringRoof* out, int cap) {
  struct Group {
    float x0, x1, z0, z1, area;
  };
  std::map<int, Group> groups; // (by height, in tens)
  for (int i = 0; i < count; i++) {
    const float* f = faces + i * 9;
    const float ax = f[3] - f[0], ay = f[4] - f[1], az = f[5] - f[2];
    const float bx = f[6] - f[0], by = f[7] - f[1], bz = f[8] - f[2];
    const float nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
    const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (!(len > 1e-6f) || ny > -0.95f * len) {
      continue; // (not a flat underside)
    }
    const int at = int(std::lround((f[1] + f[4] + f[7]) / 30.0f));
    Group& g = groups.try_emplace(at, Group{f[0], f[0], f[2], f[2], 0.0f}).first->second;
    for (int c = 0; c < 3; c++) {
      g.x0 = std::fmin(g.x0, f[c * 3]);
      g.x1 = std::fmax(g.x1, f[c * 3]);
      g.z0 = std::fmin(g.z0, f[c * 3 + 2]);
      g.z1 = std::fmax(g.z1, f[c * 3 + 2]);
    }
    g.area += -ny * 0.5f;
  }
  int n = 0;
  for (const auto& [at, g] : groups) {
    const float box = (g.x1 - g.x0) * (g.z1 - g.z0);
    if (box >= minArea && g.area >= 0.6f * box && n < cap) {
      out[n++] = {g.x0, g.x1, g.z0, g.z1, float(at) * 10.0f};
    }
  }
  return n;
}

extern "C" void portSpringRoofsLoad(const char* map) {
  if (sReading.valid()) {
    sReading.wait(); // (the last room's, never asked for)
    sReading = {};
  }
  sMap = map;
  sRoofs.clear();
  sLinked = linked();
  const Room* row = sLinked ? rowOf(map) : nullptr;
  if (row == nullptr) {
    return;
  }
  const std::string file = rtNameOf(row->file);
  if (!rtNameHasKey(file.c_str())) {
    sReading = std::async(std::launch::async, [file, row] { return readRoofs(file, row); });
  }
}

extern "C" int portSpringRoofs(const char* map, const PortSpringRoof** out) {
  if (sMap != map) {
    portSpringRoofsLoad(map); // (the setting was turned on in the room)
  }
  if (sReading.valid()) {
    sRoofs = sReading.get();
    std::printf("[spring ceiling] %s: %d roofs read from the linked remake\n", map, int(sRoofs.size()));
  }
  *out = sRoofs.data();
  return sLinked ? int(sRoofs.size()) : -1;
}

// $TTYD_SPRING_CEILING_CHECK=1: every room's roofs read once and counted (tests); a file path instead: written there
// too, one roof a line, for a comparison on the tester's own machine
extern "C" void portSpringRoofsCheck(void) {
  const char* to = std::getenv("TTYD_SPRING_CEILING_CHECK");
  if (to == nullptr || to[0] == '\0' || to[0] == '0' || !linked()) {
    return;
  }
  std::FILE* f = std::strcmp(to, "1") != 0 ? std::fopen(to, "w") : nullptr;
  int rooms = 0, roofs = 0;
  for (const Room& r : kRemakeRooms) {
    const std::string file = rtNameOf(r.file);
    if (r.map[0] == '\0' || rowOf(r.map) != &r || rtNameHasKey(file.c_str())) {
      continue;
    }
    const Roofs all = readRoofs(file, &r);
    rooms += !all.empty();
    roofs += int(all.size());
    for (const PortSpringRoof& p : all) {
      if (f != nullptr) {
        std::fprintf(f, "%s %.0f %.0f %.0f %.0f %.0f\n", r.map, p.x0, p.x1, p.z0, p.z1, p.y);
      }
    }
  }
  if (f != nullptr) {
    std::fclose(f);
  }
  std::printf("[spring ceiling] check: %d roofs in %d rooms read from the linked remake\n", roofs, rooms);
}
