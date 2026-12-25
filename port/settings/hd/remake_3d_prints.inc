// (included by remake_3d_grass.inc) the footprints in the snow: port/src/common/remake_prints_pc.c says where they are,
// the player's own six models (three pairs, left and right) are laid there. Each is a decal with a box of its own, so
// the renderer paints it onto the floor under it; where the decals aren't projected (the forward path) its own flat
// mesh lies a hair over the floor. At most 44 a frame, a box of a few hundred pixels each. The pictures have their
// toes toward -z. How large they lie is ours (the models are made a small fraction of a foot across).
// REMAKE_GAP(row 124): the snow isn't pressed in, the print is a picture.
} // namespace
#include "port/remake_prints.h"
namespace {

struct PrintModel {
  std::string path;
  Model* m = nullptr;
  Pose pose;
  std::vector<std::array<float, 12>> world;
  float wide = 0.0f; // the picture's side as the model has it, remake units
};
constexpr float kPrintWide[3] = {0.8f, 0.9f, 0.6f}; // ours: the picture's side a kind (A, B, C), remake units
PrintModel sPrintModels[6]; // kind x 2 + side
std::string sPrintRoom;     // the room they were asked for in
bool sPrintsOk = false;

bool printsRoom(const std::string& room) {
  return room.compare(0, 4, "bom_") == 0 || room == "tik_22";
}

// asked for once a room, on its first frame (the room still covered): none is read while it shows
bool printsLoaded() {
  if (sPrintRoom == sRoomName) {
    return sPrintsOk;
  }
  sPrintRoom = sRoomName;
  sPrintsOk = false;
  static const bool off = envOff("TTYD_REMAKE_PRINTS");
  if (off || !printsRoom(sRoomName)) {
    return false;
  }
  static const char* const kNames[6] = {"#ha35da34adbb02746", "#ha35dbd4adbb05374", "#h877f264acb5f119f",
                                        "#h877f3c4acb5f3701", "#h915a0d4ad14a2e64", "#h915a134ad14a3896"};
  sPrintsOk = true;
  for (int i = 0; i < 6; i++) {
    PrintModel& p = sPrintModels[i];
    p.path = std::string("mobj/bom/") + rtNameOf(kNames[i]);
    p.m = modelFor(p.path, "graphics/textures/common/default", true);
    sPrintsOk = sPrintsOk && p.m != nullptr;
  }
  RLOG("footprints: %s, %s", sRoomName.c_str(), sPrintsOk ? "ready" : "no models: the GameCube's");
  return sPrintsOk;
}

void printsDraw(Mtx view) {
  if (!printsLoaded() || portRemakePrintsHere() == 0) {
    return;
  }
  const float unit = roomScale();
  DrawOpts o;
  o.lit = !envOn("TTYD_REMAKE_UNLIT");
  o.cull = true;
  o.object = true;
  o.noCast = true;
  o.post = sRoomTint;
  bool posed[6] = {};
  for (int w = 0; w < PRINTS_WALKERS; w++) {
    int count = 0;
    unsigned frame = 0;
    const Print* list = portRemakePrintsList(w, &count, &frame);
    for (int i = 0; i < count; i++) {
      const Print& pr = list[i];
      const float shown = printShown(&pr, frame);
      if (shown <= 0.0f) {
        continue;
      }
      const int k = pr.kind * 2 + pr.side;
      PrintModel& pm = sPrintModels[k];
      pm.m = modelFor(pm.path, "graphics/textures/common/default", true); // (kept: asked for by this room)
      if (pm.m == nullptr) {
        continue;
      }
      if (!posed[k]) {
        posed[k] = true;
        poseEval(*pm.m, nullptr, 0.0f, pm.pose, pm.world);
        pm.wide = 0.0f;
        for (size_t b = 0; b < pm.m->bones.size() && b < pm.world.size(); b++) {
          if (pm.m->bones[b].decalN > 2) { // (its box: the bone's x scale times the box's own)
            const auto& bw = pm.world[b];
            pm.wide = std::sqrt(bw[0] * bw[0] + bw[4] * bw[4] + bw[8] * bw[8]) * std::fabs(pm.m->bones[b].decalP[1]);
          }
        }
        static std::set<int> told;
        if (told.insert(k).second) {
          RLOG("footprint %d: made %.3f units wide, laid %.2f", k, pm.wide, kPrintWide[pr.kind]);
        }
      }
      if (pm.wide <= 0.0f) {
        continue; // (no box: not a print as we know them)
      }
      const float grow = kPrintWide[pr.kind] / pm.wide;
      Mtx place, t;
      PSMTXTrans(place, pr.pos[0], pr.pos[1] + 0.1f * unit, pr.pos[2]); // (ours: that far over the floor)
      PSMTXRotRad(t, 'y', pr.yaw);
      PSMTXConcat(place, t, place);
      PSMTXScale(t, unit * grow, unit, unit * grow);
      PSMTXConcat(place, t, place);
      // its fade, on its material's own opacity (which both the projected and the flat drawing take)
      std::vector<float> was;
      was.reserve(pm.m->mats.size());
      for (auto& mt : pm.m->mats) {
        was.push_back(mt.cls.opacity);
        mt.cls.opacity *= shown;
      }
      o.tint.a = uint8_t(shown * 255.0f + 0.5f);
      drawModel(*pm.m, pm.pose, pm.world, place, o, view);
      for (size_t q = 0; q < was.size(); q++) {
        pm.m->mats[q].cls.opacity = was[q];
      }
    }
  }
}
