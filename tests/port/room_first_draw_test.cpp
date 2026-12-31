// room_first_draw_test: a remake room's shapes and maps as the light first takes them (port/settings/features/
// room_deferred.cpp, the file itself: tex and offer) with little memory left: one its copy has no memory for is left out,
// asked for once, and leaves nothing half made; the others are lit as ever. No graphics card: nothing is sent to one, and
// what the file asks of the rest is unresolved but for what is here. (The copies' own rule: room_posed_test.cpp)
#include "../../port/settings/features/room_deferred.cpp"

#include <new>

static size_t sLimit = SIZE_MAX;
static int sRefused, sFailed;
void* operator new(size_t n) {
  if (n > sLimit) {
    sRefused++;
    throw std::bad_alloc();
  }
  if (void* p = std::malloc(n != 0 ? n : 1)) {
    return p;
  }
  throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { std::free(p); }

static void expect(bool ok, const char* what) {
  sFailed += !ok;
  std::printf("%s: %s\n", ok ? "ok" : "FAIL", what);
}

static uint32_t sFrame = 1;
static int sDevice; // (a device by its address alone: the light asks whether there is one and what it can)
namespace aurora::gfx {
wgpu::Device device() noexcept { return wgpu::Device(reinterpret_cast<WGPUDevice>(&sDevice)); }
uint32_t current_frame() noexcept { return sFrame; }
} // namespace aurora::gfx
// (its pipelines: made with the file's other objects, none of them ever built)
wpipe::Cache::Cache(const char* name, Build build) : mName(name), mBuild(build) {}
bool wpipe::Cache::settled(const aurora::gfx::DrawContext&, int) { return true; }
bool rcoat::pipelinesWarm() { return true; }
bool rlmp::pipelinesWarm() { return true; }
bool roomSsrWarm() { return true; }
extern "C" {
void wgpuDeviceAddRef(WGPUDevice) {}
void wgpuDeviceRelease(WGPUDevice) {}
WGPUBool wgpuDeviceHasFeature(WGPUDevice, WGPUFeatureName) { return 1; }
WGPUStatus wgpuDeviceGetLimits(WGPUDevice, WGPULimits* limits) {
  limits->maxSampledTexturesPerShaderStage = 64;
  return WGPUStatus_Success;
}
float portWidescreenScaleX(void) { return 1.0f; }
void portLogFlushSoon(void) {}
}

int main() {
  constexpr size_t kMany = 100000; // vertices: 7 MB of them, their positions alone 1.2 MB
  const std::vector<float> pos(kMany * 3, 1.0f);
  const std::vector<uint32_t> idx(kMany * 3, 2u);
  const std::vector<uint8_t> map(size_t(4) << 20, 9);
  const auto mapOf = [&](size_t bytes, int key) {
    rdef::TexDesc t;
    t.key = &map[size_t(key)];
    t.bytes = map.data();
    t.size = bytes;
    t.w = t.h = 64;
    return t;
  };
  const auto shape = [&](size_t nv, size_t ni) {
    rdef::MeshDesc m;
    m.key = &pos;
    m.pos = m.nrm = pos.data();
    m.nv = nv;
    m.idx = idx.data();
    m.ni = ni;
    return m;
  };
  rdef::Item item;
  item.a0 = 1;
  item.casts = true;

  expect(rdef::tex(mapOf(1024, 0)) == 1 && rdef::tex(mapOf(1024, 1)) == 2, "plenty of memory: each map its own number");
  expect(rdef::offer(shape(100, 300), false, item) && rdef::sG.meshes.size() == 1 && rdef::packet().draws.size() == 1,
         "... and a shape in the light");

  sLimit = size_t(1) << 20;
  bool any = false;
  for (int i = 0; i < 30; i++) { // (each frame it is drawn)
    sFrame++;
    any = rdef::tex(mapOf(map.size(), 2)) != 0 || any;
  }
  expect(!any && sRefused == 1 && rdef::sG.texs.size() == 2 && rdef::sG.texWaitBytes == 2048,
         "a map with no memory for it: left out, asked for once, nothing of it waits to be sent");
  expect(rdef::tex(mapOf(1024, 3)) == 3, "... the next one that fits has the next number");

  rdef::roomChanged(); // (the next room asks again)
  sRefused = 0;
  any = false;
  for (int i = 0; i < 30; i++) {
    sFrame++;
    any = rdef::offer(shape(kMany, 300), false, item) || any;
  }
  expect(!any && sRefused == 1 && rdef::sG.meshes.empty() && rdef::packet().draws.empty() && rdef::sG.casts.empty() &&
             rdef::sG.items.empty(),
         "a shape with no memory for it: left out, asked for once, no draw and no shadow of it");
  expect(rdef::offer(shape(200, 300), false, item) && rdef::packet().draws.size() == 1 && rdef::packet().draws[0].mesh == 2,
         "... the next one that fits is lit");

  // a posed one, whose vertices of this frame are there and whose own copy isn't: they are given back
  rdef::roomChanged();
  sFrame++;
  sRefused = 0;
  expect(!rdef::offer(shape(300, idx.size()), true, item) && sRefused == 1 && rdef::packet().dynVerts.empty() &&
             rdef::packet().draws.empty(),
         "a posed one: its vertices of the frame aren't left behind");
  expect(rdef::offer(shape(300, 300), true, item) && rdef::packet().draws.size() == 1 && rdef::packet().draws[0].dynOff == 0,
         "... the next one's are the frame's first");

  sLimit = SIZE_MAX;
  rdef::roomChanged();
  sFrame++;
  expect(rdef::tex(mapOf(map.size(), 2)) != 0 && rdef::offer(shape(kMany, 300), false, item), "memory again, another room: both are in");
  std::printf("%s\n", sFailed == 0 ? "room_first_draw_test: ok" : "room_first_draw_test: FAILED");
  std::fflush(stdout);
  std::_Exit(sFailed != 0); // (nothing of the rest is there to be put away)
}
