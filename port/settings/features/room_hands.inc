// The finale's hands of shadow: a multiply over the HDR frame after everything the room draws, in the four rooms where
// the world goes dark. Three kinds of pixel, each toward a colour of the set's: what is far (or nothing at all) under
// hands that rise over the picture, the near part of the room under hands laid on it from above, and the figures,
// evenly, so that no hand crosses a face. The look is ours (port/remake_hands_math.h).
// Cost, those four scenes only, phones too: one full-screen pass, up to six picture reads a pixel; 4 MB of pictures,
// let go when no frame has asked for a while. Included by room_lamps.cpp in its namespace, after the darkness filter.

namespace {
constexpr const char* kHandsWgsl = R"(
struct Hands {
  row: array<vec4f, 4>,  // a pixel's clip point into the room: x, y, z, w
  view: vec4f,           // the viewport
  clip: vec4f,           // the depth range's near and span, 1 with far depth 0, -
  eye: vec4f,            // the eye in the room, the distance that is far
  far_a: vec4f,          // the far hands: how far they have come, across, length, 1 from above
  near_a: vec4f,         // the near ones: the same (over the picture), used where no floor hands are
  floor_a: vec4f,        // the floor's: how far, the way's x and z, the height it reaches
  floor_b: vec4f,        // their width, length; rows far, rows on the floor
  speed: vec4f,          // the slowest and fastest row: far, floor
  tint: vec4f,           // the room's colour, how much is on (0..1)
  tint_f: vec4f,         // the figures'
  tint_b: vec4f,         // the far part's
  frame: vec4f,          // the counter's turn through the moving picture (0..1), shape of the picture, -, -
};
@group(0) @binding(0) var<uniform> h: Hands;
@group(0) @binding(1) var depth: texture_2d<f32>;
@group(0) @binding(2) var gdepth: texture_depth_2d;
@group(0) @binding(3) var rows: texture_2d<f32>;
@group(0) @binding(4) var pics: texture_2d_array<f32>;
@group(0) @binding(5) var samp: sampler;

@vertex
fn vs_main(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {
  return vec4f(select(-1.0, 3.0, i == 1u), select(-1.0, 3.0, i == 2u), 0.0, 1.0);
}

fn row_speed(lo: f32, hi: f32, i: i32) -> f32 {
  return mix(lo, hi, fract(f32(i) * 0.618034));
}
fn picture(across: f32, t: f32, i: i32) -> f32 {
  let f = (i32(h.frame.x * 16.0) + i * 5) % 16 + select(0, 16, (i & 1) == 1);
  return textureSampleLevel(pics, samp, vec2f(across + f32(i) * 0.37, clamp(t, 0.004, 0.996)), f, 0.0).r;
}
fn shade(t: f32, pic: f32) -> f32 {
  return select(1.0 - pic * (1.0 - smoothstep(0.5, 0.95, t)), 0.0, t <= 0.0);
}
// hands over the picture (q: how far, across, length, from above), n rows
fn over(uv: vec2f, q: vec4f, n: i32) -> f32 {
  let along = select(1.0 - uv.y, uv.y, q.w > 0.5);
  var s = 0.0;
  for (var i = 0; i < n; i++) {
    let t = (q.x * row_speed(h.speed.x, h.speed.y, i) - along) / q.z - f32(i) * 0.14;
    s = max(s, shade(t, picture(uv.x * q.y * h.frame.y, t, i)));
  }
  return s;
}

@fragment
fn fs_hands(@builtin(position) pos: vec4f) -> @location(0) vec4f {
  let px = vec2i(pos.xy);
  let d = textureLoad(depth, px, 0).r;
  let uv = (pos.xy - h.view.xy) / h.view.zw;
  let c = vec4f(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, (d - h.clip.x) / h.clip.y, 1.0);
  let w = dot(h.row[3], c);
  let nothing = select(d >= 0.99999, d <= 0.00001, h.clip.z > 0.5) || abs(w) < 1e-9;
  let p = vec3f(dot(h.row[0], c), dot(h.row[1], c), dot(h.row[2], c)) / select(w, 1.0, nothing);
  if (nothing || length(p - h.eye.xyz) > h.eye.w) {
    return vec4f(mix(vec3f(1.0), h.tint_b.rgb, over(uv, h.far_a, i32(h.floor_b.z)) * h.tint.w), 1.0);
  }
  let id = u32(textureLoad(rows, px, 0).a * 255.0 + 0.001);
  let own = abs(textureLoad(gdepth, px, 0) - d) <= 1e-5;
  let who = own && (id == 14u || id == 15u);
  let n = i32(h.floor_b.w);
  let way = vec2f(h.floor_a.y, h.floor_a.z);
  let along = dot(p.xz, way);
  if (who) {
    var t = (h.floor_a.x - along) / h.floor_b.y;
    if (n == 0) {
      t = (h.near_a.x - 0.5) / h.near_a.z;
    }
    return vec4f(mix(vec3f(1.0), h.tint_f.rgb, smoothstep(0.0, 1.7, t) * h.tint.w), 1.0);
  }
  var s = 0.0;
  if (n == 0) {
    s = over(uv, h.near_a, i32(h.floor_b.z));
  } else if (p.y <= h.floor_a.w) {
    let across = dot(p.xz, vec2f(-way.y, way.x)) / h.floor_b.x;
    for (var i = 0; i < n; i++) {
      let t = (h.floor_a.x * row_speed(h.speed.z, h.speed.w, i) - along) / h.floor_b.y - f32(i) * 0.14;
      s = max(s, shade(t, picture(across, t, i)));
    }
  }
  return vec4f(mix(vec3f(1.0), h.tint.rgb, s * h.tint.w), 1.0);
}
)";

std::mutex sHandsMutex;
wgpu::BindGroupLayout sHandsLayout;
wgpu::ShaderModule sHandsModule;
wgpu::Sampler sHandsSampler;
wgpu::Texture sHandsTex;      // (render worker) the moving hands, both pictures' frames as layers
wgpu::TextureView sHandsTexV;
const void* sHandsOf = nullptr; // the pictures it holds
uint32_t sHandsUsed = 0;

void handsEnsure(const wgpu::Device& dev) {
  std::lock_guard lock{sHandsMutex};
  if (sHandsLayout) {
    return;
  }
  using wgpu::ShaderStage;
  using Tx = wgpu::TextureSampleType;
  using Dim = wgpu::TextureViewDimension;
  const wgpu::BindGroupLayoutEntry e[6] = {
      {.binding = 0, .visibility = ShaderStage::Fragment, .buffer = {.type = wgpu::BufferBindingType::Uniform}},
      {.binding = 1, .visibility = ShaderStage::Fragment, .texture = {.sampleType = Tx::UnfilterableFloat, .viewDimension = Dim::e2D}},
      {.binding = 2, .visibility = ShaderStage::Fragment, .texture = {.sampleType = Tx::Depth, .viewDimension = Dim::e2D}},
      {.binding = 3, .visibility = ShaderStage::Fragment, .texture = {.sampleType = Tx::UnfilterableFloat, .viewDimension = Dim::e2D}},
      {.binding = 4, .visibility = ShaderStage::Fragment, .texture = {.sampleType = Tx::Float, .viewDimension = Dim::e2DArray}},
      {.binding = 5, .visibility = ShaderStage::Fragment, .sampler = {.type = wgpu::SamplerBindingType::Filtering}},
  };
  const wgpu::BindGroupLayoutDescriptor ld{.label = "Remake hands", .entryCount = 6, .entries = e};
  sHandsLayout = dev.CreateBindGroupLayout(&ld);
  wgpu::ShaderSourceWGSL src{};
  src.code = kHandsWgsl;
  const wgpu::ShaderModuleDescriptor md{.nextInChain = &src, .label = "Remake hands"};
  sHandsModule = dev.CreateShaderModule(&md);
  const wgpu::SamplerDescriptor sd{.label = "Remake hands",
                                   .addressModeU = wgpu::AddressMode::Repeat,
                                   .addressModeV = wgpu::AddressMode::ClampToEdge,
                                   .magFilter = wgpu::FilterMode::Linear,
                                   .minFilter = wgpu::FilterMode::Linear};
  sHandsSampler = dev.CreateSampler(&sd);
}

wgpu::RenderPipeline handsBuild(const wgpu::Device& dev, const aurora::gfx::RenderTargetLayout&, int) {
  handsEnsure(dev);
  using BC = decltype(wgpu::BlendState::color);
  const BC mul{.operation = wgpu::BlendOperation::Add, .srcFactor = wgpu::BlendFactor::Dst, .dstFactor = wgpu::BlendFactor::Zero};
  const BC keep{.operation = wgpu::BlendOperation::Add, .srcFactor = wgpu::BlendFactor::Zero, .dstFactor = wgpu::BlendFactor::One};
  const wgpu::BlendState blend{.color = mul, .alpha = keep};
  const wgpu::ColorTargetState target{.format = kHdrFmt,
                                      .blend = &blend,
                                      .writeMask = wgpu::ColorWriteMask::Red | wgpu::ColorWriteMask::Green |
                                                   wgpu::ColorWriteMask::Blue};
  const wgpu::FragmentState fragment{.module = sHandsModule, .entryPoint = "fs_hands", .targetCount = 1, .targets = &target};
  const wgpu::PipelineLayoutDescriptor pld{.bindGroupLayoutCount = 1, .bindGroupLayouts = &sHandsLayout};
  const auto pl = dev.CreatePipelineLayout(&pld);
  const wgpu::RenderPipelineDescriptor desc{
      .label = "Remake hands",
      .layout = pl,
      .vertex = {.module = sHandsModule, .entryPoint = "vs_main"},
      .primitive = {.topology = wgpu::PrimitiveTopology::TriangleList},
      .multisample = {.count = 1, .mask = UINT32_MAX},
      .fragment = &fragment,
  };
  return dev.CreateRenderPipeline(&desc);
}
wpipe::Cache sHandsCache{"remake_hands", handsBuild};

struct HandsU {
  float v[16][4]{}; // (kHandsWgsl's Hands: its four rows first)
};

// (game thread, take()) this frame's numbers; proj the 3D camera's
void handsFill(Frame& f, const float proj[16]) {
  const rdef::Hands& in = f.hands;
  AuroraSceneView view;
  if (!in.on || in.pics == nullptr || !aurora_scene_view(&view) || view.viewport[2] < 1.0f || view.viewport[3] < 1.0f) {
    return;
  }
  M4 pm, inv;
  std::memcpy(pm.m, proj, sizeof pm.m);
  if (!rdm::inverse(pm, inv)) {
    return;
  }
  HandsU u;
  for (int c = 0; c < 4; c++) {
    for (int r = 0; r < 3; r++) {
      for (int k = 0; k < 4; k++) {
        u.v[r][c] += f.vr.m[r][k] * inv.m[k][c];
      }
    }
    u.v[3][c] = inv.m[3][c];
  }
  std::copy(view.viewport, view.viewport + 4, u.v[4]);
  const float span = view.depthRange[1] - view.depthRange[0];
  put4(u.v[5], view.depthRange[0], std::fabs(span) > 1e-6f ? span : 1.0f, view.reversedZ ? 1.0f : 0.0f, 0.0f);
  const V3 eye = in.fixedEye ? v3(in.eye[0], in.eye[1], in.eye[2]) : point(f.vr, v3(0.0f));
  put4(u.v[6], eye.x, eye.y, eye.z, in.split);
  put4(u.v[7], in.farP, std::max(in.farSize[0], 0.1f), rhand::farLength(in.farSize[1]), in.farTurned ? 1.0f : 0.0f);
  put4(u.v[8], in.nearP, std::max(in.nearSize[0], 0.1f), rhand::farLength(in.nearSize[1]), in.nearTurned ? 1.0f : 0.0f);
  const float a = in.floorAngle * 3.14159265f / 180.0f;
  put4(u.v[9], in.floorP, -std::sin(a), -std::cos(a), in.floorHeight);
  put4(u.v[10], std::max(in.floorSize[0], 0.1f), std::max(in.floorSize[1], 0.1f), float(std::clamp(in.farRows, 0, 3)),
       float(in.floorOn ? std::clamp(in.floorRows, 0, 3) : 0));
  put4(u.v[11], in.farSpeed[0], in.farSpeed[1], in.floorSpeed[0], in.floorSpeed[1]);
  put4(u.v[12], in.tint[0], in.tint[1], in.tint[2], 1.0f);
  put4(u.v[13], in.tintFigure[0], in.tintFigure[1], in.tintFigure[2], 0.0f);
  put4(u.v[14], in.tintFar[0], in.tintFar[1], in.tintFar[2], 0.0f);
  const float turn = in.steps > 0.0f ? in.counter / in.steps : 0.0f;
  put4(u.v[15], turn - std::floor(turn), view.viewport[2] / view.viewport[3] / (16.0f / 9.0f), 0.0f, 0.0f);
  f.handsU = aurora::gfx::push_uniform(reinterpret_cast<const uint8_t*>(&u), sizeof u);
}

void handsRelease(uint32_t frame) {
  if (sHandsTex && frame - sHandsUsed > 240u) {
    sHandsTex = {};
    sHandsTexV = {};
    sHandsOf = nullptr;
  }
}
} // namespace

