// A permalink's text (docs/RANDOMIZER.md): "PC<n>-<settings>-<seed>", the settings as 7 hex digits (up to 13 once they
// need them: the finds from bit 33). n is the version of Paper Cut's open world's logic that places the seed
// (Options::pcLogic). "PC1-" is
// every link made up to 0.7.0, which named no version: logic 2, 0.7.0's. 0.7.0 takes "PC1-" only, so a link of a newer
// logic is refused there rather than giving other places. A classic seed has no such version: "PC1-", or "PC4-" with
// the common blocks (0.7.2, bit 51), which 0.7.1 says is from a newer Paper Cut.
#pragma once

#include "rando_gen.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace ttyd_rando {

constexpr int kLinkOldLogic = 2; // (what "PC1-" and settings with no version stand for)
constexpr int kLinkCommonVersion = 4;
constexpr uint64_t kLinkCodeBits = (uint64_t(1) << 52) - 1;
constexpr uint64_t kLinkCommon = uint64_t(1) << 51; // (the classic randomizer's common blocks)
constexpr uint64_t kLinkOpenWorld = uint64_t(1) << 5; // (ttyd_rando.cpp codeOf's bit)

struct Link {
  int logic = Options::kPcLogicVersion;
  uint64_t code = 0;
  std::string seed;
};

inline std::string linkText(int logic, uint64_t code, const std::string& seed) {
  const bool versioned = (code & kLinkOpenWorld) != 0 && logic > kLinkOldLogic;
  char head[40];
  std::snprintf(head, sizeof(head), "PC%d-%07llX-", versioned ? logic : (code & kLinkCommon) != 0 ? kLinkCommonVersion : 1, (unsigned long long)code);
  return head + seed;
}

// nullptr, or why it isn't one (in English: the callers translate)
inline const char* linkParse(const std::string& t, Link& out) {
  static const char* const kNot = "Not a permalink (they start with PC and a number, like PC1-).";
  size_t at = 2;
  int version = 0;
  if (t.compare(0, 2, "PC") != 0) return kNot;
  while (at < t.size() && at < 5 && t[at] >= '0' && t[at] <= '9') version = version * 10 + (t[at++] - '0');
  if (at == 2 || at >= t.size() || t[at] != '-' || version < 1) return kNot;
  const size_t from = at + 1, dash = t.find('-', from);
  if (dash == std::string::npos || dash - from < 7) return kNot;
  static const char* const kNewer = "This permalink is from a newer Paper Cut: update to play it.";
  if (version > Options::kPcLogicVersion && version != kLinkCommonVersion) return kNewer;
  if (dash - from > 13) return kNot;
  const std::string hex = t.substr(from, dash - from);
  if (hex.find_first_not_of("0123456789ABCDEFabcdef") != std::string::npos) {
    return "Not a permalink: its settings can't be read.";
  }
  const uint64_t code = std::strtoull(hex.c_str(), nullptr, 16);
  if (code > kLinkCodeBits || ((code & kLinkCommon) != 0 && version < kLinkCommonVersion)) return "Not a permalink: its settings can't be read.";
  if (version > Options::kPcLogicVersion && (code & kLinkOpenWorld) != 0) return kNewer;
  out.code = code;
  out.logic = (code & kLinkOpenWorld) == 0 ? Options::kPcLogicVersion : version == 1 ? kLinkOldLogic : version;
  out.seed = t.substr(dash + 1);
  return nullptr;
}

// A link typed or pasted has another one in its seed: two behind each other (a copied one added to the one that stood
// there), which would play as one long seed nobody else has. (A file made with such a seed keeps playing: linkParse.)
inline bool linkInSeed(const std::string& seed) {
  Link other;
  for (size_t at = seed.find("PC"); at != std::string::npos; at = seed.find("PC", at + 1)) {
    if (linkParse(seed.substr(at), other) == nullptr) return true;
  }
  return false;
}

} // namespace ttyd_rando
