// A plan ("Plan your own") in a save file's own block (port/include/port/cardsave_pc.h): "plan=<id>:<places>", so the file
// has it wherever it is played. The block has about 2 KB for everything, so the ids are written from where their tables
// start: "<place>.<item>," in base 36, each after "" (the apworld's ids), "!" (Paper Cut's finds) or "=" (as it is).
#pragma once

#include "rando_gen.h"
#include "rando_pool.h"

#include <cstdint>
#include <string>

namespace ttyd_rando {

constexpr int64_t kPlanPlaces = 78780000, kPlanItems = 77772000, kPlanNear = 36 * 36 * 36;

inline std::string planBlockLine(const Plan& plan) {
  const auto number = [](int64_t v, int64_t base) {
    std::string out;
    const char* mark = "=";
    if (v >= base && v < base + kPlanNear) {
      v -= base;
      mark = "";
    } else if (v >= kFindBase && v < kFindBase + 0x10000) {
      v -= kFindBase;
      mark = "!";
    }
    uint64_t u = uint64_t(v);
    do {
      out.insert(out.begin(), "0123456789abcdefghijklmnopqrstuvwxyz"[u % 36]);
      u /= 36;
    } while (u != 0);
    return mark + out;
  };
  std::string t;
  for (const auto& [place, item] : plan) {
    t += (t.empty() ? "" : ",") + number(place, kPlanPlaces) + "." + number(item, kPlanItems);
  }
  return "plan=" + planId(plan) + ":" + t + "\n";
}

// the plan in a block's text: false when it has none, or not a whole one (its id tells)
inline bool planOfBlock(const std::string& block, Plan& out) {
  out.clear();
  const size_t line = block.find("\nplan=");
  if (line == std::string::npos) return false;
  const size_t end = block.find_first_of("\r\n", line + 1);
  const std::string t = block.substr(line + 6, end == std::string::npos ? std::string::npos : end - line - 6);
  if (t.size() < 12 || t[8] != ':') return false;
  size_t at = 9;
  const auto number = [&](int64_t base, int64_t& v) {
    if (at < t.size() && t[at] == '!') base = kFindBase, at++;
    else if (at < t.size() && t[at] == '=') base = 0, at++;
    const size_t from = at;
    for (v = 0; at < t.size() && at - from < 12; at++) {
      const char c = t[at];
      const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'z' ? c - 'a' + 10 : -1;
      if (d < 0) break;
      v = v * 36 + d;
    }
    v += base;
    return at > from;
  };
  while (at < t.size()) {
    int64_t place = 0, item = 0;
    if (!number(kPlanPlaces, place) || at >= t.size() || t[at++] != '.' || !number(kPlanItems, item)) return false;
    out.push_back({place, item});
    if (at < t.size() && t[at++] != ',') return false;
  }
  return !out.empty() && planId(out) == t.substr(0, 8);
}

} // namespace ttyd_rando