void hands(const aurora::gfx::EncoderTaskContext& ctx, const wgpu::CommandEncoder& cmd, const wgpu::TextureView& hdr,
           const wgpu::TextureView& depth, const wgpu::TextureView& gdepth, const wgpu::TextureView& rows, const Frame* f) {
  const uint32_t now = aurora::gfx::current_frame();
  if (f == nullptr || f->handsU.size == 0 || !hdr || !depth || !gdepth || !rows) {
    handsRelease(now);
    return;
  }
  aurora::gfx::DrawContext dc{};
  dc.layout = darkLayout();
  const auto pipe = sHandsCache.get(dc);
  if (!pipe) {
    return;
  }
  sHandsUsed = now;
  const rdef::Hands& in = f->hands;
  if (sHandsOf != in.pics.get() || !sHandsTexV) {
    const uint32_t w = uint32_t(in.w), h = uint32_t(in.h), n = uint32_t(rhand::kFrames * 2);
    const wgpu::TextureDescriptor td{.label = "Remake hands",
                                     .usage = wgpu::TextureUsage::TextureBinding | wgpu::TextureUsage::CopyDst,
                                     .size = {w, h, n},
                                     .format = wgpu::TextureFormat::R8Unorm};
    sHandsTex = ctx.device.CreateTexture(&td);
    const wgpu::TexelCopyTextureInfo dst{.texture = sHandsTex};
    const wgpu::TexelCopyBufferLayout lay{.bytesPerRow = w, .rowsPerImage = h};
    const wgpu::Extent3D ext{w, h, n};
    ctx.device.GetQueue().WriteTexture(&dst, in.pics->data(), in.pics->size(), &lay, &ext);
    const wgpu::TextureViewDescriptor vd{.dimension = wgpu::TextureViewDimension::e2DArray};
    sHandsTexV = sHandsTex.CreateView(&vd);
    sHandsOf = in.pics.get();
  }
  const wgpu::BindGroupEntry e[6] = {
      {.binding = 0, .buffer = ctx.uniformBuffer, .offset = f->handsU.offset, .size = sizeof(HandsU)},
      {.binding = 1, .textureView = depth},
      {.binding = 2, .textureView = gdepth},
      {.binding = 3, .textureView = rows},
      {.binding = 4, .textureView = sHandsTexV},
      {.binding = 5, .sampler = sHandsSampler},
  };
  const wgpu::BindGroupDescriptor gd{.layout = sHandsLayout, .entryCount = 6, .entries = e};
  const wgpu::RenderPassColorAttachment ca{
      .view = hdr, .loadOp = wgpu::LoadOp::Load, .storeOp = wgpu::StoreOp::Store, .clearValue = {0, 0, 0, 0}};
  const wgpu::RenderPassDescriptor rp{.label = "Remake hands", .colorAttachmentCount = 1, .colorAttachments = &ca};
  const wgpu::RenderPassEncoder pass = cmd.BeginRenderPass(&rp);
  pass.SetPipeline(pipe);
  pass.SetBindGroup(0, ctx.device.CreateBindGroup(&gd), 0, nullptr);
  pass.Draw(3);
  pass.End();
}
