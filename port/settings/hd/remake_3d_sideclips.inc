// (included by remake_3d_chardraw.inc, before its C entry points) The few townspeople whose sheet isn't the same turned
// round (Luigi's L, an eye patch, a patch, a bag, a ring): the remake has each of their clips twice, the same movement
// with other pictures, one for the sheet as drawn and one for it mirrored. Which clip stands for which is read from the
// player's copy (port/remake_models.h: RtModelAlias.face). $TTYD_REMAKE_SIDECLIPS=0: the clip the name says, as before
namespace {

struct SideClips {
  std::unordered_map<std::string, std::string> right, left; // the clip for the sheet as drawn -> mirrored, and back
};
const std::unordered_map<std::string, SideClips>& sideClips() { // by model file
  static const std::unordered_map<std::string, SideClips> all = [] {
    std::unordered_map<std::string, SideClips> out;
    if (envOff("TTYD_REMAKE_SIDECLIPS")) {
      return out;
    }
    rtAliasSets(); // (the tables read)
    std::map<std::string, std::pair<const char*, int>> at; // model, entry, state, name and front or back -> the clip
    for (int pass = 0; pass < 2; pass++) {
      for (int i = 0; i < rtModelAliasCount(); i++) {
        const RtModelAlias* a = rtModelAliasAt(i);
        if (a == nullptr || a->file == nullptr || a->from == nullptr || a->to == nullptr || a->key == nullptr ||
            a->face < pass * 2 || a->face > pass * 2 + 1 || std::strcmp(a->family, "npc") != 0) {
          continue;
        }
        const std::string who = std::string(a->file) + "\n" + a->key + "\n" + (a->state != nullptr ? a->state : "") +
                                "\n" + a->from + "\n" + char('0' + (a->face & 1));
        if (pass == 0) {
          at.emplace(who, std::make_pair(a->to, i));
          continue;
        }
        const auto l = at.find(who);
        if (l == at.end() || std::strcmp(l->second.first, a->to) == 0) {
          continue;
        }
        SideClips& s = out[a->file];
        if (s.left.count(a->to) == 0 && s.right.emplace(l->second.first, a->to).second) {
          s.left.emplace(a->to, l->second.first);
        }
      }
    }
    for (const auto& [file, s] : out) {
      RLOG("side clips %s: %zu pairs", RK(file), s.right.size());
    }
    return out;
  }();
  return all;
}

const SideClips* sideClipsOf(const Model& m) {
  const auto& all = sideClips();
  if (all.empty()) {
    return nullptr;
  }
  const size_t cut = m.file.find_last_of("/\\");
  std::string stem = cut == std::string::npos ? m.file : m.file.substr(cut + 1);
  stem = stem.substr(0, stem.find_first_of(".#@%"));
  const auto it = all.find(stem);
  return it == all.end() ? nullptr : &it->second;
}

// the clip of the same movement for the sheet as it shows; a itself where it has no other
const Anim* sideClip(Model& m, const Anim* a, bool mirrored) {
  const SideClips* s = a != nullptr ? sideClipsOf(m) : nullptr;
  if (s == nullptr) {
    return a;
  }
  const auto& to = mirrored ? s->right : s->left;
  const auto it = to.find(a->name);
  const Anim* b = it == to.end() ? nullptr : animNamed(m, it->second.c_str());
  if (b != nullptr && envOn("TTYD_REMAKE_MODEL_LOG")) {
    static std::set<std::string> said;
    if (said.size() < 1024 && said.insert(m.file + "|" + a->name + (mirrored ? ">" : "<")).second) {
      RLOG("side clip %s: %s -> %s (%s)", RK(m.file), a->name.c_str(), b->name.c_str(), mirrored ? "mirrored" : "as drawn");
    }
  }
  return b != nullptr ? b : a;
}

// the sheet shows mirrored: the draw's matrix (turned rotY more) as the eye sees it
bool sheetMirrored(float (*matrix)[4], float rotY, float (*view)[4]) {
  Mtx t, w;
  PSMTXRotRad(t, 'y', rotY * 3.14159265f / 180.0f);
  PSMTXConcat(matrix, t, w);
  PSMTXConcat(view, w, w);
  return w[0][0] * w[1][1] - w[0][1] * w[1][0] < 0.0f;
}

// how a sheet drawn mirrored (or not) is seen in the end. A capture is seen on a paper form, which may show it mirrored
// (port/paper_side.h); in a form's first frame, not measured yet, as the character himself last showed
bool sideShown(const Model& m, bool mirrored) {
  static std::unordered_map<const Model*, bool> last;
  if (sideClipsOf(m) == nullptr) {
    return mirrored;
  }
  if (!sCapture) {
    last[&m] = mirrored;
    return mirrored;
  }
  if (static const bool off = envOff("TTYD_REMAKE_PAPERSIDE"); off) {
    return mirrored;
  }
  const auto it = last.find(&m);
  return mirrored != (sCaptureSide >= 0 ? sCaptureSide != 0 : it != last.end() && it->second);
}

// picture `name` is one only the clips for a mirrored sheet show: its letter is drawn turned already
bool sidePicture(const Model& m, const std::string& name) {
  const SideClips* s = sideClipsOf(m);
  if (s == nullptr) {
    return false;
  }
  static std::unordered_map<std::string, std::set<std::string>> known; // by model file
  auto it = known.find(m.file);
  if (it == known.end()) {
    std::set<std::string> left, right, own;
    for (const Anim& a : m.anims) {
      if (s->left.count(a.name) != 0) {
        right.insert(a.patTex.begin(), a.patTex.end());
      } else if (s->right.count(a.name) != 0) {
        left.insert(a.patTex.begin(), a.patTex.end());
      }
    }
    std::set_difference(right.begin(), right.end(), left.begin(), left.end(), std::inserter(own, own.end()));
    it = known.emplace(m.file, std::move(own)).first;
  }
  return it->second.count(name) != 0;
}

} // namespace
