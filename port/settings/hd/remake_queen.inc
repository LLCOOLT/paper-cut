// the Shadow Queen's true form (part of remake_3d.cpp). The GameCube's is three models, the coil (c_q_kage_b), the
// head (c_q_kage_f) and the hair (c_q_kage_h), each playing its own clips; the remake's is one model that holds all
// three and plays a clip for each of them at once, and a fourth that picks one of its seven faces. Drawn by the coil's
// clip alone, the hair lay flat in the air behind her, all seven faces showed at once, and the head turned with the
// coil. Now each GameCube part draws its own shapes of the remake's model by its own clip: the coil the body, the head
// the face and the crown, the hair the hair (hanging from the head as the head moves); the still of all of her
// (c_q_kage_m: the Tattle card, the ending's parade) all of it at once.
// $TTYD_REMAKE_QUEENPARTS=0 (tests): the coil's clip alone, as before
namespace queen {
enum Part { kNone, kBody, kHead, kHair, kAll };
Part partOf(const char* gc) {
  static const bool off = envOff("TTYD_REMAKE_QUEENPARTS");
  if (off || std::strncmp(gc, "c_q_kage_", 9) != 0 || gc[9] == '\0' || gc[10] != '\0') {
    return kNone;
  }
  return gc[9] == 'b' ? kBody : gc[9] == 'f' ? kHead : gc[9] == 'h' ? kHair : gc[9] == 'm' ? kAll : kNone;
}
// the coil as last drawn (the head and hair stand on it) and the head's clip (the hair hangs from it)
Mtx sBodyAt;
unsigned sBodyFrame = ~0u;
std::string sHeadClip;
float sHeadTime = 0.0f;
unsigned sHeadFrame = ~0u;

// the shape's part, by its name
Part shapePart(const std::string& n) {
  if (rtNamePrefixIs(n.c_str(), "#p19b15a8518073d5c", 4) || rtNamePrefixIs(n.c_str(), "#p4e8b5dd2e41e1104", 5)) {
    return kHead; // a face, the crown
  }
  return rtNamePrefixIs(n.c_str(), "#p58b6a5d875789a19", 4) ? kHair : kBody;
}

// the head clip's face: the model's clip of the same last name that moves no bone and only shows and hides
const Anim* faceOf(const Model& m, const std::string& head) {
  const size_t cut = head.rfind('_');
  if (cut == std::string::npos) {
    return nullptr;
  }
  for (const Anim& a : m.anims) {
    const size_t at = a.name.rfind('_');
    if (a.bones.empty() && !a.visBase.empty() && at != std::string::npos && a.name != head &&
        a.name.compare(at, std::string::npos, head, cut, std::string::npos) == 0) {
      return &a;
    }
  }
  return nullptr;
}

// the part's own clip. The tables name one by its last name alone (a wait, a stop), which three of hers share: it came
// out as the head's for all three. The coil only ever waits (the GameCube's holds one pose, turned by the fight)
const Anim* own(const Model& m, Part part, const Anim* a) {
  if (a == nullptr || (part != kBody && part != kHair)) {
    return a;
  }
  const char* pre = part == kBody ? "#pbcf00fb709a1fec3" : "#pbd91f185de5c4d27";
  if (part == kHair && rtNamePrefixIs(a->name.c_str(), pre, 7)) {
    return a;
  }
  const size_t cut = a->name.rfind('_');
  if (part == kHair && cut != std::string::npos) {
    for (const Anim& o : m.anims) {
      const size_t at = o.name.rfind('_');
      if (rtNamePrefixIs(o.name.c_str(), pre, 7) && at == 6 &&
          o.name.compare(at, std::string::npos, a->name, cut, std::string::npos) == 0) {
        return &o;
      }
    }
  }
  const Anim* wait = animNamed(const_cast<Model&>(m), part == kBody ? "#hef8c9bb8316ffa10" : "#h94298348e52ed314");
  return wait != nullptr ? wait : a;
}

// after poseEval: the other parts' bones, the face, and only this part's shapes
void compose(Model& m, Part part, const Anim* a, float f, Pose& p, std::vector<std::array<float, 12>>& world) {
  const Anim* head = part == kHead ? a : nullptr;
  float headF = f;
  if (part == kHead && a != nullptr) {
    sHeadClip = a->name;
    sHeadTime = f;
    sHeadFrame = drawFrame();
  } else if (part == kHair || part == kAll) {
    head = part == kHair && drawFrame() - sHeadFrame <= 2 ? animNamed(m, sHeadClip.c_str()) : nullptr;
    headF = head != nullptr ? sHeadTime : 0.0f;
    if (head == nullptr) {
      head = animNamed(m, "#hd0769ac1d66813a3");
    }
    if (head != nullptr) {
      boneTracks(*head, headF, p);
    }
    const Anim* hair = part == kHair ? a : animNamed(m, "#h7510aaa9ec82a471");
    if (hair != nullptr) {
      boneTracks(*hair, f, p); // (over the head's: its own strands)
    }
    poseWorld(m, p, world);
  }
  const Anim* face = head != nullptr && part != kHair ? faceOf(m, head->name) : nullptr;
  if (face == nullptr && part != kHair) {
    face = faceOf(m, rtNameOf("#hd0769ac1d66813a3")); // (never all seven at once)
  }
  for (const Shape& s : m.shapes) {
    const Part own = shapePart(s.name);
    bool shown = part == kAll || own == part;
    if (shown && own == kHead && face != nullptr) {
      const std::string bone = s.name.substr(0, s.name.find("__"));
      for (const auto& vb : face->visBase) {
        if (vb.first >= 0 && m.bones[size_t(vb.first)].name == bone) {
          shown = vb.second;
        }
      }
      for (const auto& vc : face->visCurves) {
        if (vc.first >= 0 && m.bones[size_t(vc.first)].name == bone) {
          shown = vc.second.eval(headF) > 0.5f;
        }
      }
    }
    if (!shown) {
      p.vis[size_t(s.bone)] = false;
    }
  }
}
} // namespace queen
