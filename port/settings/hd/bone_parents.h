// The remake's skeletons: every walk from a bone up to its root ends (remake_3d.cpp, remake_layout.cpp).
#ifndef PORT_SETTINGS_HD_BONE_PARENTS_H
#define PORT_SETTINGS_HD_BONE_PARENTS_H

#include <cstddef>

// a damaged file's parent that isn't there, or that stands in a ring of parents, is none (-1); a whole file's stay
template <class Bones> void boneParentsEnd(Bones& bones) {
  for (std::size_t i = 0; i < bones.size(); i++) {
    std::size_t steps = 0;
    for (int b = int(i); b >= 0; b = bones[std::size_t(b)].parent) {
      int& parent = bones[std::size_t(b)].parent;
      if (parent >= int(bones.size()) || ++steps > bones.size()) {
        parent = -1;
      }
    }
  }
}

#endif
