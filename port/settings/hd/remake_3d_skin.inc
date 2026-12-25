// (included by remake_3d_chardraw.inc) what draws a posed character apart from drawModel needs of it
namespace {

// a smoothly skinned shape's vertices in the model's space, posed as drawModel's own skin() poses them
void skinPosed(const Model& m, const Shape& s, const std::vector<std::array<float, 12>>& world, std::vector<float>& out) {
  std::vector<std::array<float, 12>> bone(m.mtxBone.size());
  std::vector<bool> has(m.mtxBone.size(), false);
  for (size_t i = 0; i < m.mtxBone.size(); i++) {
    const int b = m.mtxBone[i];
    if (b >= 0 && size_t(b) < world.size() && size_t(b) < m.invBind.size()) {
      Mtx w, ib, k;
      std::memcpy(w, world[size_t(b)].data(), sizeof(Mtx));
      std::memcpy(ib, m.invBind[size_t(b)].data(), sizeof(Mtx));
      PSMTXConcat(w, ib, k);
      std::memcpy(bone[i].data(), k, sizeof(Mtx));
      has[i] = true;
    }
  }
  const size_t n = s.pos.size() / 3;
  out.resize(n * 3);
  for (size_t v = 0; v < n; v++) {
    float k[12] = {}, kept = 0.0f;
    for (size_t j = 0; j < 4; j++) {
      const float wt = s.bw[v * 4 + j];
      const size_t mi = s.bi[v * 4 + j];
      if (wt > 0.0f && mi < has.size() && has[mi]) {
        for (size_t e = 0; e < 12; e++) {
          k[e] += bone[mi][e] * wt;
        }
        kept += wt;
      }
    }
    if (kept <= 1e-4f) {
      k[0] = k[5] = k[10] = kept = 1.0f; // (no bone holds it: its rest)
    }
    const float* q = &s.pos[v * 3];
    for (size_t r = 0; r < 3; r++) {
      out[v * 3 + r] = (k[r * 4] * q[0] + k[r * 4 + 1] * q[1] + k[r * 4 + 2] * q[2] + k[r * 4 + 3]) / kept;
    }
  }
}

} // namespace
