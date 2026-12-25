// The golden Whacka Bump's picture (port/include/port/gold_bump.h): the linked remake's own icon of it, read from the
// player's folder and kept in memory only (one small picture), placed as the game places its icon (rtex::fitIcon, as
// the Remake icons set does). No setting of its own.
#include "../hd/hd_core.h"
#include "../hd/remake_icons.h"
#include "../hd/remake_tex.h"

#include "port/gold_bump.h"
#include "port/remake_music.h" // portRemakeFolderFile
#include "port/remake_names.h"

#include <cstdint>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

namespace {

constexpr const char* kName = "#hadaecb6720e6d176"; // its icon in the remake's icon set (a key: port/remake_names.h)
hd::Image sImage;

bool readImage(hd::Image& out) {
  char path[1400];
  std::vector<uint8_t> bytes;
  if (!portRemakeFolderFile(rtNameOf(rtex::kIconFile), path, sizeof(path)) || !rtex::readFile(path, bytes)) {
    return false;
  }
  for (const size_t at : rtex::findBntx(bytes.data(), bytes.size())) {
    rtex::Bntx b;
    std::string err;
    if (!rtex::parseBntx(bytes.data() + at, bytes.size() - at, b, err)) {
      continue;
    }
    for (const rtex::Texture& t : b.textures) {
      if (rtNameEq(kName, t.name.c_str())) {
        return rtex::decodeTexture(b, t, out, err);
      }
    }
  }
  return false;
}

} // namespace

extern "C" int portGoldBumpReadPicture(void) {
  sImage = {};
  try {
    if (!readImage(sImage)) {
      sImage = {};
    }
  } catch (const std::exception&) { // (a damaged file, no memory: the gold picture is drawn)
    sImage = {};
  }
  return sImage.px.empty() ? 0 : 1;
}

extern "C" int portGoldBumpFitPicture(const unsigned char* game, int gw, int gh, unsigned char* out, int outMax, int* w,
                                      int* h) {
  if (sImage.px.empty()) {
    return 0;
  }
  try {
    hd::Image g;
    g.resize(gw, gh);
    std::memcpy(g.px.data(), game, g.px.size());
    const hd::Image fit = rtex::fitIcon(g, sImage, rtex::iconScale(gw, gh));
    if (fit.px.empty() || fit.px.size() > size_t(outMax)) {
      return 0;
    }
    std::memcpy(out, fit.px.data(), fit.px.size());
    *w = fit.w;
    *h = fit.h;
    return 1;
  } catch (const std::exception&) {
    return 0;
  }
}
