// remake_damage_test's lamps: the reader of a room's lamp file is its own (no header has it), so its file is a part of this
// one, with what the rest of that file calls left empty here.
#include "../../port/settings/hd/room_lamps.cpp"

// one made-up lamp file (remake_made.h) read in each of the ways the game does; true: all of it is there, as made
bool readLamps(const std::vector<uint8_t>& d) {
  std::vector<rlamp::Lamp> lamps;
  std::vector<rlamp::ObjScene> scenes;
  std::vector<rlamp::TableRec> table;
  std::string first;
  float sum = 0.0f;
  rlamp::readScenes(d, "", lamps, first);
  rlamp::readAllScenes(d, scenes);
  const int read = rlamp::readTable(d, table);
  for (const rlamp::ObjScene& s : scenes) {
    for (const rlamp::SceneLight& l : s.lights) {
      for (const rlamp::Curve& c : l.l.curves) {
        for (float frame : {-1.0f, 0.0f, 4.5f, 1e9f}) {
          sum += c.at(frame, false) + c.at(frame, true);
        }
      }
    }
  }
  return read == 1 && table.size() == 2 && table[1].name == "by_door" && lamps.size() == 2 && lamps[0].name == "torch" &&
         lamps[1].spot && lamps[0].strength == 3.0f && lamps[0].curves.size() == 2 && first == "day" && scenes.size() == 2 &&
         scenes[1].lights.size() == 2 && std::isfinite(sum);
}

// (never called: the readers above ask for none of it)
float rset::headroom() { return 1.0f; }
float rset::shownGx(float hdr) { return hdr; }
float rprm::lampScale() { return 1.0f; }
const rprm::Probes& rprm::probes() {
  static const Probes none;
  return none;
}
const rprm::Room& rprm::room() {
  static const Room none;
  return none;
}
extern "C" {
void portLogFlushSoon(void) {}
int portRemakeLampCap(void) { return 0; }
int portRemakeLvUpSpot(float*, float*) { return 0; }
int portLvupLampState(int*) { return 0; }
int portRemakePlayerPos(float*) { return 0; }
const char* rtNameKey(const char*, char out[20]) { return out[0] = '\0', out; }
u32 C_MTXInverse(const Mtx, Mtx) { return 0; }
void C_MTXMultVec(const Mtx, const Vec*, Vec*) {}
void C_MTXMultVecSR(const Mtx, const Vec*, Vec*) {}
void GXInitLightPos(GXLightObj*, f32, f32, f32) {}
void GXInitLightDir(GXLightObj*, f32, f32, f32) {}
void GXInitLightColor(GXLightObj*, GXColor) {}
void GXInitLightAttn(GXLightObj*, f32, f32, f32, f32, f32, f32) {}
void GXLoadLightObjImm(GXLightObj*, GXLightID) {}
}
