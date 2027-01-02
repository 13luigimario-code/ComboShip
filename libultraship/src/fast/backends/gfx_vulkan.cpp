// ComboShip: a Vulkan renderer backend for Fast3D (see gfx_vulkan.h).
//
// It follows the DirectX 11 backend's conventions, since Vulkan, like D3D, puts an image's first row at the top
// and depth in 0..1: GetClipParameters() is { z 0..1, no Y inversion }, and a negative-height viewport flips Y the
// way D3D's NDC does. The combiner shaders are OpenGL's (the same prism template, so they compute exactly the same
// colours), turned into Vulkan GLSL (locations, a push-constant block, descriptor bindings) and compiled with
// glslang at run time.
//
// Design, briefly:
// - Vulkan 1.3 with dynamic rendering (no render pass objects), synchronization2, extended dynamic state (depth
//   test/write/compare and depth bias are dynamic), push descriptors (VK_KHR_push_descriptor) for the six combiner
//   textures, and push constants for the per-draw values.
// - Fast3D issues draws immediately, so commands are recorded as they come: rendering begins lazily on the first
//   draw or clear into a framebuffer and ends at anything that can't happen inside it (uploads, copies, readbacks).
// - Two frames in flight. Replaced or deleted resources wait in a queue until the GPU is done with every submission
//   that could still use them.
// - Image layouts are tracked per image. Any framebuffer not being drawn into is kept ready to sample, which is what
//   lets the game's framebuffer be shown through ImGui and copied/sampled by later draws.
#include "ship/window/Window.h"
#ifdef ENABLE_VULKAN

#include "fast/backends/gfx_vulkan.h"

#include <volk.h>

#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 1
#define VMA_IMPLEMENTATION
#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <vk_mem_alloc.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <glslang/Public/ShaderLang.h>
#include <glslang/Public/ResourceLimits.h>
#include <SPIRV/GlslangToSpv.h>

#include <SDL2/SDL.h>
#include <SDL2/SDL_vulkan.h>
#include <imgui.h>
#include <imgui_impl_vulkan.h>
#include <prism/processor.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <regex>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "ship/Context.h"
#include "ship/resource/factory/ShaderFactory.h"
#include "ship/config/ConsoleVariable.h"
#include "fast/interpreter.h"

#ifdef _WIN32
// gfx_sdl2.cpp: the SDL window's Win32 handles (that file includes <windows.h>; this one doesn't).
bool LusSdlGetWin32Handles(SDL_Window* window, void** hwnd, void** hinstance);
#endif

namespace Fast {

// The OpenGL backend's combiner-formula helper and include loader (gfx_opengl.cpp), reused so both backends build
// the same shaders.
prism::ContextTypes* append_formula(prism::ContextTypes* _, prism::ContextTypes* a_arg, prism::ContextTypes* a_single,
                                    prism::ContextTypes* a_mult, prism::ContextTypes* a_mix,
                                    prism::ContextTypes* a_with_alpha, prism::ContextTypes* a_only_alpha,
                                    prism::ContextTypes* a_alpha, prism::ContextTypes* a_first_cycle);
std::optional<std::string> opengl_include_fs(const std::string& path);

namespace {

constexpr uint32_t kFramesInFlight = 2;
constexpr VkDeviceSize kVertexChunkSize = 4 * 1024 * 1024;
constexpr VkFormat kOffscreenColorFormat = VK_FORMAT_R8G8B8A8_UNORM;

#define VK_CHECK(expr)                                                                      \
    do {                                                                                    \
        VkResult vkCheckResult = (expr);                                                    \
        if (vkCheckResult != VK_SUCCESS) {                                                  \
            SPDLOG_ERROR("Vulkan: {} failed ({})", #expr, static_cast<int>(vkCheckResult)); \
        }                                                                                   \
    } while (0)

struct PushConstants {
    int32_t frame_count;
    float noise_scale;
    float prim_depth;
    int32_t texture_width[2];
    int32_t texture_height[2];
    int32_t texture_filtering[2];
};
static_assert(sizeof(PushConstants) == 36, "push constant layout must match the GLSL block");

struct BufferVk {
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    void* mapped = nullptr;
    VkDeviceSize size = 0;
};

struct ImageVk {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation alloc = nullptr;
    VkImageView view = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0;
    uint32_t height = 0;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    bool owned = true; // swapchain images belong to the swapchain
};

struct TextureVk {
    ImageVk img;
    bool linear = false;
    uint32_t cms = 0;
    uint32_t cmt = 0;
    uint16_t width = 0;
    uint16_t height = 0;
    int32_t filtering = FILTER_LINEAR;
    VkDescriptorSet imgui = VK_NULL_HANDLE;
    bool inUse = false;
};

struct FramebufferVk {
    uint32_t texId = 0; // its colour image (resolved, sampleable), a texture like any other
    ImageVk msaaColor;
    ImageVk depth;
    ImageVk depthResolve;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t msaa = 1;
    bool hasDepth = false;
};

struct ShaderProgramVulkan {
    VkShaderModule vs = VK_NULL_HANDLE;
    VkShaderModule fs = VK_NULL_HANDLE;
    uint8_t numInputs = 0;
    bool usedTextures[SHADER_MAX_TEXTURES] = {};
    uint8_t numFloats = 0;
    std::vector<uint8_t> attribSizes;
};

struct RtSlot {
    BufferVk vertices;  // the triangles, packed (host-visible)
    BufferVk instances; // the TLAS's instances: the scene, and the reflectors if any (host-visible)
    BufferVk scratch;   // build scratch (device)
    BufferVk blasBuf;
    BufferVk tlasBuf;
    VkAccelerationStructureKHR blas = VK_NULL_HANDLE;
    VkAccelerationStructureKHR tlas = VK_NULL_HANDLE;
    // Reflections (step 5): the reflecting surfaces, their own BLAS (instance mask 2), and per surface its normal,
    // reflectivity and kind (a storage buffer the shader reads by primitive index).
    BufferVk reflVertices;
    BufferVk reflParams;
    BufferVk materialVertices; // the material pass's triangles (step 6)
    BufferVk glowLights;       // the lights of glowing things
    BufferVk reflBlasBuf;
    VkAccelerationStructureKHR reflBlas = VK_NULL_HANDLE;
};

struct FrameVk {
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkSemaphore acquired = VK_NULL_HANDLE;
    uint64_t lastSerial = 0;
    std::vector<BufferVk> vertexChunks;
    size_t vertexChunk = 0;
    VkDeviceSize vertexOffset = 0;
    std::vector<RtSlot> rtSlots; // ComboShip (ray tracing): one per shadow pass recorded this frame
    size_t rtSlot = 0;
};

struct PipelineKey {
    ShaderProgramVulkan* prg;
    bool blend;
    VkFormat color;
    VkFormat depth;
    VkSampleCountFlagBits samples;
    bool operator<(const PipelineKey& o) const {
        return std::tie(prg, blend, color, depth, samples) < std::tie(o.prg, o.blend, o.color, o.depth, o.samples);
    }
};

VkSamplerAddressMode CmToVk(uint32_t val, bool mirrorClampSupported) {
    switch (val) {
        case G_TX_NOMIRROR | G_TX_CLAMP:
            return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        case G_TX_MIRROR | G_TX_WRAP:
            return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
        case G_TX_MIRROR | G_TX_CLAMP:
            return mirrorClampSupported ? VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE
                                        : VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
        case G_TX_NOMIRROR | G_TX_WRAP:
        default:
            return VK_SAMPLER_ADDRESS_MODE_REPEAT;
    }
}

// ---- Shaders -------------------------------------------------------------------------------------------------------

size_t sNumFloats = 0;

prism::ContextTypes* UpdateFloatsVk(prism::ContextTypes* _, prism::ContextTypes* num) {
    sNumFloats += std::get<int>(*num);
    return nullptr;
}

std::string LoadShaderSource(const CCFeatures& cc) {
    auto init = std::make_shared<Ship::ResourceInitData>();
    init->Type = (uint32_t)Ship::ResourceType::Shader;
    init->ByteOrder = Ship::Endianness::Native;
    init->Format = RESOURCE_FORMAT_BINARY;
    const char* shaderName = Fast::gfx_get_shader(cc.shader_id);
    std::string path = "shaders/opengl/default.shader.glsl";
    if (shaderName != nullptr) {
        path = std::string(shaderName) + ".glsl";
    }
    auto res = std::static_pointer_cast<Ship::Shader>(
        Ship::Context::GetRawInstance()->GetResourceManager()->LoadResource(path, true, init));
    if (res == nullptr) {
        SPDLOG_ERROR("Vulkan: failed to load shader {}, missing f3d.o2r?", path);
        return "";
    }
    return *static_cast<std::string*>(res->GetRawPointer());
}

std::string BuildFragmentGlsl(const CCFeatures& cc, bool srgbMode, bool threePoint) {
    prism::Processor processor;
    prism::ContextItems ctx = {
        { "VERTEX_SHADER", false },
        { "o_c", M_ARRAY(cc.c, int, 2, 2, 4) },
        { "o_alpha", cc.opt_alpha },
        { "o_fog", cc.opt_fog },
        { "o_texture_edge", cc.opt_texture_edge },
        { "o_noise", cc.opt_noise },
        { "o_2cyc", cc.opt_2cyc },
        { "o_alpha_threshold", cc.opt_alpha_threshold },
        { "o_invisible", cc.opt_invisible },
        { "o_grayscale", cc.opt_grayscale },
        { "o_prim_depth", cc.opt_prim_depth },
        { "o_textures", M_ARRAY(cc.usedTextures, bool, 2) },
        { "o_masks", M_ARRAY(cc.used_masks, bool, 2) },
        { "o_blend", M_ARRAY(cc.used_blend, bool, 2) },
        { "o_clamp", M_ARRAY(cc.clamp, bool, 2, 2) },
        { "o_inputs", cc.numInputs },
        { "o_do_mix", M_ARRAY(cc.do_mix, bool, 2, 2) },
        { "o_do_single", M_ARRAY(cc.do_single, bool, 2, 2) },
        { "o_do_multiply", M_ARRAY(cc.do_multiply, bool, 2, 2) },
        { "o_color_alpha_same", M_ARRAY(cc.color_alpha_same, bool, 2) },
        { "FILTER_THREE_POINT", FILTER_THREE_POINT },
        { "FILTER_LINEAR", FILTER_LINEAR },
        { "FILTER_NONE", FILTER_NONE },
        { "srgb_mode", srgbMode },
        { "SHADER_0", SHADER_0 },
        { "SHADER_INPUT_1", SHADER_INPUT_1 },
        { "SHADER_INPUT_2", SHADER_INPUT_2 },
        { "SHADER_INPUT_3", SHADER_INPUT_3 },
        { "SHADER_INPUT_4", SHADER_INPUT_4 },
        { "SHADER_INPUT_5", SHADER_INPUT_5 },
        { "SHADER_INPUT_6", SHADER_INPUT_6 },
        { "SHADER_INPUT_7", SHADER_INPUT_7 },
        { "SHADER_TEXEL0", SHADER_TEXEL0 },
        { "SHADER_TEXEL0A", SHADER_TEXEL0A },
        { "SHADER_TEXEL1", SHADER_TEXEL1 },
        { "SHADER_TEXEL1A", SHADER_TEXEL1A },
        { "SHADER_1", SHADER_1 },
        { "SHADER_COMBINED", SHADER_COMBINED },
        { "SHADER_NOISE", SHADER_NOISE },
        { "o_three_point_filtering", threePoint },
        { "append_formula", (InvokeFunc)append_formula },
        { "GLSL_VERSION", "#version 450" },
        { "attr", "in" },
        { "opengles", false },
        { "core_opengl", true },
        { "texture", "texture" },
        { "vOutColor", "vOutColor" },
    };
    processor.populate(ctx);
    processor.load(LoadShaderSource(cc));
    processor.bind_include_loader(opengl_include_fs);
    return processor.process();
}

std::string BuildVertexGlsl(const CCFeatures& cc) {
    sNumFloats = 4;
    prism::Processor processor;
    prism::ContextItems ctx = {
        { "VERTEX_SHADER", true },
        { "o_textures", M_ARRAY(cc.usedTextures, bool, 2) },
        { "o_clamp", M_ARRAY(cc.clamp, bool, 2, 2) },
        { "o_fog", cc.opt_fog },
        { "o_grayscale", cc.opt_grayscale },
        { "o_alpha", cc.opt_alpha },
        { "o_inputs", cc.numInputs },
        { "update_floats", (InvokeFunc)UpdateFloatsVk },
        { "GLSL_VERSION", "#version 450" },
        { "attr", "in" },
        { "out", "out" },
        { "opengles", false },
    };
    processor.populate(ctx);
    processor.load(LoadShaderSource(cc));
    processor.bind_include_loader(opengl_include_fs);
    return processor.process();
}

// OpenGL GLSL -> Vulkan GLSL: explicit locations for every global in/out (the vertex shader's outputs and the
// fragment shader's inputs come out of the template in the same order), descriptor bindings for the samplers, and
// the loose uniforms moved into a push-constant block (fragment stage only).
std::string ToVulkanGlsl(const std::string& src, bool vertex) {
    static const std::regex inOut(R"(^(\s*)(in|out)\s+(\w+)\s+(\w+)\s*;\s*$)");
    static const std::regex sampler(R"(^\s*uniform\s+sampler2D\s+(\w+)\s*;\s*$)");
    static const std::regex looseUniform(
        R"(^\s*uniform\s+(int|float)\s+(frame_count|noise_scale|prim_depth|texture_width|texture_height|texture_filtering)\s*(\[\s*2\s*\])?\s*;\s*$)");
    static const std::map<std::string, int> bindings = {
        { "uTex0", 0 },     { "uTex1", 1 },      { "uTexMask0", 2 },
        { "uTexMask1", 3 }, { "uTexBlend0", 4 }, { "uTexBlend1", 5 },
    };

    std::istringstream in(src);
    std::ostringstream out;
    std::string line;
    int depth = 0;
    int inLoc = 0;
    int outLoc = 0;
    while (std::getline(in, line)) {
        std::smatch m;
        const bool global = (depth == 0);
        const size_t firstChar = line.find_first_not_of(" \t");
        if (global && firstChar != std::string::npos && line.compare(firstChar, 8, "#version") == 0) {
            out << "#version 450\n";
            if (!vertex) {
                out << "layout(push_constant) uniform PushConstants {\n"
                       "    int frame_count;\n"
                       "    float noise_scale;\n"
                       "    float prim_depth;\n"
                       "    int texture_width[2];\n"
                       "    int texture_height[2];\n"
                       "    int texture_filtering[2];\n"
                       "} pc;\n"
                       "#define frame_count pc.frame_count\n"
                       "#define noise_scale pc.noise_scale\n"
                       "#define prim_depth pc.prim_depth\n"
                       "#define texture_width pc.texture_width\n"
                       "#define texture_height pc.texture_height\n"
                       "#define texture_filtering pc.texture_filtering\n";
            }
            continue;
        }
        if (global && std::regex_match(line, m, inOut)) {
            const bool isIn = (m[2] == "in");
            out << m[1] << "layout(location = " << (isIn ? inLoc++ : outLoc++) << ") " << m[2] << " " << m[3] << " "
                << m[4] << ";\n";
        } else if (global && std::regex_match(line, m, sampler)) {
            auto it = bindings.find(m[1]);
            out << "layout(set = 0, binding = " << (it != bindings.end() ? it->second : 0) << ") uniform sampler2D "
                << m[1] << ";\n";
        } else if (global && std::regex_match(line, looseUniform)) {
            // now in the push-constant block
        } else {
            out << line << "\n";
        }
        for (char c : line) {
            if (c == '{') {
                depth++;
            } else if (c == '}') {
                depth--;
            }
        }
    }
    return out.str();
}

bool sGlslangReady = false;

std::vector<uint32_t> CompileGlsl(const std::string& source, bool vertex) {
    if (!sGlslangReady) {
        glslang::InitializeProcess();
        sGlslangReady = true;
    }
    const EShLanguage stage = vertex ? EShLangVertex : EShLangFragment;
    const bool rayQuery = source.find("GL_EXT_ray_query") != std::string::npos;
    glslang::TShader shader(stage);
    const char* text = source.c_str();
    shader.setStrings(&text, 1);
    shader.setEnvInput(glslang::EShSourceGlsl, stage, glslang::EShClientVulkan, 100);
    shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_3);
    shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_6);
    const EShMessages messages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules);
    if (!shader.parse(GetDefaultResources(), rayQuery ? 460 : 450, false, messages)) {
        SPDLOG_ERROR("Vulkan: {} shader failed to compile:\n{}\n{}", vertex ? "vertex" : "fragment",
                     shader.getInfoLog(), source);
        return {};
    }
    glslang::TProgram program;
    program.addShader(&shader);
    if (!program.link(messages)) {
        SPDLOG_ERROR("Vulkan: shader failed to link: {}", program.getInfoLog());
        return {};
    }
    std::vector<uint32_t> spirv;
    glslang::GlslangToSpv(*program.getIntermediate(stage), spirv);
    return spirv;
}

// ComboShip (ray tracing, step 3): the shadow pass. A full-screen triangle; for each pixel of the opaque scene, its
// world position from the depth buffer (the inverse of the frame's view-projection), then one ray towards the light
// through the frame's captured triangles. A hit darkens the pixel (multiplied in by the blend state).
const char* kRtShadowVs = R"(#version 450
void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// The two lighting passes share their depth reading and reconstruction.
std::string RtCommonGlsl(bool msDepth) {
    std::string s = msDepth ? "layout(set = 0, binding = 1) uniform sampler2DMS uDepth;\n#define DEPTH_SIZE textureSize(uDepth)\n"
                            : "layout(set = 0, binding = 1) uniform sampler2D uDepth;\n#define DEPTH_SIZE textureSize(uDepth, 0)\n";
    s += R"(
layout(push_constant) uniform Push {
    mat4 invViewProj; // uploaded row-major from row-vector math: invViewProj * v here is v * M there
    vec4 light;       // xyz towards the light, w shadow darkness (0: no shadows)
    vec4 viewport;    // the 3D viewport in framebuffer pixels: x, y (top), width, height
    vec4 params;      // x: widescreen factor on clip x, y: AO strength (0: no AO), z: AO radius, w: AO rays
    vec4 extra;       // x: framebuffer pixels per pixel of the AO target, y: 1 if there are materials
} pc;

float DepthAt(ivec2 p) {
    p = clamp(p, ivec2(0), DEPTH_SIZE - 1);
    return texelFetch(uDepth, p, 0).r;
}

vec3 Unproject(vec2 frag, float ndcZ) {
    float x = ((frag.x - pc.viewport.x) / pc.viewport.z) * 2.0 - 1.0;
    float y = 1.0 - ((frag.y - pc.viewport.y) / pc.viewport.w) * 2.0;
    vec4 w = pc.invViewProj * vec4(x / pc.params.x, y, ndcZ, 1.0);
    return w.xyz / w.w;
}

vec3 PosAt(ivec2 p) {
    return Unproject(vec2(p) + 0.5, DepthAt(p) * 2.0 - 1.0);
}

// Distance along the view (for comparing depths): 1/w of the unprojected point.
float LinearDepth(float d) {
    return 1.0 / (pc.invViewProj * vec4(0.0, 0.0, d * 2.0 - 1.0, 1.0)).w;
}
)";
    return s;
}

// What both traces share: one ray, and the surface at a pixel of the depth buffer.
std::string RtTraceCommonGlsl(bool msDepth) {
    std::string s = R"(#version 460
#extension GL_EXT_ray_query : require
layout(set = 0, binding = 0) uniform accelerationStructureEXT uScene;
)";
    s += RtCommonGlsl(msDepth);
    s += R"(
bool Hit(vec3 origin, vec3 dir, float tMax, uint flags, out float t) {
    rayQueryEXT q;
    rayQueryInitializeEXT(q, uScene, flags | gl_RayFlagsOpaqueEXT, 0xFF, origin, 0.0, dir, tMax);
    while (rayQueryProceedEXT(q)) {
    }
    if (rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT) {
        t = tMax;
        return false;
    }
    t = rayQueryGetIntersectionTEXT(q, true);
    return true;
}

// Where rays from pixel p start (off the surface, towards the camera's side, so they don't hit it), its normal and its
// distance from the camera.
vec3 Surface(ivec2 p, float d, out vec3 n, out float dist) {
    vec3 pos = PosAt(p);
    vec3 toEye = Unproject(vec2(p) + 0.5, -1.0) - pos;
    dist = length(toEye);
    // The normal from the neighbours on the same surface: of each pair, the one nearer in depth (so an edge doesn't
    // bend it).
    float dl = DepthAt(p - ivec2(1, 0)), dr = DepthAt(p + ivec2(1, 0));
    float du = DepthAt(p - ivec2(0, 1)), dd = DepthAt(p + ivec2(0, 1));
    vec3 ddx = (abs(dl - d) < abs(dr - d)) ? pos - PosAt(p - ivec2(1, 0)) : PosAt(p + ivec2(1, 0)) - pos;
    vec3 ddy = (abs(du - d) < abs(dd - d)) ? pos - PosAt(p - ivec2(0, 1)) : PosAt(p + ivec2(0, 1)) - pos;
    n = cross(ddx, ddy);
    float nl = length(n);
    n = (nl > 1e-8) ? n / nl : normalize(toEye);
    if (dot(n, toEye) < 0.0) {
        n = -n;
    }
    return pos + n * (0.6 + dist * 0.004);
}
)";
    return s;
}

// The shadow (1 lit, 0 in shadow), one ray per pixel, full size.
std::string RtTraceFs(bool msDepth) {
    return RtTraceCommonGlsl(msDepth) + R"(
layout(location = 0) out vec2 outRt;

void main() {
    outRt = vec2(1.0);
    ivec2 p = ivec2(gl_FragCoord.xy);
    float d = DepthAt(p);
    if (d >= 0.99999) {
        return; // nothing opaque here (the sky)
    }
    vec3 n;
    float dist, t;
    vec3 origin = Surface(p, d, n, dist);
    vec3 o = origin + pc.light.xyz * (0.2 + dist * 0.001);
    outRt.r = Hit(o, pc.light.xyz, 30000.0, gl_RayFlagsTerminateOnFirstHitEXT, t) ? 0.0 : 1.0;
}
)";
}

// The AO: red how open the surface is, green its distance along the view (0: nothing there). Several rays a pixel, so
// it's traced into a smaller target; the composite pass brings it back up to size along the edges.
std::string RtAoFs(bool msDepth) {
    return RtTraceCommonGlsl(msDepth) + R"(
layout(location = 0) out vec2 outAo;

void main() {
    outAo = vec2(1.0, 0.0);
    ivec2 small = ivec2(gl_FragCoord.xy);
    int scale = int(pc.extra.x);
    ivec2 p = small * scale + scale / 2;
    float d = DepthAt(p);
    if (d >= 0.99999) {
        return;
    }
    outAo.g = LinearDepth(d);
    // Far away, where the radius covers only a few pixels, it can't be seen: fade it out and save the rays.
    float ndcZ = d * 2.0 - 1.0;
    float pixelSize = length(Unproject(vec2(p) + vec2(1.5, 0.5), ndcZ) - Unproject(vec2(p) + 0.5, ndcZ));
    float radius = pc.params.z;
    float fade = clamp((radius / max(pixelSize * float(scale), 1e-6) - 2.0) / 4.0, 0.0, 1.0);
    if (fade <= 0.0) {
        return;
    }
    vec3 n;
    float dist, t;
    vec3 origin = Surface(p, d, n, dist);
    // Cosine-weighted directions over the hemisphere, the pattern turned and shifted per pixel (interleaved gradient
    // noise); neighbours fill in each other's gaps in the composite pass.
    int rays = int(pc.params.w);
    float noise = fract(52.9829189 * fract(dot(vec2(small), vec2(0.06711056, 0.00583715))));
    float noise2 = fract(52.9829189 * fract(dot(vec2(small) + 47.0, vec2(0.00583715, 0.06711056))));
    vec3 tx = normalize(abs(n.y) < 0.99 ? cross(n, vec3(0.0, 1.0, 0.0)) : cross(n, vec3(1.0, 0.0, 0.0)));
    vec3 ty = cross(n, tx);
    float occlusion = 0.0;
    for (int i = 0; i < rays; i++) {
        float u = (float(i) + noise2) / float(rays);
        float phi = 6.2831853 * fract(float(i) * 0.618034 + noise);
        float r = sqrt(u);
        vec3 dir = normalize(tx * (r * cos(phi)) + ty * (r * sin(phi)) + n * sqrt(max(0.0, 1.0 - u)));
        if (Hit(origin, dir, radius, 0u, t)) {
            float k = t / radius;
            occlusion += 1.0 - k * k;
        }
    }
    outAo.r = 1.0 - fade * occlusion / float(rays);
}
)";
}

// ComboShip (ray tracing): the light from glowing things. Every light's share at a pixel is worked out without shadows;
// then a few rays go to lights picked by their share, which says how much of it arrives. Smaller target, as the AO.
// Push: light.x the number of lights, params.w rays, extra.x pixels per pixel of the target.
std::string RtGlowLightFs(bool msDepth) {
    return RtTraceCommonGlsl(msDepth) + R"(
struct Light {
    vec4 posArea;
    vec4 colorRadius;
    vec4 normalFacing;
};
layout(std430, set = 0, binding = 2) readonly buffer Lights {
    Light lights[];
};
layout(location = 0) out vec4 outLight; // what arrives, and the distance along the view (0: nothing there)

vec3 Share(Light l, vec3 pos, vec3 n) {
    vec3 to = l.posArea.xyz - pos;
    float d2 = dot(to, to);
    vec3 dir = to / max(sqrt(d2), 1e-3);
    // Wraps a little past the edge: these aren't points.
    float here = max(0.0, (dot(n, dir) + 0.15) / 1.15);
    float there = mix(1.0, max(0.0, dot(l.normalFacing.xyz, -dir)), l.normalFacing.w);
    float area = l.posArea.w;
    return l.colorRadius.rgb * (area / (3.14159 * d2 + area) * here * there);
}

void main() {
    outLight = vec4(0.0);
    ivec2 small = ivec2(gl_FragCoord.xy);
    int scale = int(pc.extra.x);
    ivec2 p = small * scale + scale / 2;
    float d = DepthAt(p);
    if (d >= 0.99999) {
        return;
    }
    outLight.a = LinearDepth(d);
    vec3 n;
    float dist, t;
    vec3 origin = Surface(p, d, n, dist);
    int count = int(pc.light.x);
    float total = 0.0;
    for (int i = 0; i < count; i++) {
        vec3 s = Share(lights[i], origin, n);
        total += s.r + s.g + s.b;
    }
    if (total < 0.004) {
        return;
    }
    int rays = int(pc.params.w);
    float noise = fract(52.9829189 * fract(dot(vec2(small), vec2(0.06711056, 0.00583715))));
    float noise2 = fract(52.9829189 * fract(dot(vec2(small) + 47.0, vec2(0.00583715, 0.06711056))));
    // One pass over the lights, a ray at each of `rays` evenly spaced points of the running total.
    float running = 0.0;
    int next = 0;
    vec3 sum = vec3(0.0);
    for (int i = 0; i < count && next < rays; i++) {
        vec3 s = Share(lights[i], origin, n);
        float w = s.r + s.g + s.b;
        running += w;
        while (next < rays && (float(next) + noise) / float(rays) * total < running) {
            float a = 6.2831853 * fract(float(next) * 0.618034 + noise2);
            float z = 2.0 * fract(float(next) * 0.754877 + noise2 * 7.0) - 1.0;
            vec3 off = vec3(sqrt(1.0 - z * z) * vec2(cos(a), sin(a)), z) * lights[i].colorRadius.w * 0.6;
            off -= lights[i].normalFacing.xyz * (dot(off, lights[i].normalFacing.xyz) * lights[i].normalFacing.w);
            vec3 to = lights[i].posArea.xyz + off - origin;
            float len = length(to);
            vec3 dir = to / max(len, 1e-3);
            // Not all the way: what glows, and what holds it, isn't in its own way.
            float reach = len - min(len * 0.3, lights[i].colorRadius.w * 0.3 + 6.0);
            if (w > 0.0 && (dot(dir, n) <= 0.0 || !Hit(origin, dir, reach, gl_RayFlagsTerminateOnFirstHitEXT, t))) {
                sum += s / w;
            }
            next++;
        }
    }
    outLight.rgb = sum * (total / float(rays));
}
)";
}

// That light, brought up to size and smoothed along surfaces, on the surface's own colour (guessed from the picture,
// which has the game's light in it), added to the picture.
std::string RtGlowLightAddFs(bool msDepth) {
    return std::string(R"(#version 450
layout(set = 0, binding = 0) uniform sampler2D uLight;
layout(set = 0, binding = 2) uniform sampler2D uColor;
layout(set = 0, binding = 3) uniform sampler2D uMaterial;
)") + RtCommonGlsl(msDepth) +
           R"(
layout(location = 0) out vec4 outColor;

void main() {
    outColor = vec4(0.0);
    ivec2 p = ivec2(gl_FragCoord.xy);
    float d = DepthAt(p);
    if (d >= 0.99999) {
        return;
    }
    float z = LinearDepth(d);
    float scale = pc.extra.x;
    vec2 at = (vec2(p) - floor(scale * 0.5)) / scale;
    ivec2 base = ivec2(floor(at));
    ivec2 last = textureSize(uLight, 0) - 1;
    vec3 sum = vec3(0.0);
    float wsum = 0.0;
    for (int y = -3; y <= 4; y++) {
        for (int x = -3; x <= 4; x++) {
            ivec2 q = base + ivec2(x, y);
            vec2 away = abs(vec2(q) - at) / 4.0;
            vec4 s = texelFetch(uLight, clamp(q, ivec2(0), last), 0);
            float w = max(0.0, 1.0 - away.x) * max(0.0, 1.0 - away.y);
            w *= (s.a > 0.0) ? exp(-abs(s.a - z) / (0.03 * z + 1e-4)) : 0.0;
            sum += s.rgb * w;
            wsum += w;
        }
    }
    if (wsum < 1e-5) {
        return;
    }
    vec3 light = sum / wsum * pc.params.y;
    if (pc.extra.y > 0.5) { // what glows doesn't show others' light
        light *= 1.0 - clamp(texelFetch(uMaterial, p, 0).r, 0.0, 1.0);
    }
    vec3 c = texelFetch(uColor, p, 0).rgb;
    vec3 own = c / (max(c.r, max(c.g, c.b)) + 0.25);
    light *= own;
    // Bright light levels off rather than burning out.
    outColor = vec4(light / (1.0 + max(light.r, max(light.g, light.b))), 0.0);
}
)";
}

// The composite: the AO brought up to size (only from samples at a similar depth) and the shadow, multiplied into the
// colour.
std::string RtCompositeFs(bool msDepth) {
    std::string s = R"(#version 450
layout(set = 0, binding = 0) uniform sampler2D uRt;
layout(set = 0, binding = 2) uniform sampler2D uAo;
layout(set = 0, binding = 3) uniform sampler2D uMaterial;
)";
    s += RtCommonGlsl(msDepth);
    s += R"(
layout(location = 0) out vec4 outColor;

void main() {
    outColor = vec4(1.0);
    ivec2 p = ivec2(gl_FragCoord.xy);
    float d = DepthAt(p);
    if (d >= 0.99999) {
        return;
    }
    float shade = 1.0;
    if (pc.params.y > 0.0) {
        float z = LinearDepth(d);
        float scale = pc.extra.x;
        vec2 at = (vec2(p) - floor(scale * 0.5)) / scale; // in the AO target's pixels
        ivec2 base = ivec2(floor(at));
        ivec2 last = textureSize(uAo, 0) - 1;
        float sum = 0.0, wsum = 0.0;
        for (int y = -2; y <= 3; y++) {
            for (int x = -2; x <= 3; x++) {
                ivec2 q = base + ivec2(x, y);
                vec2 away = abs(vec2(q) - at) / 3.0;
                vec2 s = texelFetch(uAo, clamp(q, ivec2(0), last), 0).rg;
                float w = max(0.0, 1.0 - away.x) * max(0.0, 1.0 - away.y);
                w *= (s.g > 0.0) ? exp(-abs(s.g - z) / (0.03 * z + 1e-4)) : 0.0;
                sum += s.r * w;
                wsum += w;
            }
        }
        float ao = (wsum > 1e-5) ? sum / wsum : 1.0;
        shade *= mix(1.0, ao, pc.params.y);
    }
    if (pc.light.w > 0.0) {
        shade *= 1.0 - pc.light.w * (1.0 - texelFetch(uRt, p, 0).r);
    }
    if (pc.extra.y > 0.5) { // what glows isn't in shadow
        shade = mix(shade, 1.0, clamp(texelFetch(uMaterial, p, 0).r, 0.0, 1.0));
    }
    outColor = vec4(vec3(shade), 1.0);
}
)";
    return s;
}

// ComboShip (ray tracing, step 5): reflections. For each pixel, the camera's ray is traced against the reflecting
// surfaces (the TLAS's second instance, mask 2) up to the opaque surface there; where it meets one, the reflected ray is
// traced through the opaque scene (mask 1). What it hits is looked up in a copy of the picture where that point is on
// screen and not hidden; otherwise it's the fog colour. Blended over the colour by the Fresnel-weighted reflectivity.
// A pixel whose material shines (step 6) reflects too, tinted by its own colour, and has a highlight from the light.
// Push block: light.rgb fog colour; params x widescreen factor, y strength, z time (s), w highlight strength; extra y
// 1 if there are materials, zw the light's direction (octahedral). The output is premultiplied.
std::string RtReflectFs(bool msDepth) {
    std::string s = R"(#version 460
#extension GL_EXT_ray_query : require
layout(set = 0, binding = 0) uniform accelerationStructureEXT uScene;
layout(set = 0, binding = 2) uniform sampler2D uColor;
struct Reflector {
    vec4 normal; // xyz, w reflectivity
    vec4 info;   // x kind (0 water, 1 ice, 2 floor)
};
layout(std430, set = 0, binding = 3) readonly buffer Reflectors {
    Reflector reflectors[];
};
layout(set = 0, binding = 4) uniform sampler2D uMaterial; // red glow, green shine, blue and alpha the normal
)";
    s += RtCommonGlsl(msDepth);
    s += R"(
layout(location = 0) out vec4 outColor;

vec3 OctDecode(vec2 e) {
    vec3 v = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (v.z < 0.0) {
        v.xy = (1.0 - abs(v.yx)) * vec2(v.x >= 0.0 ? 1.0 : -1.0, v.y >= 0.0 ? 1.0 : -1.0);
    }
    return normalize(v);
}

// The committed hit of a ray against the instances in `mask`: t, and for reflectors the primitive.
bool Trace(vec3 origin, vec3 dir, float tMax, uint mask, out float t, out int prim) {
    rayQueryEXT q;
    rayQueryInitializeEXT(q, uScene, gl_RayFlagsOpaqueEXT, mask, origin, 0.0, dir, tMax);
    while (rayQueryProceedEXT(q)) {
    }
    prim = -1;
    if (rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT) {
        t = tMax;
        return false;
    }
    t = rayQueryGetIntersectionTEXT(q, true);
    prim = rayQueryGetIntersectionPrimitiveIndexEXT(q, true);
    return true;
}

// Where a world point is in the picture: the pixel, and its distance along the view (w); false if off screen.
bool Project(mat4 viewProj, vec3 p, out ivec2 pixel, out float w, out float edge) {
    vec4 clip = viewProj * vec4(p, 1.0);
    w = clip.w;
    pixel = ivec2(0);
    edge = 0.0;
    if (clip.w <= 1e-3) {
        return false;
    }
    vec2 ndc = clip.xy / clip.w;
    ndc.x *= pc.params.x;
    if (any(greaterThan(abs(ndc), vec2(1.0)))) {
        return false;
    }
    vec2 frag = vec2(pc.viewport.x + (ndc.x + 1.0) * 0.5 * pc.viewport.z,
                     pc.viewport.y + (1.0 - ndc.y) * 0.5 * pc.viewport.w);
    pixel = ivec2(frag);
    // Fade towards the screen's edges, so what's looked up doesn't pop in and out there.
    vec2 m = vec2(1.0) - abs(ndc);
    edge = clamp(min(m.x, m.y) / 0.08, 0.0, 1.0);
    return true;
}

void main() {
    outColor = vec4(0.0);
    ivec2 p = ivec2(gl_FragCoord.xy);
    float d = DepthAt(p);
    vec3 eye = Unproject(gl_FragCoord.xy, -1.0);
    vec3 far = (d >= 0.99999) ? Unproject(gl_FragCoord.xy, 1.0) : PosAt(p);
    vec3 view = far - eye;
    float tOpaque = length(view);
    if (tOpaque < 1e-3) {
        return;
    }
    view /= tOpaque;

    // The reflecting surface the camera sees here, if any: in front of the opaque surface (water), or on it (ice and
    // floors, which are the opaque surface; their collision sits where their drawing is).
    float t;
    int prim;
    bool found = Trace(eye, view, tOpaque * 1.004 + 2.0, 0x02u, t, prim) && prim >= 0;
    int kind = 0;
    float reflectivity = 0.0;
    vec3 pos, n, off;
    if (found) {
        kind = int(reflectors[prim].info.x + 0.5);
        // Not water, and the drawing is behind this collision: not what's seen.
        found = kind == 0 || t >= tOpaque * 0.99 - 3.0;
    }
    if (found) {
        reflectivity = reflectors[prim].normal.w;
        pos = eye + view * t;
        n = normalize(reflectors[prim].normal.xyz);
        if (dot(n, view) > 0.0) {
            n = -n;
        }
        if (kind == 0) { // water: gentle moving ripples
            vec2 q = pos.xz * 0.02;
            float tt = pc.params.z;
            vec2 rip = vec2(sin(q.x * 3.1 + tt * 1.3) + sin(q.y * 2.3 - tt * 1.7 + q.x),
                            cos(q.y * 2.9 + tt * 1.1) + sin(q.x * 1.7 + tt * 2.1 - q.y));
            n = normalize(n + vec3(rip.x, 0.0, rip.y) * 0.02);
        }
        off = n * (0.5 + t * 0.002);
    } else {
        if (pc.extra.y < 0.5 || d >= 0.99999) {
            return;
        }
        vec4 m = texelFetch(uMaterial, p, 0);
        if (m.g < 0.01) {
            return;
        }
        kind = 3;
        reflectivity = m.g;
        t = tOpaque;
        pos = far;
        // The face's normal, and the drawing's smooth one if it has one.
        float dl = DepthAt(p - ivec2(1, 0)), dr = DepthAt(p + ivec2(1, 0));
        float du = DepthAt(p - ivec2(0, 1)), dd = DepthAt(p + ivec2(0, 1));
        vec3 ddx = (abs(dl - d) < abs(dr - d)) ? pos - PosAt(p - ivec2(1, 0)) : PosAt(p + ivec2(1, 0)) - pos;
        vec3 ddy = (abs(du - d) < abs(dd - d)) ? pos - PosAt(p - ivec2(0, 1)) : PosAt(p + ivec2(0, 1)) - pos;
        vec3 face = cross(ddx, ddy);
        float fl = length(face);
        face = (fl > 1e-8) ? face / fl : -view;
        face = (dot(face, view) > 0.0) ? -face : face;
        n = (m.b < 1.5) ? OctDecode(m.ba) : face;
        if (dot(n, view) > -0.05) { // a smooth normal can lean away from the camera at the outline
            n = normalize(n - view * (dot(n, view) + 0.05));
        }
        off = face * (0.6 + t * 0.003);
    }
    vec3 dir = reflect(view, n);
    if (dot(dir, n) <= 0.0) {
        return;
    }

    mat4 viewProj = inverse(pc.invViewProj);
    vec3 fog = pc.light.rgb;
    vec3 color;
    float trust;
    float th;
    int unused;
    ivec2 q;
    float w, edge;
    if (Trace(pos + off, dir, 20000.0, 0x01u, th, unused)) {
        // Something reflects here: its colour from the picture, if it's there (on screen, at that depth).
        vec3 h = pos + off + dir * th;
        color = fog * 0.6;
        trust = (kind == 3) ? 0.35 : 0.5;
        if (Project(viewProj, h, q, w, edge)) {
            float zq = LinearDepth(DepthAt(q));
            if (abs(zq - w) < 0.03 * w + 4.0) {
                color = mix(color, texelFetch(uColor, q, 0).rgb, edge);
                trust = mix(trust, 1.0, edge);
            }
        }
    } else {
        // The sky: from the picture, where that direction shows sky, else the fog colour.
        color = fog;
        trust = 0.8;
        if (Project(viewProj, pos + dir * 20000.0, q, w, edge) && DepthAt(q) >= 0.99999) {
            color = mix(color, texelFetch(uColor, q, 0).rgb, edge);
            trust = mix(trust, 1.0, edge);
        }
    }

    // Fresnel (Schlick): more at grazing angles; water the most so.
    float cosT = clamp(dot(-view, n), 0.0, 1.0);
    float base = (kind == 0) ? 0.2 : 0.5;
    float fresnel = base + (1.0 - base) * pow(1.0 - cosT, 5.0);
    float a = clamp(pc.params.y * reflectivity * fresnel * trust, 0.0, 1.0);
    vec3 highlight = vec3(0.0);
    if (kind == 3) {
        // Metal and gems colour what they reflect.
        vec3 own = texelFetch(uColor, p, 0).rgb;
        color *= mix(vec3(1.0), own / (max(own.r, max(own.g, own.b)) + 0.05), 0.6);
        if (pc.params.w > 0.0) {
            vec3 l = OctDecode(pc.extra.zw);
            float s = pow(max(dot(n, normalize(l - view)), 0.0), 48.0);
            if (s > 0.01 && !Trace(pos + off, l, 20000.0, 0x01u, th, unused)) {
                highlight = mix(own, vec3(1.0), 0.6) * (s * pc.params.w * reflectivity * pc.params.y);
            }
        }
    }
    outColor = vec4(color * a + highlight, a);
}
)";
    return s;
}

// ComboShip (ray tracing, step 6): the material target. The triangles that have a material, as the game drew them; where
// one is what's seen (its depth is the depth buffer's, or nearer for what doesn't write depth), its glow, shine and
// normal.
const char* kRtMaterialVs = R"(#version 450
layout(location = 0) in vec4 aPos;
layout(location = 1) in vec4 aUv;
layout(location = 2) in vec3 aNormal;
layout(location = 0) out vec4 vUv;
layout(location = 1) out vec3 vNormal;
void main() {
    gl_Position = aPos;
    vUv = aUv;
    vNormal = aNormal;
}
)";

std::string RtMaterialFs(bool msDepth) {
    return std::string("#version 450\n") +
           (msDepth ? "layout(set = 0, binding = 1) uniform sampler2DMS uDepth;\n"
                    : "layout(set = 0, binding = 1) uniform sampler2D uDepth;\n") +
           R"(
layout(set = 0, binding = 0) uniform sampler2D uTex;
layout(set = 0, binding = 2) uniform sampler2D uTex2;
layout(set = 0, binding = 3) uniform sampler2D uMap;
layout(push_constant) uniform Push {
    vec4 amount; // x: glow, y: shine, z: 1 if translucent
    vec4 from;   // xy: the texture's brightness where the glow starts and is full, zw: the shine's
    vec4 has;    // x: the other texture, y: the map
} pc;
layout(location = 0) in vec4 vUv;
layout(location = 1) in vec3 vNormal;
layout(location = 0) out vec4 outMaterial;

float Range(vec2 r, float x) {
    return (r.y > r.x) ? smoothstep(r.x, r.y, x) : 1.0;
}

void main() {
    float d = texelFetch(uDepth, ivec2(gl_FragCoord.xy), 0).r;
    float tolerance = fwidth(gl_FragCoord.z) * 1.5 + 2e-5;
    vec4 tex = texture(uTex, vUv.xy);
    vec2 amount = pc.amount.xy;
    if (pc.has.y > 0.5) {
        amount *= texture(uMap, vUv.xy).rg;
    }
    if (gl_FragCoord.z > d + tolerance) {
        discard; // something's in front of it
    }
    float bright = max(tex.r, max(tex.g, tex.b));
    if (pc.amount.z > 0.5) {
        float open = bright * tex.a; // flames and such: as much as there is of them here
        if (pc.has.x > 0.5) {
            vec4 tex2 = texture(uTex2, vUv.zw);
            open *= max(tex2.r, max(tex2.g, tex2.b)) * tex2.a;
        }
        outMaterial = vec4(amount.x * Range(pc.from.xy, bright) * open, 0.0, 0.0, 0.0);
        return;
    }
    if (tex.a < 0.3) {
        discard;
    }
    vec2 oct = vec2(2.0); // no normal
    if (dot(vNormal, vNormal) > 0.01) {
        vec3 n = normalize(vNormal);
        n /= abs(n.x) + abs(n.y) + abs(n.z);
        oct = (n.z >= 0.0) ? n.xy : (1.0 - abs(n.yx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    }
    outMaterial = vec4(amount.x * Range(pc.from.xy, bright), amount.y * Range(pc.from.zw, bright), oct);
}
)";
}

struct RtMaterialPush {
    float amount[4];
    float from[4];
    float has[4];
};

// The glow's halo: what glows, from the picture, shrunk; blurred across and down; added back over the picture.
// The push block is the other passes'; params xy: pixels per source pixel or the blur's direction, or 1 / the target's
// size and z the strength.
const char* kRtGlowPush = R"(
layout(push_constant) uniform Push {
    mat4 invViewProj;
    vec4 light;
    vec4 viewport;
    vec4 params;
    vec4 extra;
} pc;
)";

std::string RtGlowExtractFs() {
    return std::string("#version 450\nlayout(set = 0, binding = 0) uniform sampler2D uColor;\n"
                       "layout(set = 0, binding = 1) uniform sampler2D uMaterial;\n") +
           kRtGlowPush + R"(
layout(location = 0) out vec4 outColor;
void main() {
    vec2 base = floor(gl_FragCoord.xy) * pc.params.x;
    ivec2 last = textureSize(uColor, 0) - 1;
    vec3 sum = vec3(0.0);
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            ivec2 p = min(ivec2(base + (vec2(x, y) + 0.5) * pc.params.x / 4.0), last);
            sum += texelFetch(uColor, p, 0).rgb * texelFetch(uMaterial, p, 0).r;
        }
    }
    outColor = vec4(sum / 16.0, 1.0);
}
)";
}

std::string RtGlowBlurFs() {
    return std::string("#version 450\nlayout(set = 0, binding = 0) uniform sampler2D uGlow;\n") + kRtGlowPush + R"(
layout(location = 0) out vec4 outColor;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 step_ = ivec2(pc.params.xy);
    ivec2 last = textureSize(uGlow, 0) - 1;
    vec3 sum = vec3(0.0);
    float wsum = 0.0;
    for (int i = -6; i <= 6; i++) {
        float w = exp(-float(i * i) / 14.0);
        ivec2 q = p + step_ * i;
        wsum += w;
        if (q == clamp(q, ivec2(0), last)) {
            sum += texelFetch(uGlow, q, 0).rgb * w;
        }
    }
    outColor = vec4(sum / wsum, 1.0);
}
)";
}

std::string RtGlowAddFs() {
    return std::string("#version 450\nlayout(set = 0, binding = 0) uniform sampler2D uGlow;\n") + kRtGlowPush + R"(
layout(location = 0) out vec4 outColor;
void main() {
    outColor = vec4(texture(uGlow, gl_FragCoord.xy * pc.params.xy).rgb * pc.params.z, 0.0);
}
)";
}

struct RtShadowPush {
    float invViewProj[16];
    float light[4];
    float viewport[4];
    float params[4];
    float extra[4];
};
static_assert(sizeof(RtShadowPush) == 128, "must match the shadow shader's push block");


} // namespace

// ---- State
// -----------------------------------------------------------------------------------------------------------

struct VulkanState {
    SDL_Window* window = nullptr;
    VkInstance instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkPhysicalDevice gpu = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties gpuProps{};
    VkDevice device = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    VkQueue queue = VK_NULL_HANDLE;
    VmaAllocator allocator = nullptr;
    bool depthClamp = false;
    bool mirrorClamp = false;
    VkFormat depthFormat = VK_FORMAT_D32_SFLOAT;
    VkSampleCountFlags msaaCounts = VK_SAMPLE_COUNT_1_BIT;

    // Swapchain (framebuffer 0)
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat swapchainFormat = VK_FORMAT_B8G8R8A8_UNORM;
    VkExtent2D swapchainExtent{ 0, 0 };
    std::vector<ImageVk> swapchainImages;
    std::vector<VkSemaphore> renderDone; // one per swapchain image
    ImageVk swapchainDepth;
    bool swapchainDirty = false;
    bool swapchainCopyable = false; // its images can be copied from
    bool vsync = true;
    uint32_t wantedWidth = 0;
    uint32_t wantedHeight = 0;
    uint32_t imageIndex = UINT32_MAX;
    bool acquireWaitPending = false;
    bool presentPending = false;

    // Frames
    std::array<FrameVk, kFramesInFlight> frames;
    uint32_t frameIndex = 0;
    bool recording = false;
    bool rendering = false;
    uint64_t submitSerial = 0;
    std::vector<std::pair<uint64_t, std::function<void()>>> deletions;

    // Pipelines
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    VkPipelineCache pipelineCache = VK_NULL_HANDLE;
    std::map<std::pair<uint64_t, uint64_t>, ShaderProgramVulkan> programs;
    std::map<PipelineKey, VkPipeline> pipelines;
    std::map<uint32_t, VkSampler> samplers;
    VkSampler imguiSampler = VK_NULL_HANDLE;

    // Resources
    std::vector<TextureVk> textures; // id 0: a 1x1 white texture bound wherever nothing is
    std::vector<uint32_t> freeTextureIds;
    std::vector<FramebufferVk> framebuffers;
    BufferVk readback;

    // Fast3D state
    ShaderProgramVulkan* program = nullptr;
    uint32_t currentTextures[SHADER_MAX_TEXTURES] = {};
    int currentTile = 0;
    int currentFb = 0;
    bool useAlpha = false;
    int viewport[4] = { 0, 0, 0, 0 };
    int scissor[4] = { 0, 0, 0, 0 };
    float noiseScale = 1.0f;
    uint32_t frameCount = 0;
    FilteringMode filterMode = FILTER_THREE_POINT;
    bool imguiReady = false;

    // ComboShip (ray tracing): ray queries and acceleration structures, when the GPU has them.
    bool rayQuery = false;
    VkDeviceSize asScratchAlign = 256;
    // The passes: [0] shadow trace (scene + depth), [1] composite (shadow + depth + AO), [2] reflections (scene + depth +
    // colour copy + reflector parameters + materials), [3] AO trace (scene + depth), and the glow's halo: [4] extract
    // (colour copy + materials), [5] blur, [6] add; the light of glowing things: [7] trace (scene + depth + lights), [8]
    // add (light + depth + colour copy + materials).
    static constexpr int kRtPasses = 9;
    VkDescriptorSetLayout rtSetLayout[kRtPasses] = {};
    VkPipelineLayout rtPipelineLayout[kRtPasses] = {};
    VkShaderModule rtVs = VK_NULL_HANDLE;
    VkShaderModule rtFs[kRtPasses * 2] = {}; // [pass * 2 + multisampled depth]
    std::map<std::tuple<VkFormat, VkSampleCountFlagBits, int>, VkPipeline> rtPipelines;
    ImageVk rtTarget; // the traced shadow (red), framebuffer-sized
    static constexpr VkFormat kRtTargetFormat = VK_FORMAT_R8G8_UNORM;
    ImageVk rtAo; // the traced AO (red) and its depth (green), smaller than the framebuffer
    static constexpr VkFormat kRtAoFormat = VK_FORMAT_R16G16_SFLOAT;
    // Material packs (step 6): each pixel's glow, shine and normal, framebuffer-sized; and the glow's halo, small.
    ImageVk rtMaterial;
    ImageVk rtGlow[2];
    ImageVk rtGlowLight; // what glowing things light up, and its depth; the AO's size
    static constexpr VkFormat kRtMaterialFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
    VkShaderModule rtMaterialVs = VK_NULL_HANDLE;
    VkShaderModule rtMaterialFs[2] = {};
    VkDescriptorSetLayout rtMaterialSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout rtMaterialLayout = VK_NULL_HANDLE;
    VkPipeline rtMaterialPipelines[4] = {}; // [translucent * 2 + multisampled depth]
    ImageVk rtColorCopy; // the picture as it was before the reflection pass (what on-screen reflections show)
    VkSampler rtDepthSampler = VK_NULL_HANDLE;
    bool rtFailed = false; // shaders didn't compile: no more tries

    // What the command buffer has bound or set (reset at each command buffer start and after ImGui draws)
    VkPipeline boundPipeline = VK_NULL_HANDLE;
    bool viewportDirty = true;
    int8_t lastDepthTest = -1;
    int8_t lastDepthWrite = -1;
    int lastCompare = -1;
    int8_t lastBias = -1;
    float lastBiasSlope = 0.0f;

    // ---- helpers ----

    FrameVk& Frame() {
        return frames[frameIndex];
    }

    VkCommandBuffer Cmd() {
        return Frame().cmd;
    }

    void Defer(std::function<void()> fn) {
        // Anything recorded so far may sit in the submission now being recorded (serial + 1).
        deletions.emplace_back(submitSerial + 1, std::move(fn));
    }

    // Runs the deletions whose last possible user has finished.
    void CollectGarbage() {
        uint64_t completed = submitSerial;
        for (auto& f : frames) {
            if (f.lastSerial != 0 && vkGetFenceStatus(device, f.fence) != VK_SUCCESS) {
                completed = std::min(completed, f.lastSerial - 1);
            }
        }
        auto it = deletions.begin();
        std::vector<std::function<void()>> ready;
        while (it != deletions.end()) {
            if (it->first <= completed) {
                ready.push_back(std::move(it->second));
                it = deletions.erase(it);
            } else {
                ++it;
            }
        }
        for (auto& fn : ready) {
            fn();
        }
    }

    void DestroyImageNow(ImageVk& img) {
        if (img.view != VK_NULL_HANDLE) {
            vkDestroyImageView(device, img.view, nullptr);
        }
        if (img.owned && img.image != VK_NULL_HANDLE) {
            vmaDestroyImage(allocator, img.image, img.alloc);
        }
        img = ImageVk{};
    }

    void DeferDestroyImage(ImageVk& img) {
        if (img.image == VK_NULL_HANDLE && img.view == VK_NULL_HANDLE) {
            return;
        }
        ImageVk copy = img;
        Defer([this, copy]() mutable { DestroyImageNow(copy); });
        img = ImageVk{};
    }

    void DeferRemoveImGui(VkDescriptorSet& set) {
        if (set == VK_NULL_HANDLE) {
            return;
        }
        VkDescriptorSet s = set;
        Defer([this, s]() {
            if (imguiReady) { // after ImGui's shutdown its pool (and every set) is already gone
                ImGui_ImplVulkan_RemoveTexture(s);
            }
        });
        set = VK_NULL_HANDLE;
    }

    BufferVk CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool readback) {
        BufferVk b;
        VkBufferCreateInfo bi{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bi.size = size;
        bi.usage = usage;
        VmaAllocationCreateInfo ai{};
        ai.usage = VMA_MEMORY_USAGE_AUTO;
        ai.flags =
            VMA_ALLOCATION_CREATE_MAPPED_BIT | (readback ? VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT
                                                         : VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT);
        VmaAllocationInfo info{};
        VK_CHECK(vmaCreateBuffer(allocator, &bi, &ai, &b.buffer, &b.alloc, &info));
        b.mapped = info.pMappedData;
        b.size = size;
        return b;
    }

    // A device-local buffer (no mapping), for acceleration structures and their build scratch.
    BufferVk CreateDeviceBuffer(VkDeviceSize size, VkBufferUsageFlags usage) {
        BufferVk b;
        VkBufferCreateInfo bi{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
        bi.size = size;
        bi.usage = usage;
        VmaAllocationCreateInfo ai{};
        ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        VK_CHECK(vmaCreateBuffer(allocator, &bi, &ai, &b.buffer, &b.alloc, nullptr));
        b.size = size;
        return b;
    }

    VkDeviceAddress BufferAddress(const BufferVk& b) {
        VkBufferDeviceAddressInfo ai{ VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO };
        ai.buffer = b.buffer;
        return vkGetBufferDeviceAddress(device, &ai);
    }

    void DeferDestroyBuffer(BufferVk& b) {
        if (b.buffer == VK_NULL_HANDLE) {
            return;
        }
        BufferVk copy = b;
        Defer([this, copy]() mutable { DestroyBufferNow(copy); });
        b = BufferVk{};
    }

    void DeferDestroyAs(VkAccelerationStructureKHR& as) {
        if (as == VK_NULL_HANDLE) {
            return;
        }
        VkAccelerationStructureKHR copy = as;
        Defer([this, copy]() { vkDestroyAccelerationStructureKHR(device, copy, nullptr); });
        as = VK_NULL_HANDLE;
    }

    // An acceleration structure of the given type with room for `size` bytes, reusing the old one if it fits.
    void EnsureAs(VkAccelerationStructureKHR& as, BufferVk& buf, VkDeviceSize size, VkAccelerationStructureTypeKHR type) {
        if (as != VK_NULL_HANDLE && buf.size >= size) {
            return;
        }
        DeferDestroyAs(as);
        DeferDestroyBuffer(buf);
        const VkDeviceSize cap = std::max<VkDeviceSize>(size + size / 2, 64 * 1024);
        buf = CreateDeviceBuffer(cap, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR |
                                          VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT);
        VkAccelerationStructureCreateInfoKHR ci{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR };
        ci.buffer = buf.buffer;
        ci.size = cap;
        ci.type = type;
        VK_CHECK(vkCreateAccelerationStructureKHR(device, &ci, nullptr, &as));
    }

    // A host-visible buffer of at least `size` bytes (grown by half again when it isn't).
    void EnsureHostBuffer(BufferVk& b, VkDeviceSize size, VkBufferUsageFlags usage) {
        if (b.buffer != VK_NULL_HANDLE && b.size >= size) {
            return;
        }
        DeferDestroyBuffer(b);
        b = CreateBuffer(std::max<VkDeviceSize>(size + size / 2, 4096), usage, false);
    }

    // Builds the slot's scene into the command buffer, outside rendering: one BLAS of every triangle (n triangles,
    // vertices vertexStride apart, triangles triangleStride apart), instance mask 1; and, when given, one BLAS of the
    // reflectors (reflCount, reflStride bytes apart: 9 floats of corners, reflectivity, kind), instance mask 2, with
    // their parameters in reflParams. One TLAS of both. False if there's nothing to build.
    bool BuildRtScene(RtSlot& s, const void* positions, size_t vertexStride, size_t triangleStride, uint32_t n,
                      const float* reflectors = nullptr, size_t reflStride = 0, uint32_t reflCount = 0) {
        if (n == 0) {
            return false;
        }
        EnsureHostBuffer(s.vertices, (VkDeviceSize)n * 9 * sizeof(float),
                         VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                             VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT);
        float* dst = static_cast<float*>(s.vertices.mapped);
        const uint8_t* src = reinterpret_cast<const uint8_t*>(positions);
        if (vertexStride == 3 * sizeof(float) && triangleStride == 9 * sizeof(float)) {
            memcpy(dst, src, (size_t)n * 9 * sizeof(float));
        } else {
            for (uint32_t t = 0; t < n; t++) {
                const uint8_t* tri = src + (size_t)t * triangleStride;
                for (int k = 0; k < 3; k++) {
                    memcpy(dst, tri + (size_t)k * vertexStride, 3 * sizeof(float));
                    dst += 3;
                }
            }
        }
        vmaFlushAllocation(allocator, s.vertices.alloc, 0, VK_WHOLE_SIZE);

        const bool withRefl = (reflectors != nullptr) && (reflCount > 0);
        if (withRefl) {
            EnsureHostBuffer(s.reflVertices, (VkDeviceSize)reflCount * 9 * sizeof(float),
                             VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                                 VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT);
            EnsureHostBuffer(s.reflParams, (VkDeviceSize)reflCount * 8 * sizeof(float),
                             VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            float* rv = static_cast<float*>(s.reflVertices.mapped);
            float* rp = static_cast<float*>(s.reflParams.mapped);
            const uint8_t* rs = reinterpret_cast<const uint8_t*>(reflectors);
            for (uint32_t k = 0; k < reflCount; k++) {
                const float* r = reinterpret_cast<const float*>(rs + (size_t)k * reflStride);
                memcpy(rv + (size_t)k * 9, r, 9 * sizeof(float));
                const float e1[3] = { r[3] - r[0], r[4] - r[1], r[5] - r[2] };
                const float e2[3] = { r[6] - r[0], r[7] - r[1], r[8] - r[2] };
                float nrm[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
                                 e1[0] * e2[1] - e1[1] * e2[0] };
                const float len = sqrtf(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2]);
                if (len > 1e-6f) {
                    nrm[0] /= len;
                    nrm[1] /= len;
                    nrm[2] /= len;
                } else {
                    nrm[0] = 0.0f;
                    nrm[1] = 1.0f;
                    nrm[2] = 0.0f;
                }
                float* o = rp + (size_t)k * 8;
                o[0] = nrm[0];
                o[1] = nrm[1];
                o[2] = nrm[2];
                o[3] = std::clamp(r[9], 0.0f, 1.0f);
                o[4] = r[10];
                o[5] = o[6] = o[7] = 0.0f;
            }
            vmaFlushAllocation(allocator, s.reflVertices.alloc, 0, VK_WHOLE_SIZE);
            vmaFlushAllocation(allocator, s.reflParams.alloc, 0, VK_WHOLE_SIZE);
        }

        // Bottom levels: opaque triangles, both faces.
        struct BlasBuild {
            VkAccelerationStructureGeometryKHR geom{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR };
            VkAccelerationStructureBuildGeometryInfoKHR info{
                VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR
            };
            VkAccelerationStructureBuildSizesInfoKHR sizes{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR };
            uint32_t count = 0;
        };
        auto prepare = [this](BlasBuild& b, BufferVk& verts, uint32_t count, VkAccelerationStructureKHR& as,
                              BufferVk& asBuf) {
            b.count = count;
            b.geom.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
            b.geom.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
            b.geom.geometry.triangles = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR };
            b.geom.geometry.triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
            b.geom.geometry.triangles.vertexData.deviceAddress = BufferAddress(verts);
            b.geom.geometry.triangles.vertexStride = 3 * sizeof(float);
            b.geom.geometry.triangles.maxVertex = count * 3 - 1;
            b.geom.geometry.triangles.indexType = VK_INDEX_TYPE_NONE_KHR;
            b.info.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
            b.info.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
            b.info.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
            b.info.geometryCount = 1;
            b.info.pGeometries = &b.geom;
            vkGetAccelerationStructureBuildSizesKHR(device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &b.info,
                                                    &count, &b.sizes);
            EnsureAs(as, asBuf, b.sizes.accelerationStructureSize, VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR);
            b.info.dstAccelerationStructure = as;
        };
        BlasBuild scene, refl;
        prepare(scene, s.vertices, n, s.blas, s.blasBuf);
        if (withRefl) {
            prepare(refl, s.reflVertices, reflCount, s.reflBlas, s.reflBlasBuf);
        }

        // Top level: the scene (and the reflectors), untransformed (the triangles are already in world space).
        const uint32_t instanceCount = withRefl ? 2 : 1;
        EnsureHostBuffer(s.instances, sizeof(VkAccelerationStructureInstanceKHR) * 2,
                         VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                             VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT);
        VkAccelerationStructureInstanceKHR inst[2] = {};
        for (uint32_t k = 0; k < instanceCount; k++) {
            inst[k].transform.matrix[0][0] = 1.0f;
            inst[k].transform.matrix[1][1] = 1.0f;
            inst[k].transform.matrix[2][2] = 1.0f;
            inst[k].instanceCustomIndex = k;
            inst[k].mask = (k == 0) ? 0x01 : 0x02;
            inst[k].flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
            VkAccelerationStructureDeviceAddressInfoKHR adi{
                VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR
            };
            adi.accelerationStructure = (k == 0) ? s.blas : s.reflBlas;
            inst[k].accelerationStructureReference = vkGetAccelerationStructureDeviceAddressKHR(device, &adi);
        }
        memcpy(s.instances.mapped, inst, sizeof(inst[0]) * instanceCount);
        vmaFlushAllocation(allocator, s.instances.alloc, 0, VK_WHOLE_SIZE);

        VkAccelerationStructureGeometryKHR instGeom{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR };
        instGeom.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
        instGeom.geometry.instances = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR };
        instGeom.geometry.instances.data.deviceAddress = BufferAddress(s.instances);
        VkAccelerationStructureBuildGeometryInfoKHR tlasInfo{
            VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR
        };
        tlasInfo.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
        tlasInfo.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        tlasInfo.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        tlasInfo.geometryCount = 1;
        tlasInfo.pGeometries = &instGeom;
        VkAccelerationStructureBuildSizesInfoKHR tlasSizes{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR };
        vkGetAccelerationStructureBuildSizesKHR(device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &tlasInfo,
                                                &instanceCount, &tlasSizes);
        EnsureAs(s.tlas, s.tlasBuf, tlasSizes.accelerationStructureSize, VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR);

        // One scratch buffer, for every build (one after the other).
        VkDeviceSize scratchNeed = std::max(scene.sizes.buildScratchSize, tlasSizes.buildScratchSize);
        if (withRefl) {
            scratchNeed = std::max(scratchNeed, refl.sizes.buildScratchSize);
        }
        scratchNeed += asScratchAlign;
        if (s.scratch.buffer == VK_NULL_HANDLE || s.scratch.size < scratchNeed) {
            DeferDestroyBuffer(s.scratch);
            s.scratch = CreateDeviceBuffer(std::max<VkDeviceSize>(scratchNeed + scratchNeed / 2, 64 * 1024),
                                           VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT);
        }
        const VkDeviceAddress scratch = (BufferAddress(s.scratch) + asScratchAlign - 1) & ~(asScratchAlign - 1);

        VkCommandBuffer cmd = Cmd();
        for (BlasBuild* b : { &scene, &refl }) {
            if (b->count == 0) {
                continue;
            }
            b->info.scratchData.deviceAddress = scratch;
            VkAccelerationStructureBuildRangeInfoKHR range{ b->count, 0, 0, 0 };
            const VkAccelerationStructureBuildRangeInfoKHR* ranges = &range;
            vkCmdBuildAccelerationStructuresKHR(cmd, 1, &b->info, &ranges);
            FullBarrier(); // built (and the scratch free) before the next build
        }
        tlasInfo.dstAccelerationStructure = s.tlas;
        tlasInfo.scratchData.deviceAddress = scratch;
        VkAccelerationStructureBuildRangeInfoKHR tlasRange{ instanceCount, 0, 0, 0 };
        const VkAccelerationStructureBuildRangeInfoKHR* tlasRanges = &tlasRange;
        vkCmdBuildAccelerationStructuresKHR(cmd, 1, &tlasInfo, &tlasRanges);
        FullBarrier(); // ... and the TLAS before a pass traces it
        return true;
    }

    // The shadow pass's pipeline for this colour target (format, samples) and depth kind.
    // pass 0: trace (into rtTarget, no blending); pass 1: composite (multiplied into the colour); pass 2: reflections
    // (premultiplied, over the colour); pass 3: AO trace; passes 4-6: the glow's halo (the last added to the colour).
    VkPipeline GetRtPipeline(int pass, VkFormat color, VkSampleCountFlagBits samples, bool msDepth) {
        const int shader = pass * 2 + (msDepth ? 1 : 0);
        auto key = std::make_tuple(color, samples, shader);
        auto it = rtPipelines.find(key);
        if (it != rtPipelines.end()) {
            return it->second;
        }
        VkPipelineShaderStageCreateInfo stages[2] = { { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO },
                                                      { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO } };
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = rtVs;
        stages[0].pName = "main";
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = rtFs[shader];
        stages[1].pName = "main";
        VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        VkPipelineInputAssemblyStateCreateInfo ia{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vps{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
        vps.viewportCount = 1;
        vps.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
        ms.rasterizationSamples = samples;
        VkPipelineDepthStencilStateCreateInfo ds{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
        // The colour already there, times the shadow (alpha untouched).
        VkPipelineColorBlendAttachmentState att{};
        const bool toPicture = pass == 1 || pass == 2 || pass == 6 || pass == 8;
        att.blendEnable = toPicture ? VK_TRUE : VK_FALSE;
        att.srcColorBlendFactor = (pass == 1) ? VK_BLEND_FACTOR_DST_COLOR : VK_BLEND_FACTOR_ONE;
        att.dstColorBlendFactor = (pass == 1)   ? VK_BLEND_FACTOR_ZERO
                                  : (pass == 2) ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA
                                                : VK_BLEND_FACTOR_ONE;
        att.colorBlendOp = VK_BLEND_OP_ADD;
        att.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        att.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        att.alphaBlendOp = VK_BLEND_OP_ADD;
        att.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;
        if (toPicture || pass >= 4) {
            att.colorWriteMask |= VK_COLOR_COMPONENT_B_BIT;
        }
        if (pass == 7) {
            att.colorWriteMask |= VK_COLOR_COMPONENT_A_BIT;
        }
        VkPipelineColorBlendStateCreateInfo cb{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
        cb.attachmentCount = 1;
        cb.pAttachments = &att;
        VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        VkPipelineDynamicStateCreateInfo dy{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
        dy.dynamicStateCount = 2;
        dy.pDynamicStates = dyn;
        VkPipelineRenderingCreateInfo pr{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
        pr.colorAttachmentCount = 1;
        pr.pColorAttachmentFormats = &color;
        VkGraphicsPipelineCreateInfo pci{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        pci.pNext = &pr;
        pci.stageCount = 2;
        pci.pStages = stages;
        pci.pVertexInputState = &vi;
        pci.pInputAssemblyState = &ia;
        pci.pViewportState = &vps;
        pci.pRasterizationState = &rs;
        pci.pMultisampleState = &ms;
        pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &cb;
        pci.pDynamicState = &dy;
        pci.layout = rtPipelineLayout[pass];
        VkPipeline p = VK_NULL_HANDLE;
        VK_CHECK(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &p));
        rtPipelines[key] = p;
        return p;
    }

    // The material pass's pipeline: what writes depth sets the whole pixel, what doesn't adds its glow (the most of it).
    VkPipeline GetRtMaterialPipeline(bool translucent, bool msDepth) {
        VkPipeline& p = rtMaterialPipelines[(translucent ? 2 : 0) + (msDepth ? 1 : 0)];
        if (p != VK_NULL_HANDLE) {
            return p;
        }
        VkPipelineShaderStageCreateInfo stages[2] = { { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO },
                                                      { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO } };
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = rtMaterialVs;
        stages[0].pName = "main";
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = rtMaterialFs[msDepth ? 1 : 0];
        stages[1].pName = "main";
        VkVertexInputBindingDescription binding{ 0, sizeof(RtMaterialVertex), VK_VERTEX_INPUT_RATE_VERTEX };
        VkVertexInputAttributeDescription attrs[3] = {
            { 0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(RtMaterialVertex, pos) },
            { 1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(RtMaterialVertex, uv) }, // uv and uv2
            { 2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(RtMaterialVertex, normal) },
        };
        VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &binding;
        vi.vertexAttributeDescriptionCount = 3;
        vi.pVertexAttributeDescriptions = attrs;
        VkPipelineInputAssemblyStateCreateInfo ia{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vps{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
        vps.viewportCount = 1;
        vps.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        rs.depthClampEnable = depthClamp ? VK_TRUE : VK_FALSE; // as the game's draws
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
        VkPipelineColorBlendAttachmentState att{};
        att.blendEnable = translucent ? VK_TRUE : VK_FALSE;
        att.srcColorBlendFactor = att.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        att.srcAlphaBlendFactor = att.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        att.colorBlendOp = att.alphaBlendOp = VK_BLEND_OP_MAX;
        att.colorWriteMask = VK_COLOR_COMPONENT_R_BIT;
        if (!translucent) {
            att.colorWriteMask |= VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        }
        VkPipelineColorBlendStateCreateInfo cb{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
        cb.attachmentCount = 1;
        cb.pAttachments = &att;
        VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        VkPipelineDynamicStateCreateInfo dy{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
        dy.dynamicStateCount = 2;
        dy.pDynamicStates = dyn;
        VkPipelineRenderingCreateInfo pr{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
        pr.colorAttachmentCount = 1;
        pr.pColorAttachmentFormats = &kRtMaterialFormat;
        VkGraphicsPipelineCreateInfo pci{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        pci.pNext = &pr;
        pci.stageCount = 2;
        pci.pStages = stages;
        pci.pVertexInputState = &vi;
        pci.pInputAssemblyState = &ia;
        pci.pViewportState = &vps;
        pci.pRasterizationState = &rs;
        pci.pMultisampleState = &ms;
        pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &cb;
        pci.pDynamicState = &dy;
        pci.layout = rtMaterialLayout;
        VK_CHECK(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &p));
        return p;
    }

    // The picture so far, single-sampled, into rtColorCopy, ready to read. Outside rendering.
    void CopyColor(ImageVk& color) {
        if (rtColorCopy.image == VK_NULL_HANDLE || rtColorCopy.width != color.width ||
            rtColorCopy.height != color.height || rtColorCopy.format != color.format) {
            DeferDestroyImage(rtColorCopy);
            rtColorCopy = CreateImage(color.width, color.height, color.format,
                                          VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                          VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        }
        VkCommandBuffer cmd = Cmd();
        Transition(color, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        Transition(rtColorCopy, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        const VkImageSubresourceLayers layers{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        if (color.samples != VK_SAMPLE_COUNT_1_BIT) {
            VkImageResolve r{ layers, { 0, 0, 0 }, layers, { 0, 0, 0 }, { color.width, color.height, 1 } };
            vkCmdResolveImage(cmd, color.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rtColorCopy.image,
                              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
        } else {
            VkImageCopy c{ layers, { 0, 0, 0 }, layers, { 0, 0, 0 }, { color.width, color.height, 1 } };
            vkCmdCopyImage(cmd, color.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rtColorCopy.image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
        }
        Transition(rtColorCopy, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }

    // One full-screen pass of the glow's halo (4-6) into `target`, reading one or two images.
    void RtGlowDraw(int pass, ImageVk& target, const VkRect2D& area, const float params[3], VkSampler sampler,
                    ImageVk& first, ImageVk* second) {
        VkCommandBuffer cmd = Cmd();
        Transition(first, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        if (second != nullptr) {
            Transition(*second, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        Transition(target, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        FullBarrier();
        VkRenderingAttachmentInfo att{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        att.imageView = target.view;
        att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        att.loadOp = (pass == 6) ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
        ri.renderArea = { { 0, 0 }, { target.width, target.height } };
        ri.layerCount = 1;
        ri.colorAttachmentCount = 1;
        ri.pColorAttachments = &att;
        const VkViewport vp{ 0.0f, 0.0f, (float)target.width, (float)target.height, 0.0f, 1.0f };
        vkCmdBeginRendering(cmd, &ri);
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &area);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, GetRtPipeline(pass, target.format, target.samples, false));
        VkDescriptorImageInfo info[2] = { { sampler, first.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
                                          { sampler, second != nullptr ? second->view : VK_NULL_HANDLE,
                                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } };
        VkWriteDescriptorSet writes[2] = { { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET },
                                           { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET } };
        for (uint32_t k = 0; k < 2; k++) {
            writes[k].dstBinding = k;
            writes[k].descriptorCount = 1;
            writes[k].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[k].pImageInfo = &info[k];
        }
        vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, rtPipelineLayout[pass], 0,
                                  second != nullptr ? 2 : 1, writes);
        RtShadowPush push{};
        memcpy(push.params, params, 3 * sizeof(float));
        vkCmdPushConstants(cmd, rtPipelineLayout[pass], VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
    }

    // The shadow pass's shaders and layouts, the first time it runs. False if they can't be made.
    bool EnsureRtPipelineObjects() {
        if (rtVs != VK_NULL_HANDLE) {
            return true;
        }
        if (rtFailed) {
            return false;
        }
        auto makeModule = [this](const std::vector<uint32_t>& spirv) {
            VkShaderModule m = VK_NULL_HANDLE;
            if (spirv.empty()) {
                return m;
            }
            VkShaderModuleCreateInfo ci{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
            ci.codeSize = spirv.size() * sizeof(uint32_t);
            ci.pCode = spirv.data();
            VK_CHECK(vkCreateShaderModule(device, &ci, nullptr, &m));
            return m;
        };
        VkShaderModule vs = makeModule(CompileGlsl(kRtShadowVs, true));
        VkShaderModule fs[kRtPasses * 2] = { makeModule(CompileGlsl(RtTraceFs(false), false)),
                                             makeModule(CompileGlsl(RtTraceFs(true), false)),
                                             makeModule(CompileGlsl(RtCompositeFs(false), false)),
                                             makeModule(CompileGlsl(RtCompositeFs(true), false)),
                                             makeModule(CompileGlsl(RtReflectFs(false), false)),
                                             makeModule(CompileGlsl(RtReflectFs(true), false)),
                                             makeModule(CompileGlsl(RtAoFs(false), false)),
                                             makeModule(CompileGlsl(RtAoFs(true), false)),
                                             makeModule(CompileGlsl(RtGlowExtractFs(), false)),
                                             VK_NULL_HANDLE, // (the halo's passes don't read the depth)
                                             makeModule(CompileGlsl(RtGlowBlurFs(), false)),
                                             VK_NULL_HANDLE,
                                             makeModule(CompileGlsl(RtGlowAddFs(), false)),
                                             VK_NULL_HANDLE,
                                             makeModule(CompileGlsl(RtGlowLightFs(false), false)),
                                             makeModule(CompileGlsl(RtGlowLightFs(true), false)),
                                             makeModule(CompileGlsl(RtGlowLightAddFs(false), false)),
                                             makeModule(CompileGlsl(RtGlowLightAddFs(true), false)) };
        VkShaderModule mat[3] = { makeModule(CompileGlsl(kRtMaterialVs, true)),
                                  makeModule(CompileGlsl(RtMaterialFs(false), false)),
                                  makeModule(CompileGlsl(RtMaterialFs(true), false)) };
        bool ok = vs != VK_NULL_HANDLE;
        for (int i = 0; i < kRtPasses * 2; i++) {
            ok = ok && (fs[i] != VK_NULL_HANDLE || (i >= 8 && i < 14 && (i & 1)));
        }
        for (VkShaderModule m : mat) {
            ok = ok && (m != VK_NULL_HANDLE);
        }
        if (!ok) {
            if (vs != VK_NULL_HANDLE) {
                vkDestroyShaderModule(device, vs, nullptr);
            }
            for (VkShaderModule m : fs) {
                if (m != VK_NULL_HANDLE) {
                    vkDestroyShaderModule(device, m, nullptr);
                }
            }
            for (VkShaderModule m : mat) {
                if (m != VK_NULL_HANDLE) {
                    vkDestroyShaderModule(device, m, nullptr);
                }
            }
            SPDLOG_ERROR("Vulkan: the ray-traced lighting shaders didn't compile; ray-traced lighting is off");
            rtFailed = true;
            return false;
        }
        rtVs = vs;
        for (int i = 0; i < kRtPasses * 2; i++) {
            rtFs[i] = fs[i];
        }
        rtMaterialVs = mat[0];
        rtMaterialFs[0] = mat[1];
        rtMaterialFs[1] = mat[2];
        {
            VkDescriptorSetLayoutBinding b[4] = {};
            for (uint32_t k = 0; k < 4; k++) { // texture, depth, the other texture, map
                b[k] = { k, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
            }
            VkDescriptorSetLayoutCreateInfo dsl{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
            dsl.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
            dsl.bindingCount = 4;
            dsl.pBindings = b;
            vkCreateDescriptorSetLayout(device, &dsl, nullptr, &rtMaterialSetLayout);
            VkPushConstantRange pcr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(RtMaterialPush) };
            VkPipelineLayoutCreateInfo pli{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
            pli.setLayoutCount = 1;
            pli.pSetLayouts = &rtMaterialSetLayout;
            pli.pushConstantRangeCount = 1;
            pli.pPushConstantRanges = &pcr;
            vkCreatePipelineLayout(device, &pli, nullptr, &rtMaterialLayout);
        }
        for (int i = 0; i < kRtPasses; i++) {
            const bool traces = i == 0 || i == 2 || i == 3 || i == 7;
            VkDescriptorSetLayoutBinding b[5] = {
                { 0, traces ? VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                  1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
                { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
                { 2, (i == 7) ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
                  VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
                { 3, (i == 2) ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
                  VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
                { 4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
            };
            VkDescriptorSetLayoutCreateInfo dsl{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
            dsl.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
            dsl.bindingCount = (i == 2) ? 5 : (i == 1 || i == 8) ? 4 : (i == 7) ? 3 : 2;
            dsl.pBindings = b;
            vkCreateDescriptorSetLayout(device, &dsl, nullptr, &rtSetLayout[i]);
            VkPushConstantRange pcr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(RtShadowPush) };
            VkPipelineLayoutCreateInfo pli{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
            pli.setLayoutCount = 1;
            pli.pSetLayouts = &rtSetLayout[i];
            pli.pushConstantRangeCount = 1;
            pli.pPushConstantRanges = &pcr;
            vkCreatePipelineLayout(device, &pli, nullptr, &rtPipelineLayout[i]);
        }
        VkSamplerCreateInfo si{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
        si.magFilter = VK_FILTER_NEAREST;
        si.minFilter = VK_FILTER_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        vkCreateSampler(device, &si, nullptr, &rtDepthSampler);
        return true;
    }

    void DestroyBufferNow(BufferVk& b) {
        if (b.buffer != VK_NULL_HANDLE) {
            vmaDestroyBuffer(allocator, b.buffer, b.alloc);
        }
        b = BufferVk{};
    }

    ImageVk CreateImage(uint32_t w, uint32_t h, VkFormat format, VkImageUsageFlags usage, VkSampleCountFlagBits samples,
                        VkImageAspectFlags aspect) {
        ImageVk img;
        VkImageCreateInfo ii{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = format;
        ii.extent = { w, h, 1 };
        ii.mipLevels = 1;
        ii.arrayLayers = 1;
        ii.samples = samples;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = usage;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VmaAllocationCreateInfo ai{};
        ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        VK_CHECK(vmaCreateImage(allocator, &ii, &ai, &img.image, &img.alloc, nullptr));
        VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vi.image = img.image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = format;
        vi.subresourceRange = { aspect, 0, 1, 0, 1 };
        VK_CHECK(vkCreateImageView(device, &vi, nullptr, &img.view));
        img.format = format;
        img.width = w;
        img.height = h;
        img.samples = samples;
        img.aspect = aspect;
        return img;
    }

    void Transition(ImageVk& img, VkImageLayout layout) {
        if (img.image == VK_NULL_HANDLE || (img.layout == layout && layout != VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)) {
            return;
        }
        VkImageMemoryBarrier2 b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
        b.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
        b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        b.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
        b.oldLayout = img.layout;
        b.newLayout = layout;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = img.image;
        b.subresourceRange = { img.aspect, 0, 1, 0, 1 };
        VkDependencyInfo dep{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
        dep.imageMemoryBarrierCount = 1;
        dep.pImageMemoryBarriers = &b;
        vkCmdPipelineBarrier2(Cmd(), &dep);
        img.layout = layout;
    }

    // Orders everything before against everything after. Used where Fast3D's immediate style leaves no finer
    // dependency to name (between two renderings into the same image, after uploads and copies).
    void FullBarrier() {
        VkMemoryBarrier2 mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
        mb.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        mb.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
        mb.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        mb.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
        VkDependencyInfo dep{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(Cmd(), &dep);
    }

    void ResetBoundState() {
        boundPipeline = VK_NULL_HANDLE;
        viewportDirty = true;
        lastDepthTest = -1;
        lastDepthWrite = -1;
        lastCompare = -1;
        lastBias = -1;
    }

    // Opens the frame's command buffer, waiting for its previous use to finish.
    void EnsureRecording() {
        if (recording) {
            return;
        }
        FrameVk& f = Frame();
        vkWaitForFences(device, 1, &f.fence, VK_TRUE, UINT64_MAX);
        CollectGarbage();
        vkResetCommandPool(device, f.pool, 0);
        VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(f.cmd, &bi);
        f.vertexChunk = 0;
        f.vertexOffset = 0;
        f.rtSlot = 0;
        recording = true;
        ResetBoundState();
    }

    void EndRendering() {
        if (rendering) {
            vkCmdEndRendering(Cmd());
            rendering = false;
        }
    }

    // Submits what's recorded. The acquire semaphore goes with the first submission after an acquire; the present's
    // semaphore with the frame's last.
    void Submit(VkSemaphore signal) {
        EndRendering();
        FrameVk& f = Frame();
        vkEndCommandBuffer(f.cmd);
        VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
        VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        if (acquireWaitPending) {
            si.waitSemaphoreCount = 1;
            si.pWaitSemaphores = &f.acquired;
            si.pWaitDstStageMask = &waitStage;
            acquireWaitPending = false;
        }
        si.commandBufferCount = 1;
        si.pCommandBuffers = &f.cmd;
        if (signal != VK_NULL_HANDLE) {
            si.signalSemaphoreCount = 1;
            si.pSignalSemaphores = &signal;
        }
        vkResetFences(device, 1, &f.fence);
        VK_CHECK(vkQueueSubmit(queue, 1, &si, f.fence));
        f.lastSerial = ++submitSerial;
        recording = false;
    }

    // For readbacks: runs everything recorded so far and waits for it, then reopens the command buffer.
    void SubmitAndWait() {
        if (!recording) {
            EnsureRecording();
        }
        Submit(VK_NULL_HANDLE);
        vkWaitForFences(device, 1, &Frame().fence, VK_TRUE, UINT64_MAX);
        EnsureRecording();
    }

    void CreateSwapchain() {
        VkSurfaceCapabilitiesKHR caps{};
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &caps);
        VkExtent2D extent = caps.currentExtent;
        if (extent.width == UINT32_MAX) {
            int w = 0;
            int h = 0;
            SDL_Vulkan_GetDrawableSize(window, &w, &h);
            extent.width = std::clamp<uint32_t>(wantedWidth ? wantedWidth : (uint32_t)w, caps.minImageExtent.width,
                                                caps.maxImageExtent.width);
            extent.height = std::clamp<uint32_t>(wantedHeight ? wantedHeight : (uint32_t)h, caps.minImageExtent.height,
                                                 caps.maxImageExtent.height);
        }
        swapchainDirty = false;
        if (extent.width == 0 || extent.height == 0) {
            swapchainExtent = extent; // minimized: nothing to draw into until it comes back
            return;
        }

        uint32_t count = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &count, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(count);
        vkGetPhysicalDeviceSurfaceFormatsKHR(gpu, surface, &count, formats.data());
        VkSurfaceFormatKHR chosen =
            formats.empty() ? VkSurfaceFormatKHR{ VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR }
                            : formats[0];
        for (const auto& f : formats) {
            if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) &&
                f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                chosen = f;
                break;
            }
        }

        vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, surface, &count, nullptr);
        std::vector<VkPresentModeKHR> modes(count);
        vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, surface, &count, modes.data());
        VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
        if (!vsync) {
            for (VkPresentModeKHR m : { VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR }) {
                if (std::find(modes.begin(), modes.end(), m) != modes.end()) {
                    mode = m;
                    break;
                }
            }
        }

        uint32_t imageCount = std::max(caps.minImageCount + 1, 2u);
        if (caps.maxImageCount != 0) {
            imageCount = std::min(imageCount, caps.maxImageCount);
        }

        VkSwapchainCreateInfoKHR ci{ VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
        ci.surface = surface;
        ci.minImageCount = imageCount;
        ci.imageFormat = chosen.format;
        ci.imageColorSpace = chosen.colorSpace;
        ci.imageExtent = extent;
        ci.imageArrayLayers = 1;
        ci.imageUsage =
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
            (caps.supportedUsageFlags & (VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT));
        swapchainCopyable = (ci.imageUsage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
        ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ci.preTransform = caps.currentTransform;
        ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        ci.presentMode = mode;
        ci.clipped = VK_TRUE;
        ci.oldSwapchain = swapchain;
        VkSwapchainKHR newSwapchain = VK_NULL_HANDLE;
        VK_CHECK(vkCreateSwapchainKHR(device, &ci, nullptr, &newSwapchain));
        DestroySwapchainImages();
        if (swapchain != VK_NULL_HANDLE) {
            vkDestroySwapchainKHR(device, swapchain, nullptr);
        }
        swapchain = newSwapchain;
        swapchainFormat = chosen.format;
        swapchainExtent = extent;

        vkGetSwapchainImagesKHR(device, swapchain, &count, nullptr);
        std::vector<VkImage> images(count);
        vkGetSwapchainImagesKHR(device, swapchain, &count, images.data());
        for (VkImage image : images) {
            ImageVk img;
            img.image = image;
            img.owned = false;
            img.format = swapchainFormat;
            img.width = extent.width;
            img.height = extent.height;
            VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
            vi.image = image;
            vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
            vi.format = swapchainFormat;
            vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            VK_CHECK(vkCreateImageView(device, &vi, nullptr, &img.view));
            swapchainImages.push_back(img);
            VkSemaphoreCreateInfo si{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
            VkSemaphore sem;
            vkCreateSemaphore(device, &si, nullptr, &sem);
            renderDone.push_back(sem);
        }
        swapchainDepth = CreateImage(extent.width, extent.height, depthFormat,
                                     VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                         VK_IMAGE_USAGE_SAMPLED_BIT, // the shadow pass reads it
                                     VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        FramebufferVk& fb0 = framebuffers[0];
        fb0.width = extent.width;
        fb0.height = extent.height;
        if (imguiReady) {
            ImGui_ImplVulkan_SetMinImageCount(std::max(caps.minImageCount, 2u));
        }
    }

    void DestroySwapchainImages() {
        for (auto& img : swapchainImages) {
            vkDestroyImageView(device, img.view, nullptr);
        }
        swapchainImages.clear();
        for (VkSemaphore s : renderDone) {
            vkDestroySemaphore(device, s, nullptr);
        }
        renderDone.clear();
        DestroyImageNow(swapchainDepth);
    }

    void RebuildSwapchain() {
        if (recording) {
            SubmitAndWait();
        }
        vkDeviceWaitIdle(device);
        CreateSwapchain();
    }

    // Acquires this frame's swapchain image (framebuffer 0) once. False while there's nothing to draw into.
    bool AcquireIfNeeded() {
        if (imageIndex != UINT32_MAX) {
            return true;
        }
        if (swapchainDirty || swapchain == VK_NULL_HANDLE) {
            RebuildSwapchain();
        }
        if (swapchain == VK_NULL_HANDLE || swapchainExtent.width == 0) {
            return false;
        }
        for (int attempt = 0; attempt < 2; attempt++) {
            VkResult r =
                vkAcquireNextImageKHR(device, swapchain, UINT64_MAX, Frame().acquired, VK_NULL_HANDLE, &imageIndex);
            if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) {
                acquireWaitPending = true;
                swapchainImages[imageIndex].layout = VK_IMAGE_LAYOUT_UNDEFINED;
                return true;
            }
            imageIndex = UINT32_MAX;
            if (r == VK_ERROR_OUT_OF_DATE_KHR) {
                RebuildSwapchain();
                if (swapchain == VK_NULL_HANDLE || swapchainExtent.width == 0) {
                    return false;
                }
                continue;
            }
            SPDLOG_ERROR("Vulkan: vkAcquireNextImageKHR failed ({})", static_cast<int>(r));
            return false;
        }
        return false;
    }

    ImageVk& ColorTarget(int fbId) {
        FramebufferVk& fb = framebuffers[fbId];
        if (fbId == 0) {
            return swapchainImages[imageIndex];
        }
        return fb.msaa > 1 ? fb.msaaColor : textures[fb.texId].img;
    }

    ImageVk* DepthTarget(int fbId) {
        FramebufferVk& fb = framebuffers[fbId];
        // Framebuffer 0 always renders with its depth image: ImGui's pipeline is made for that format.
        if (!fb.hasDepth && fbId != 0) {
            return nullptr;
        }
        ImageVk* d = (fbId == 0) ? &swapchainDepth : &fb.depth;
        return d->image != VK_NULL_HANDLE ? d : nullptr;
    }

    // Starts rendering into the current framebuffer if it isn't already. False if it can't (no swapchain image).
    bool EnsureRendering() {
        EnsureRecording();
        if (rendering) {
            return true;
        }
        if (currentFb == 0 && !AcquireIfNeeded()) {
            return false;
        }
        FramebufferVk& fb = framebuffers[currentFb];
        // Every other framebuffer becomes sampleable (the game's, shown by ImGui; any a later draw samples).
        for (size_t i = 1; i < framebuffers.size(); i++) {
            if ((int)i == currentFb) {
                continue;
            }
            ImageVk& img = textures[framebuffers[i].texId].img;
            if (img.image != VK_NULL_HANDLE && img.layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
                Transition(img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            }
        }
        ImageVk& color = ColorTarget(currentFb);
        if (color.image == VK_NULL_HANDLE) {
            return false;
        }
        Transition(color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        ImageVk* depth = DepthTarget(currentFb);
        if (depth != nullptr) {
            Transition(*depth, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
        }
        const bool depthResolve = depth != nullptr && currentFb != 0 && fb.msaa > 1 && fb.depthResolve.image;
        if (depthResolve) {
            Transition(fb.depthResolve, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
        }

        VkRenderingAttachmentInfo colorAtt{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        colorAtt.imageView = color.view;
        colorAtt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingAttachmentInfo depthAtt{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        if (depth != nullptr) {
            depthAtt.imageView = depth->view;
            depthAtt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
            depthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            depthAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            if (depthResolve) {
                // Keeps a single-sample copy for GetPixelDepth, which can't read a multisampled image.
                depthAtt.resolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
                depthAtt.resolveImageView = fb.depthResolve.view;
                depthAtt.resolveImageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
            }
        }
        FullBarrier();
        VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
        ri.renderArea = { { 0, 0 }, { color.width, color.height } };
        ri.layerCount = 1;
        ri.colorAttachmentCount = 1;
        ri.pColorAttachments = &colorAtt;
        ri.pDepthAttachment = depth != nullptr ? &depthAtt : nullptr;
        vkCmdBeginRendering(Cmd(), &ri);
        rendering = true;
        viewportDirty = true;
        return true;
    }

    // The framebuffer's single-sample colour image, resolving its multisampled one first (outside rendering).
    ImageVk* ResolvedColor(int fbId) {
        if (fbId == 0) {
            return imageIndex != UINT32_MAX ? &swapchainImages[imageIndex] : nullptr;
        }
        FramebufferVk& fb = framebuffers[fbId];
        ImageVk& color = textures[fb.texId].img;
        if (color.image == VK_NULL_HANDLE) {
            return nullptr;
        }
        if (fb.msaa > 1 && fb.msaaColor.image != VK_NULL_HANDLE) {
            Transition(fb.msaaColor, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            Transition(color, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            VkImageResolve region{};
            region.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            region.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            region.extent = { std::min(color.width, fb.msaaColor.width), std::min(color.height, fb.msaaColor.height),
                              1 };
            vkCmdResolveImage(Cmd(), fb.msaaColor.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, color.image,
                              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        }
        return &color;
    }

    void Blit(ImageVk& src, ImageVk& dst, int32_t sx0, int32_t sy0, int32_t sx1, int32_t sy1, int32_t dx0, int32_t dy0,
              int32_t dx1, int32_t dy1) {
        Transition(src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        Transition(dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkImageBlit region{};
        region.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.srcOffsets[0] = { sx0, sy0, 0 };
        region.srcOffsets[1] = { sx1, sy1, 1 };
        region.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.dstOffsets[0] = { dx0, dy0, 0 };
        region.dstOffsets[1] = { dx1, dy1, 1 };
        vkCmdBlitImage(Cmd(), src.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst.image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region, VK_FILTER_NEAREST);
    }

    // Offscreen colour images go back to being sampleable after a transfer.
    void SettleAfterTransfer(ImageVk& img) {
        if (img.owned && img.aspect == VK_IMAGE_ASPECT_COLOR_BIT && img.samples == VK_SAMPLE_COUNT_1_BIT) {
            Transition(img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
    }

    VkSampler GetSampler(bool linear, VkSamplerAddressMode u, VkSamplerAddressMode v) {
        const uint32_t key = (linear ? 1u : 0u) | ((uint32_t)u << 1) | ((uint32_t)v << 5);
        auto it = samplers.find(key);
        if (it != samplers.end()) {
            return it->second;
        }
        VkSamplerCreateInfo si{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
        si.magFilter = linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        si.minFilter = si.magFilter;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = u;
        si.addressModeV = v;
        si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        si.maxLod = VK_LOD_CLAMP_NONE;
        VkSampler s;
        VK_CHECK(vkCreateSampler(device, &si, nullptr, &s));
        samplers[key] = s;
        return s;
    }

    VkSampler TextureSampler(const TextureVk& t) {
        const bool linear = t.linear && filterMode == FILTER_LINEAR;
        return GetSampler(linear, CmToVk(t.cms, mirrorClamp), CmToVk(t.cmt, mirrorClamp));
    }

    VkPipeline GetPipeline(ShaderProgramVulkan* prg, bool blend, VkFormat color, VkFormat depth,
                           VkSampleCountFlagBits samples) {
        PipelineKey key{ prg, blend, color, depth, samples };
        auto it = pipelines.find(key);
        if (it != pipelines.end()) {
            return it->second;
        }

        VkPipelineShaderStageCreateInfo stages[2] = { { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO },
                                                      { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO } };
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = prg->vs;
        stages[0].pName = "main";
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = prg->fs;
        stages[1].pName = "main";

        VkVertexInputBindingDescription binding{ 0, (uint32_t)prg->numFloats * (uint32_t)sizeof(float),
                                                 VK_VERTEX_INPUT_RATE_VERTEX };
        std::vector<VkVertexInputAttributeDescription> attrs;
        uint32_t offset = 0;
        for (size_t i = 0; i < prg->attribSizes.size(); i++) {
            static const VkFormat kFormats[5] = { VK_FORMAT_UNDEFINED, VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32G32_SFLOAT,
                                                  VK_FORMAT_R32G32B32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT };
            attrs.push_back({ (uint32_t)i, 0, kFormats[prg->attribSizes[i]], offset });
            offset += prg->attribSizes[i] * sizeof(float);
        }
        VkPipelineVertexInputStateCreateInfo vin{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        vin.vertexBindingDescriptionCount = 1;
        vin.pVertexBindingDescriptions = &binding;
        vin.vertexAttributeDescriptionCount = (uint32_t)attrs.size();
        vin.pVertexAttributeDescriptions = attrs.data();

        VkPipelineInputAssemblyStateCreateInfo ia{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
        vp.viewportCount = 1;
        vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        rs.depthClampEnable = depthClamp ? VK_TRUE : VK_FALSE;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
        ms.rasterizationSamples = samples;
        VkPipelineDepthStencilStateCreateInfo ds{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
        VkPipelineColorBlendAttachmentState cba{};
        cba.blendEnable = blend ? VK_TRUE : VK_FALSE;
        cba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.colorBlendOp = VK_BLEND_OP_ADD;
        cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cba.alphaBlendOp = VK_BLEND_OP_ADD;
        cba.colorWriteMask =
            VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo cb{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
        cb.attachmentCount = 1;
        cb.pAttachments = &cba;
        const VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT,           VK_DYNAMIC_STATE_SCISSOR,
                                       VK_DYNAMIC_STATE_DEPTH_BIAS,         VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE,
                                       VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE, VK_DYNAMIC_STATE_DEPTH_COMPARE_OP,
                                       VK_DYNAMIC_STATE_DEPTH_BIAS_ENABLE };
        VkPipelineDynamicStateCreateInfo dy{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
        dy.dynamicStateCount = (uint32_t)(sizeof(dyn) / sizeof(dyn[0]));
        dy.pDynamicStates = dyn;
        VkPipelineRenderingCreateInfo rinfo{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
        rinfo.colorAttachmentCount = 1;
        rinfo.pColorAttachmentFormats = &color;
        rinfo.depthAttachmentFormat = depth;

        VkGraphicsPipelineCreateInfo pi{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        pi.pNext = &rinfo;
        pi.stageCount = 2;
        pi.pStages = stages;
        pi.pVertexInputState = &vin;
        pi.pInputAssemblyState = &ia;
        pi.pViewportState = &vp;
        pi.pRasterizationState = &rs;
        pi.pMultisampleState = &ms;
        pi.pDepthStencilState = &ds;
        pi.pColorBlendState = &cb;
        pi.pDynamicState = &dy;
        pi.layout = pipelineLayout;
        VkPipeline pipeline = VK_NULL_HANDLE;
        VK_CHECK(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pi, nullptr, &pipeline));
        pipelines[key] = pipeline;
        return pipeline;
    }

    // Space for a draw's vertices in this frame's vertex memory.
    std::pair<VkBuffer, VkDeviceSize> AllocVertices(const void* data, VkDeviceSize size) {
        FrameVk& f = Frame();
        while (true) {
            if (f.vertexChunk >= f.vertexChunks.size()) {
                f.vertexChunks.push_back(
                    CreateBuffer(std::max(kVertexChunkSize, size), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, false));
            }
            BufferVk& chunk = f.vertexChunks[f.vertexChunk];
            VkDeviceSize offset = (f.vertexOffset + 15) & ~VkDeviceSize(15);
            if (offset + size <= chunk.size) {
                memcpy(static_cast<uint8_t*>(chunk.mapped) + offset, data, size);
                f.vertexOffset = offset + size;
                return { chunk.buffer, offset };
            }
            if (size > chunk.size && f.vertexOffset == 0) {
                // Too big for this chunk even empty: replace it.
                BufferVk old = chunk;
                Defer([this, old]() mutable { DestroyBufferNow(old); });
                chunk = CreateBuffer(size, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, false);
                continue;
            }
            f.vertexChunk++;
            f.vertexOffset = 0;
        }
    }

    void UploadToImage(ImageVk& img, const uint8_t* rgba, uint32_t w, uint32_t h) {
        const VkDeviceSize size = (VkDeviceSize)w * h * 4;
        BufferVk staging = CreateBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, false);
        memcpy(staging.mapped, rgba, size);
        Transition(img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy region{};
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = { w, h, 1 };
        vkCmdCopyBufferToImage(Cmd(), staging.buffer, img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        Transition(img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        Defer([this, staging]() mutable { DestroyBufferNow(staging); });
    }

    void ClearColorImage(ImageVk& img) {
        Transition(img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkClearColorValue black{};
        black.float32[3] = 1.0f;
        VkImageSubresourceRange range{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdClearColorImage(Cmd(), img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &range);
    }

    BufferVk& Readback(VkDeviceSize size) {
        if (readback.size < size) {
            if (recording) {
                SubmitAndWait();
            }
            vkDeviceWaitIdle(device);
            DestroyBufferNow(readback);
            readback = CreateBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        }
        return readback;
    }
};

// ---- Device setup
// ------------------------------------------------------------------------------------------------------

namespace {

VKAPI_ATTR VkBool32 VKAPI_CALL DebugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                             VkDebugUtilsMessageTypeFlagsEXT,
                                             const VkDebugUtilsMessengerCallbackDataEXT* data, void*) {
    if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        SPDLOG_WARN("Vulkan validation: {}", data->pMessage);
    }
    return VK_FALSE;
}

bool HasExtension(const std::vector<VkExtensionProperties>& list, const char* name) {
    for (const auto& e : list) {
        if (strcmp(e.extensionName, name) == 0) {
            return true;
        }
    }
    return false;
}

// Whether a physical device has what the backend needs; fills the queue family that can draw and present.
bool DeviceUsable(VkPhysicalDevice gpu, VkSurfaceKHR surface, uint32_t* family) {
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(gpu, &props);
    if (props.apiVersion < VK_API_VERSION_1_3) {
        return false;
    }
    uint32_t count = 0;
    vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> exts(count);
    vkEnumerateDeviceExtensionProperties(gpu, nullptr, &count, exts.data());
    if (!HasExtension(exts, VK_KHR_SWAPCHAIN_EXTENSION_NAME) ||
        !HasExtension(exts, VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME)) {
        return false;
    }
    VkPhysicalDeviceVulkan13Features f13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
    VkPhysicalDeviceFeatures2 f2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    f2.pNext = &f13;
    vkGetPhysicalDeviceFeatures2(gpu, &f2);
    if (!f13.dynamicRendering || !f13.synchronization2) {
        return false;
    }
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, families.data());
    for (uint32_t i = 0; i < count; i++) {
        VkBool32 present = VK_FALSE;
        if (surface != VK_NULL_HANDLE) {
            vkGetPhysicalDeviceSurfaceSupportKHR(gpu, i, surface, &present);
        } else {
            present = VK_TRUE;
        }
        if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) {
            *family = i;
            return true;
        }
    }
    return false;
}

bool sVolkReady = false;

// Whether SDL itself can do Vulkan. vcpkg's sdl2 (the Windows build's) is built without it unless its "vulkan"
// feature is asked for; then SDL can't load the loader, report instance extensions, make a surface, or open a
// window with SDL_WINDOW_VULKAN, and on Windows we do those ourselves.
bool sSdlVulkan = false;

bool LoadVulkanLoader() {
    if (sVolkReady) {
        return true;
    }
    // SDL loads the loader for windows made with SDL_WINDOW_VULKAN; before that (the support probe) load it here.
    if (SDL_Vulkan_GetVkGetInstanceProcAddr() != nullptr || SDL_Vulkan_LoadLibrary(nullptr) == 0) {
        auto getProc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
        if (getProc != nullptr) {
            volkInitializeCustom(getProc);
            sSdlVulkan = true;
            sVolkReady = true;
            return true;
        }
    }
#ifdef _WIN32
    // SDL without Vulkan: the system's loader (vulkan-1.dll, installed with the graphics driver) directly.
    if (volkInitialize() == VK_SUCCESS) {
        sVolkReady = true;
        return true;
    }
#endif
    return false;
}

// The window's surface: SDL's, or on Windows without SDL Vulkan, a Win32 surface on the window's HWND (its create
// info declared here, not through VK_USE_PLATFORM_WIN32_KHR, which would pull <windows.h> into this file).
bool CreateWindowSurface(SDL_Window* window, VkInstance instance, VkSurfaceKHR* surface) {
    if (sSdlVulkan) {
        if (!SDL_Vulkan_CreateSurface(window, instance, surface)) {
            SPDLOG_ERROR("Vulkan: couldn't create the window surface: {}", SDL_GetError());
            return false;
        }
        return true;
    }
#ifdef _WIN32
    struct Win32SurfaceCreateInfo {
        VkStructureType sType;
        const void* pNext;
        VkFlags flags;
        void* hinstance;
        void* hwnd;
    };
    using CreateWin32Surface = VkResult(VKAPI_PTR*)(VkInstance, const Win32SurfaceCreateInfo*,
                                                     const VkAllocationCallbacks*, VkSurfaceKHR*);
    auto create = reinterpret_cast<CreateWin32Surface>(vkGetInstanceProcAddr(instance, "vkCreateWin32SurfaceKHR"));
    void* hwnd = nullptr;
    void* hinstance = nullptr;
    if (create == nullptr || !LusSdlGetWin32Handles(window, &hwnd, &hinstance)) {
        SPDLOG_ERROR("Vulkan: couldn't create the window surface (no Win32 surface support or window handle)");
        return false;
    }
    Win32SurfaceCreateInfo ci{ static_cast<VkStructureType>(1000009000), // VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR
                               nullptr, 0, hinstance, hwnd };
    const VkResult r = create(instance, &ci, nullptr, surface);
    if (r != VK_SUCCESS) {
        SPDLOG_ERROR("Vulkan: vkCreateWin32SurfaceKHR failed ({})", static_cast<int>(r));
        return false;
    }
    return true;
#else
    SPDLOG_ERROR("Vulkan: SDL was built without Vulkan support");
    return false;
#endif
}

} // namespace

bool GfxRenderingAPIVulkan::SdlHasVulkan() {
    return LoadVulkanLoader() && sSdlVulkan;
}

bool GfxRenderingAPIVulkan::IsSupported() {
    static int sSupported = -1;
    if (sSupported != -1) {
        return sSupported == 1;
    }
    sSupported = 0;
    const bool videoWasUp = SDL_WasInit(SDL_INIT_VIDEO) != 0;
    if (!videoWasUp && SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
        return false;
    }
    // Why Vulkan isn't in the Renderer API list, when it isn't, goes to the log.
    if (!LoadVulkanLoader()) {
        SPDLOG_INFO("Vulkan renderer not offered: no Vulkan loader ({})", SDL_GetError());
        return false;
    }
    if (volkGetInstanceVersion() < VK_API_VERSION_1_3) {
        SPDLOG_INFO("Vulkan renderer not offered: the Vulkan loader is older than 1.3");
        return false;
    }
    VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO };
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ci{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    ci.pApplicationInfo = &app;
    VkInstance instance = VK_NULL_HANDLE;
    if (vkCreateInstance(&ci, nullptr, &instance) != VK_SUCCESS) {
        SPDLOG_INFO("Vulkan renderer not offered: couldn't create a Vulkan 1.3 instance");
        return false;
    }
    volkLoadInstanceOnly(instance);
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(instance, &count, nullptr);
    std::vector<VkPhysicalDevice> gpus(count);
    vkEnumeratePhysicalDevices(instance, &count, gpus.data());
    for (VkPhysicalDevice gpu : gpus) {
        uint32_t family = 0;
        if (DeviceUsable(gpu, VK_NULL_HANDLE, &family)) {
            sSupported = 1;
            break;
        }
    }
    vkDestroyInstance(instance, nullptr);
    if (sSupported == 1) {
        SPDLOG_INFO("Vulkan renderer offered{}", sSdlVulkan ? "" : " (loader and window surface without SDL)");
    } else {
        SPDLOG_INFO("Vulkan renderer not offered: no GPU with Vulkan 1.3, dynamic rendering and push descriptors");
    }
    return sSupported == 1;
}

GfxRenderingAPIVulkan::GfxRenderingAPIVulkan() : mVk(std::make_unique<VulkanState>()) {
}

GfxRenderingAPIVulkan::~GfxRenderingAPIVulkan() {
    VulkanState& v = *mVk;
    if (v.device == VK_NULL_HANDLE) {
        return;
    }
    vkDeviceWaitIdle(v.device);
    v.submitSerial = UINT64_MAX - 1;
    for (auto& f : v.frames) {
        f.lastSerial = 0;
    }
    v.CollectGarbage();
    for (auto& [key, p] : v.pipelines) {
        vkDestroyPipeline(v.device, p, nullptr);
    }
    for (auto& [key, prg] : v.programs) {
        vkDestroyShaderModule(v.device, prg.vs, nullptr);
        vkDestroyShaderModule(v.device, prg.fs, nullptr);
    }
    for (auto& [key, s] : v.samplers) {
        vkDestroySampler(v.device, s, nullptr);
    }
    for (auto& t : v.textures) {
        v.DestroyImageNow(t.img);
    }
    for (auto& fb : v.framebuffers) {
        v.DestroyImageNow(fb.msaaColor);
        v.DestroyImageNow(fb.depth);
        v.DestroyImageNow(fb.depthResolve);
    }
    v.DestroyBufferNow(v.readback);
    for (auto& f : v.frames) {
        for (auto& b : f.vertexChunks) {
            v.DestroyBufferNow(b);
        }
        for (auto& s : f.rtSlots) {
            if (s.blas != VK_NULL_HANDLE) {
                vkDestroyAccelerationStructureKHR(v.device, s.blas, nullptr);
            }
            if (s.tlas != VK_NULL_HANDLE) {
                vkDestroyAccelerationStructureKHR(v.device, s.tlas, nullptr);
            }
            if (s.reflBlas != VK_NULL_HANDLE) {
                vkDestroyAccelerationStructureKHR(v.device, s.reflBlas, nullptr);
            }
            for (BufferVk* b : { &s.vertices, &s.instances, &s.scratch, &s.blasBuf, &s.tlasBuf, &s.reflVertices,
                                 &s.reflParams, &s.reflBlasBuf, &s.materialVertices, &s.glowLights }) {
                v.DestroyBufferNow(*b);
            }
        }
        vkDestroyCommandPool(v.device, f.pool, nullptr);
        vkDestroyFence(v.device, f.fence, nullptr);
        vkDestroySemaphore(v.device, f.acquired, nullptr);
    }
    v.DestroySwapchainImages();
    if (v.swapchain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(v.device, v.swapchain, nullptr);
    }
    for (auto& [key, p] : v.rtPipelines) {
        vkDestroyPipeline(v.device, p, nullptr);
    }
    v.DestroyImageNow(v.rtTarget);
    v.DestroyImageNow(v.rtAo);
    v.DestroyImageNow(v.rtMaterial);
    v.DestroyImageNow(v.rtGlow[0]);
    v.DestroyImageNow(v.rtGlow[1]);
    v.DestroyImageNow(v.rtGlowLight);
    for (VkPipeline p : v.rtMaterialPipelines) {
        if (p != VK_NULL_HANDLE) {
            vkDestroyPipeline(v.device, p, nullptr);
        }
    }
    for (VkShaderModule m : { v.rtMaterialVs, v.rtMaterialFs[0], v.rtMaterialFs[1] }) {
        if (m != VK_NULL_HANDLE) {
            vkDestroyShaderModule(v.device, m, nullptr);
        }
    }
    if (v.rtMaterialLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(v.device, v.rtMaterialLayout, nullptr);
        vkDestroyDescriptorSetLayout(v.device, v.rtMaterialSetLayout, nullptr);
    }
    v.DestroyImageNow(v.rtColorCopy);
    if (v.rtVs != VK_NULL_HANDLE) {
        vkDestroyShaderModule(v.device, v.rtVs, nullptr);
    }
    for (VkShaderModule m : v.rtFs) {
        if (m != VK_NULL_HANDLE) {
            vkDestroyShaderModule(v.device, m, nullptr);
        }
    }
    for (int i = 0; i < VulkanState::kRtPasses; i++) {
        if (v.rtPipelineLayout[i] != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(v.device, v.rtPipelineLayout[i], nullptr);
            vkDestroyDescriptorSetLayout(v.device, v.rtSetLayout[i], nullptr);
        }
    }
    if (v.rtDepthSampler != VK_NULL_HANDLE) {
        vkDestroySampler(v.device, v.rtDepthSampler, nullptr);
    }
    vkDestroyPipelineCache(v.device, v.pipelineCache, nullptr);
    vkDestroyPipelineLayout(v.device, v.pipelineLayout, nullptr);
    vkDestroyDescriptorSetLayout(v.device, v.setLayout, nullptr);
    vmaDestroyAllocator(v.allocator);
    vkDestroyDevice(v.device, nullptr);
    if (v.surface != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(v.instance, v.surface, nullptr);
    }
    if (v.messenger != VK_NULL_HANDLE) {
        vkDestroyDebugUtilsMessengerEXT(v.instance, v.messenger, nullptr);
    }
    vkDestroyInstance(v.instance, nullptr);
}

bool GfxRenderingAPIVulkan::InitForWindow(SDL_Window* window) {
    VulkanState& v = *mVk;
    if (v.device != VK_NULL_HANDLE) {
        return true;
    }
    v.window = window;
    if (!LoadVulkanLoader()) {
        SPDLOG_ERROR("Vulkan: couldn't load the Vulkan loader: {}", SDL_GetError());
        return false;
    }

    // Instance
    std::vector<const char*> exts;
    if (sSdlVulkan) {
        unsigned int extCount = 0;
        SDL_Vulkan_GetInstanceExtensions(window, &extCount, nullptr);
        exts.resize(extCount);
        SDL_Vulkan_GetInstanceExtensions(window, &extCount, exts.data());
    } else {
#ifdef _WIN32
        exts = { VK_KHR_SURFACE_EXTENSION_NAME, "VK_KHR_win32_surface" };
#endif
    }
    std::vector<const char*> layers;
    const char* validation = std::getenv("LUS_VULKAN_VALIDATION");
    const bool wantValidation = validation != nullptr && validation[0] == '1';
    if (wantValidation) {
        exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        layers.push_back("VK_LAYER_KHRONOS_validation");
    }
    VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO };
    app.pApplicationName = "ComboShip";
    app.pEngineName = "libultraship";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = (uint32_t)exts.size();
    ici.ppEnabledExtensionNames = exts.data();
    ici.enabledLayerCount = (uint32_t)layers.size();
    ici.ppEnabledLayerNames = layers.data();
    VkResult r = vkCreateInstance(&ici, nullptr, &v.instance);
    if (r != VK_SUCCESS && wantValidation) {
        SPDLOG_WARN("Vulkan: validation layer unavailable, continuing without it");
        exts.pop_back();
        ici.enabledExtensionCount = (uint32_t)exts.size();
        ici.enabledLayerCount = 0;
        r = vkCreateInstance(&ici, nullptr, &v.instance);
    } else if (r == VK_SUCCESS && wantValidation) {
        volkLoadInstance(v.instance);
        VkDebugUtilsMessengerCreateInfoEXT mi{ VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT };
        mi.messageSeverity =
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        mi.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        mi.pfnUserCallback = DebugCallback;
        vkCreateDebugUtilsMessengerEXT(v.instance, &mi, nullptr, &v.messenger);
    }
    if (r != VK_SUCCESS) {
        SPDLOG_ERROR("Vulkan: vkCreateInstance failed ({})", static_cast<int>(r));
        return false;
    }
    volkLoadInstance(v.instance);
    if (!CreateWindowSurface(window, v.instance, &v.surface)) {
        return false;
    }

    // Physical device: a discrete GPU if there is one.
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(v.instance, &count, nullptr);
    std::vector<VkPhysicalDevice> gpus(count);
    vkEnumeratePhysicalDevices(v.instance, &count, gpus.data());
    int bestScore = -1;
    for (VkPhysicalDevice gpu : gpus) {
        uint32_t family = 0;
        if (!DeviceUsable(gpu, v.surface, &family)) {
            continue;
        }
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(gpu, &props);
        int score = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? 3
                    : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2
                                                                                 : 1;
        if (score > bestScore) {
            bestScore = score;
            v.gpu = gpu;
            v.queueFamily = family;
        }
    }
    if (v.gpu == VK_NULL_HANDLE) {
        SPDLOG_ERROR("Vulkan: no Vulkan 1.3 GPU with dynamic rendering and push descriptors");
        return false;
    }
    vkGetPhysicalDeviceProperties(v.gpu, &v.gpuProps);
    SPDLOG_INFO("Vulkan: using {}", v.gpuProps.deviceName);

    VkPhysicalDeviceFeatures supported{};
    vkGetPhysicalDeviceFeatures(v.gpu, &supported);
    VkPhysicalDeviceVulkan12Features s12{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
    VkPhysicalDeviceFeatures2 sf2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    sf2.pNext = &s12;
    vkGetPhysicalDeviceFeatures2(v.gpu, &sf2);
    // ComboShip (ray tracing): ray queries over acceleration structures, for the ray-traced shadows.
    VkPhysicalDeviceAccelerationStructureFeaturesKHR sAs{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR
    };
    VkPhysicalDeviceRayQueryFeaturesKHR sRq{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR };
    {
        uint32_t extN = 0;
        vkEnumerateDeviceExtensionProperties(v.gpu, nullptr, &extN, nullptr);
        std::vector<VkExtensionProperties> devExts(extN);
        vkEnumerateDeviceExtensionProperties(v.gpu, nullptr, &extN, devExts.data());
        const char* noRt = std::getenv("LUS_VULKAN_NO_RT");
        const bool hasExts = HasExtension(devExts, VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) &&
                             HasExtension(devExts, VK_KHR_RAY_QUERY_EXTENSION_NAME) &&
                             HasExtension(devExts, VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
        if (hasExts && !(noRt != nullptr && noRt[0] == '1')) {
            sAs.pNext = &sRq;
            VkPhysicalDeviceFeatures2 rf2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
            rf2.pNext = &sAs;
            vkGetPhysicalDeviceFeatures2(v.gpu, &rf2);
            v.rayQuery = sAs.accelerationStructure && sRq.rayQuery && s12.bufferDeviceAddress;
        }
        if (v.rayQuery) {
            VkPhysicalDeviceAccelerationStructurePropertiesKHR asp{
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR
            };
            VkPhysicalDeviceProperties2 p2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 };
            p2.pNext = &asp;
            vkGetPhysicalDeviceProperties2(v.gpu, &p2);
            v.asScratchAlign = std::max<VkDeviceSize>(asp.minAccelerationStructureScratchOffsetAlignment, 1);
        }
        SPDLOG_INFO("Vulkan: ray queries {}", v.rayQuery ? "available (ray-traced shadows can be turned on)"
                                                         : "unavailable (no ray-traced shadows)");
    }
    v.depthClamp = supported.depthClamp;
    v.mirrorClamp = s12.samplerMirrorClampToEdge;
    v.msaaCounts = v.gpuProps.limits.framebufferColorSampleCounts & v.gpuProps.limits.framebufferDepthSampleCounts;

    VkFormatProperties fp{};
    vkGetPhysicalDeviceFormatProperties(v.gpu, VK_FORMAT_D32_SFLOAT, &fp);
    v.depthFormat = (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
                        ? VK_FORMAT_D32_SFLOAT
                        : VK_FORMAT_X8_D24_UNORM_PACK32;

    // Device
    float priority = 1.0f;
    VkDeviceQueueCreateInfo qci{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
    qci.queueFamilyIndex = v.queueFamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &priority;
    VkPhysicalDeviceVulkan13Features f13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
    f13.dynamicRendering = VK_TRUE;
    f13.synchronization2 = VK_TRUE;
    VkPhysicalDeviceVulkan12Features f12{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
    f12.pNext = &f13;
    f12.samplerMirrorClampToEdge = v.mirrorClamp;
    f12.separateDepthStencilLayouts = s12.separateDepthStencilLayouts; // the depth-only attachment layouts
    VkPhysicalDeviceAccelerationStructureFeaturesKHR fAs{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR
    };
    VkPhysicalDeviceRayQueryFeaturesKHR fRq{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR };
    if (v.rayQuery) {
        f13.pNext = &fAs;
        fAs.pNext = &fRq;
        fAs.accelerationStructure = VK_TRUE;
        fRq.rayQuery = VK_TRUE;
        f12.bufferDeviceAddress = VK_TRUE;
    }
    VkPhysicalDeviceFeatures2 f2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    f2.pNext = &f12;
    f2.features.depthClamp = v.depthClamp;
    std::vector<const char*> deviceExts = { VK_KHR_SWAPCHAIN_EXTENSION_NAME, VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME };
    if (v.rayQuery) {
        deviceExts.push_back(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
        deviceExts.push_back(VK_KHR_RAY_QUERY_EXTENSION_NAME);
        deviceExts.push_back(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
    }
    VkDeviceCreateInfo dci{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    dci.pNext = &f2;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = (uint32_t)deviceExts.size();
    dci.ppEnabledExtensionNames = deviceExts.data();
    r = vkCreateDevice(v.gpu, &dci, nullptr, &v.device);
    if (r != VK_SUCCESS) {
        SPDLOG_ERROR("Vulkan: vkCreateDevice failed ({})", static_cast<int>(r));
        return false;
    }
    volkLoadDevice(v.device);
    vkGetDeviceQueue(v.device, v.queueFamily, 0, &v.queue);

    VmaVulkanFunctions vf{};
    vf.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    vf.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
    VmaAllocatorCreateInfo aci{};
    aci.vulkanApiVersion = VK_API_VERSION_1_3;
    aci.physicalDevice = v.gpu;
    aci.device = v.device;
    aci.instance = v.instance;
    aci.pVulkanFunctions = &vf;
    if (v.rayQuery) {
        aci.flags |= VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
    }
    VK_CHECK(vmaCreateAllocator(&aci, &v.allocator));

    // Frames
    for (auto& f : v.frames) {
        VkCommandPoolCreateInfo pci{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
        pci.queueFamilyIndex = v.queueFamily;
        vkCreateCommandPool(v.device, &pci, nullptr, &f.pool);
        VkCommandBufferAllocateInfo cai{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
        cai.commandPool = f.pool;
        cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cai.commandBufferCount = 1;
        vkAllocateCommandBuffers(v.device, &cai, &f.cmd);
        VkFenceCreateInfo fci{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
        fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        vkCreateFence(v.device, &fci, nullptr, &f.fence);
        VkSemaphoreCreateInfo sci{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        vkCreateSemaphore(v.device, &sci, nullptr, &f.acquired);
    }

    // The one pipeline layout: six pushed combined image samplers and the push-constant block.
    VkDescriptorSetLayoutBinding binds[SHADER_MAX_TEXTURES];
    for (uint32_t i = 0; i < SHADER_MAX_TEXTURES; i++) {
        binds[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    }
    VkDescriptorSetLayoutCreateInfo dsl{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    dsl.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    dsl.bindingCount = SHADER_MAX_TEXTURES;
    dsl.pBindings = binds;
    vkCreateDescriptorSetLayout(v.device, &dsl, nullptr, &v.setLayout);
    VkPushConstantRange pcr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PushConstants) };
    VkPipelineLayoutCreateInfo pli{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    pli.setLayoutCount = 1;
    pli.pSetLayouts = &v.setLayout;
    pli.pushConstantRangeCount = 1;
    pli.pPushConstantRanges = &pcr;
    vkCreatePipelineLayout(v.device, &pli, nullptr, &v.pipelineLayout);
    VkPipelineCacheCreateInfo pcci{ VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO };
    vkCreatePipelineCache(v.device, &pcci, nullptr, &v.pipelineCache);
    v.imguiSampler = v.GetSampler(true, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);

    // Texture 0: white, for any binding nothing is selected for.
    v.textures.resize(1);
    v.textures[0].inUse = true;
    v.textures[0].img =
        v.CreateImage(1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                      VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    v.textures[0].width = 1;
    v.textures[0].height = 1;
    const uint8_t white[4] = { 255, 255, 255, 255 };
    v.EnsureRecording();
    v.UploadToImage(v.textures[0].img, white, 1, 1);

    // Framebuffer 0 is the swapchain.
    v.framebuffers.resize(1);
    v.framebuffers[0].hasDepth = true;
    v.vsync = Ship::Context::GetRawInstance()->GetConsoleVariables()->GetInteger(CVAR_VSYNC_ENABLED, 1) != 0;
    v.CreateSwapchain();

    // ImGui
    ImGui_ImplVulkan_LoadFunctions(
        VK_API_VERSION_1_3,
        [](const char* name, void* user) {
            return vkGetInstanceProcAddr(static_cast<VulkanState*>(user)->instance, name);
        },
        &v);
    ImGui_ImplVulkan_InitInfo ii{};
    ii.ApiVersion = VK_API_VERSION_1_3;
    ii.Instance = v.instance;
    ii.PhysicalDevice = v.gpu;
    ii.Device = v.device;
    ii.QueueFamily = v.queueFamily;
    ii.Queue = v.queue;
    ii.DescriptorPoolSize = 4096;
    ii.MinImageCount = 2;
    ii.ImageCount = std::max<uint32_t>((uint32_t)v.swapchainImages.size(), 2);
    ii.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    ii.UseDynamicRendering = true;
    ii.PipelineRenderingCreateInfo = { VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
    ii.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
    ii.PipelineRenderingCreateInfo.pColorAttachmentFormats = &v.swapchainFormat;
    ii.PipelineRenderingCreateInfo.depthAttachmentFormat = v.depthFormat;
    if (!ImGui_ImplVulkan_Init(&ii)) {
        SPDLOG_ERROR("Vulkan: ImGui_ImplVulkan_Init failed");
        return false;
    }
    v.imguiReady = true;
    return true;
}

void GfxRenderingAPIVulkan::ImGuiNewFrame() {
    if (mVk->imguiReady) {
        ImGui_ImplVulkan_NewFrame();
    }
}

void GfxRenderingAPIVulkan::ImGuiRenderDrawData(ImDrawData* drawData) {
    VulkanState& v = *mVk;
    if (!v.imguiReady || drawData == nullptr) {
        return;
    }
    if (v.currentFb != 0) {
        v.EndRendering();
        v.currentFb = 0;
    }
    if (!v.EnsureRendering()) {
        return;
    }
    ImGui_ImplVulkan_RenderDrawData(drawData, v.Cmd());
    // ImGui bound its own pipeline (static depth state) and set its own viewport and scissor.
    v.ResetBoundState();
}

void GfxRenderingAPIVulkan::ImGuiRebuildFonts() {
    VulkanState& v = *mVk;
    if (!v.imguiReady) {
        return;
    }
    if (v.recording) {
        v.SubmitAndWait();
    }
    vkDeviceWaitIdle(v.device);
    ImGui_ImplVulkan_DestroyFontsTexture(); // ImGui_ImplVulkan_NewFrame() makes it again from the full atlas
}

void GfxRenderingAPIVulkan::ImGuiShutdown() {
    VulkanState& v = *mVk;
    if (!v.imguiReady) {
        return;
    }
    vkDeviceWaitIdle(v.device);
    // Free ImGui's descriptor sets while its pool still exists.
    for (auto& t : v.textures) {
        if (t.imgui != VK_NULL_HANDLE) {
            ImGui_ImplVulkan_RemoveTexture(t.imgui);
            t.imgui = VK_NULL_HANDLE;
        }
    }
    v.submitSerial++;
    v.CollectGarbage();
    ImGui_ImplVulkan_Shutdown();
    v.imguiReady = false;
}

// ---- GfxRenderingAPI
// ---------------------------------------------------------------------------------------------------

const char* GfxRenderingAPIVulkan::GetName() {
    return "Vulkan";
}

int GfxRenderingAPIVulkan::GetMaxTextureSize() {
    return (int)mVk->gpuProps.limits.maxImageDimension2D;
}

GfxClipParameters GfxRenderingAPIVulkan::GetClipParameters() {
    return { true, false };
}

void GfxRenderingAPIVulkan::UnloadShader(ShaderProgram* oldPrg) {
}

void GfxRenderingAPIVulkan::LoadShader(ShaderProgram* newPrg) {
    mVk->program = reinterpret_cast<ShaderProgramVulkan*>(newPrg);
}

void GfxRenderingAPIVulkan::ClearShaderCache() {
    VulkanState& v = *mVk;
    for (auto& [key, p] : v.pipelines) {
        VkPipeline pipeline = p;
        v.Defer([&v, pipeline]() { vkDestroyPipeline(v.device, pipeline, nullptr); });
    }
    v.pipelines.clear();
    for (auto& [key, prg] : v.programs) {
        VkShaderModule vs = prg.vs;
        VkShaderModule fs = prg.fs;
        v.Defer([&v, vs, fs]() {
            vkDestroyShaderModule(v.device, vs, nullptr);
            vkDestroyShaderModule(v.device, fs, nullptr);
        });
    }
    v.programs.clear();
    v.program = nullptr;
    v.boundPipeline = VK_NULL_HANDLE;
}

ShaderProgram* GfxRenderingAPIVulkan::CreateAndLoadNewShader(uint64_t shaderId0, uint64_t shaderId1) {
    VulkanState& v = *mVk;
    CCFeatures cc;
    gfx_cc_get_features(shaderId0, shaderId1, &cc);
    const std::string fsGlsl =
        ToVulkanGlsl(BuildFragmentGlsl(cc, mSrgbMode, v.filterMode == FILTER_THREE_POINT), false);
    const std::string vsGlsl = ToVulkanGlsl(BuildVertexGlsl(cc), true);
    const size_t numFloats = sNumFloats;
    std::vector<uint32_t> vsSpv = CompileGlsl(vsGlsl, true);
    std::vector<uint32_t> fsSpv = CompileGlsl(fsGlsl, false);

    ShaderProgramVulkan& prg = v.programs[std::make_pair(shaderId0, shaderId1)];
    auto makeModule = [&](const std::vector<uint32_t>& spv) {
        VkShaderModule m = VK_NULL_HANDLE;
        if (spv.empty()) {
            return m;
        }
        VkShaderModuleCreateInfo ci{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
        ci.codeSize = spv.size() * sizeof(uint32_t);
        ci.pCode = spv.data();
        VK_CHECK(vkCreateShaderModule(v.device, &ci, nullptr, &m));
        return m;
    };
    prg.vs = makeModule(vsSpv);
    prg.fs = makeModule(fsSpv);

    // Vertex layout, in the order the interpreter writes it (as the OpenGL backend reads it).
    prg.attribSizes.clear();
    prg.attribSizes.push_back(4);
    for (int i = 0; i < 2; i++) {
        if (cc.usedTextures[i]) {
            prg.attribSizes.push_back(2);
            for (int j = 0; j < 2; j++) {
                if (cc.clamp[i][j]) {
                    prg.attribSizes.push_back(1);
                }
            }
        }
    }
    if (cc.opt_fog) {
        prg.attribSizes.push_back(4);
    }
    if (cc.opt_grayscale) {
        prg.attribSizes.push_back(4);
    }
    for (int i = 0; i < cc.numInputs; i++) {
        prg.attribSizes.push_back(cc.opt_alpha ? 4 : 3);
    }
    prg.numInputs = cc.numInputs;
    prg.usedTextures[0] = cc.usedTextures[0];
    prg.usedTextures[1] = cc.usedTextures[1];
    prg.usedTextures[2] = cc.used_masks[0];
    prg.usedTextures[3] = cc.used_masks[1];
    prg.usedTextures[4] = cc.used_blend[0];
    prg.usedTextures[5] = cc.used_blend[1];
    prg.numFloats = (uint8_t)numFloats;

    ShaderProgram* handle = reinterpret_cast<ShaderProgram*>(&prg);
    LoadShader(handle);
    return handle;
}

ShaderProgram* GfxRenderingAPIVulkan::LookupShader(uint64_t shaderId0, uint64_t shaderId1) {
    auto it = mVk->programs.find(std::make_pair(shaderId0, shaderId1));
    return it == mVk->programs.end() ? nullptr : reinterpret_cast<ShaderProgram*>(&it->second);
}

void GfxRenderingAPIVulkan::ShaderGetInfo(ShaderProgram* prg, uint8_t* numInputs, bool usedTextures[2]) {
    auto* p = reinterpret_cast<ShaderProgramVulkan*>(prg);
    *numInputs = p->numInputs;
    usedTextures[0] = p->usedTextures[0];
    usedTextures[1] = p->usedTextures[1];
}

uint32_t GfxRenderingAPIVulkan::NewTexture() {
    VulkanState& v = *mVk;
    uint32_t id;
    if (!v.freeTextureIds.empty()) {
        id = v.freeTextureIds.back();
        v.freeTextureIds.pop_back();
    } else {
        id = (uint32_t)v.textures.size();
        v.textures.emplace_back();
    }
    v.textures[id] = TextureVk{};
    v.textures[id].inUse = true;
    return id;
}

void GfxRenderingAPIVulkan::SelectTexture(int tile, uint32_t textureId) {
    VulkanState& v = *mVk;
    v.currentTextures[tile] = textureId < v.textures.size() ? textureId : 0;
    v.currentTile = tile;
}

void GfxRenderingAPIVulkan::UploadTexture(const uint8_t* rgba32Buf, uint32_t width, uint32_t height) {
    VulkanState& v = *mVk;
    if (width == 0 || height == 0) {
        return;
    }
    const uint32_t id = v.currentTextures[v.currentTile];
    if (id == 0 || id >= v.textures.size()) {
        return;
    }
    TextureVk& t = v.textures[id];
    v.EnsureRecording();
    v.EndRendering();
    // A new image every time: an earlier draw in this frame may still sample the old one.
    v.DeferDestroyImage(t.img);
    v.DeferRemoveImGui(t.imgui);
    t.img = v.CreateImage(width, height, VK_FORMAT_R8G8B8A8_UNORM,
                          VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SAMPLE_COUNT_1_BIT,
                          VK_IMAGE_ASPECT_COLOR_BIT);
    v.UploadToImage(t.img, rgba32Buf, width, height);
    t.width = (uint16_t)width;
    t.height = (uint16_t)height;
}

void GfxRenderingAPIVulkan::SetSamplerParameters(int tile, bool linear_filter, uint32_t cms, uint32_t cmt) {
    VulkanState& v = *mVk;
    TextureVk& t = v.textures[v.currentTextures[tile]];
    t.linear = linear_filter;
    t.cms = cms;
    t.cmt = cmt;
    t.filtering = !linear_filter ? FILTER_LINEAR : FILTER_THREE_POINT;
}

void GfxRenderingAPIVulkan::SetDepthTestAndMask(bool depth_test, bool z_upd) {
    mCurrentDepthTest = depth_test;
    mCurrentDepthMask = z_upd;
}

void GfxRenderingAPIVulkan::SetCurrentPrimDepth(float depth) {
    mCurrentPrimDepth = depth;
}

void GfxRenderingAPIVulkan::SetZmodeDecal(bool decal) {
    mCurrentZmodeDecal = decal;
}

void GfxRenderingAPIVulkan::SetViewport(int x, int y, int width, int height) {
    VulkanState& v = *mVk;
    v.viewport[0] = x;
    v.viewport[1] = y;
    v.viewport[2] = width;
    v.viewport[3] = height;
    v.viewportDirty = true;
}

void GfxRenderingAPIVulkan::SetScissor(int x, int y, int width, int height) {
    VulkanState& v = *mVk;
    v.scissor[0] = x;
    v.scissor[1] = y;
    v.scissor[2] = width;
    v.scissor[3] = height;
    v.viewportDirty = true;
}

void GfxRenderingAPIVulkan::SetUseAlpha(bool useAlpha) {
    mVk->useAlpha = useAlpha;
}

void GfxRenderingAPIVulkan::DrawTriangles(float buf_vbo[], size_t buf_vbo_len, size_t buf_vbo_num_tris) {
    VulkanState& v = *mVk;
    ShaderProgramVulkan* prg = v.program;
    if (prg == nullptr || prg->vs == VK_NULL_HANDLE || prg->fs == VK_NULL_HANDLE || buf_vbo_num_tris == 0) {
        return;
    }
    if (!v.EnsureRendering()) {
        return;
    }
    VkCommandBuffer cmd = v.Cmd();
    FramebufferVk& fb = v.framebuffers[v.currentFb];
    ImageVk& color = v.ColorTarget(v.currentFb);
    ImageVk* depth = v.DepthTarget(v.currentFb);

    VkPipeline pipeline =
        v.GetPipeline(prg, v.useAlpha, color.format, depth ? depth->format : VK_FORMAT_UNDEFINED, color.samples);
    if (pipeline != v.boundPipeline) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        v.boundPipeline = pipeline;
    }

    if (v.viewportDirty) {
        // Fast3D's rectangles are OpenGL's (origin bottom-left). Flip them to the top-left origin, and flip the
        // viewport's height so NDC +Y is up, as in OpenGL and D3D.
        const float fbH = (float)color.height;
        VkViewport vp;
        vp.x = (float)v.viewport[0];
        vp.y = fbH - (float)v.viewport[1];
        vp.width = (float)v.viewport[2];
        vp.height = -(float)v.viewport[3];
        vp.minDepth = 0.0f;
        vp.maxDepth = 1.0f;
        if (vp.width <= 0.0f) {
            vp.width = 1.0f;
        }
        vkCmdSetViewport(cmd, 0, 1, &vp);
        int32_t sx = std::max(0, v.scissor[0]);
        int32_t sy = std::max(0, (int32_t)color.height - v.scissor[1] - v.scissor[3]);
        int32_t sx1 = std::min((int32_t)color.width, v.scissor[0] + v.scissor[2]);
        int32_t sy1 = std::min((int32_t)color.height, (int32_t)color.height - v.scissor[1]);
        VkRect2D sc{ { sx, sy }, { (uint32_t)std::max(0, sx1 - sx), (uint32_t)std::max(0, sy1 - sy) } };
        vkCmdSetScissor(cmd, 0, 1, &sc);
        v.viewportDirty = false;
    }

    const int8_t test = (mCurrentDepthTest || mCurrentDepthMask) ? 1 : 0;
    if (test != v.lastDepthTest) {
        vkCmdSetDepthTestEnable(cmd, test);
        v.lastDepthTest = test;
    }
    const int8_t write = mCurrentDepthMask ? 1 : 0;
    if (write != v.lastDepthWrite) {
        vkCmdSetDepthWriteEnable(cmd, write);
        v.lastDepthWrite = write;
    }
    const int compare = mCurrentDepthTest ? (mCurrentZmodeDecal ? VK_COMPARE_OP_LESS_OR_EQUAL : VK_COMPARE_OP_LESS)
                                          : VK_COMPARE_OP_ALWAYS;
    if (compare != v.lastCompare) {
        vkCmdSetDepthCompareOp(cmd, (VkCompareOp)compare);
        v.lastCompare = compare;
    }
    const int8_t bias = mCurrentZmodeDecal ? 1 : 0;
    float slope = 0.0f;
    if (bias) {
        // As the D3D11 backend: a slope-scaled bias of -2, or scaled to the height for the N64-like and
        // no-vanishing modes.
        switch (Ship::Context::GetRawInstance()->GetConsoleVariables()->GetInteger(CVAR_Z_FIGHTING_MODE, 0)) {
            case 1:
                slope = -1.0f * (float)color.height / 120.0f;
                break;
            case 2:
                slope = -1.0f * (float)color.height / 100.0f;
                break;
            default:
                slope = -2.0f;
                break;
        }
    }
    if (bias != v.lastBias || (bias && slope != v.lastBiasSlope)) {
        vkCmdSetDepthBiasEnable(cmd, bias);
        // No constant bias, as D3D11: with a float depth buffer its unit grows with the largest depth in the triangle,
        // and a path's triangle reaching behind the camera can have a huge one (the path then covered Link).
        vkCmdSetDepthBias(cmd, 0.0f, 0.0f, slope);
        v.lastBias = bias;
        v.lastBiasSlope = slope;
    }

    // The six combiner textures (white where unused), pushed.
    VkDescriptorImageInfo infos[SHADER_MAX_TEXTURES];
    VkWriteDescriptorSet writes[SHADER_MAX_TEXTURES];
    PushConstants pc{};
    for (int i = 0; i < SHADER_MAX_TEXTURES; i++) {
        uint32_t id = prg->usedTextures[i] ? v.currentTextures[i] : 0;
        if (id >= v.textures.size() || v.textures[id].img.view == VK_NULL_HANDLE ||
            v.textures[id].img.layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            id = 0;
        }
        const TextureVk& t = v.textures[id];
        infos[i] = { v.TextureSampler(t), t.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        writes[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        writes[i].dstBinding = (uint32_t)i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[i].pImageInfo = &infos[i];
        if (i < 2) {
            pc.texture_width[i] = t.width;
            pc.texture_height[i] = t.height;
            pc.texture_filtering[i] = t.filtering;
        }
    }
    vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v.pipelineLayout, 0, SHADER_MAX_TEXTURES, writes);
    pc.frame_count = (int32_t)v.frameCount;
    pc.noise_scale = v.noiseScale;
    pc.prim_depth = mCurrentPrimDepth;
    vkCmdPushConstants(cmd, v.pipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PushConstants), &pc);

    auto [buffer, offset] = v.AllocVertices(buf_vbo, buf_vbo_len * sizeof(float));
    vkCmdBindVertexBuffers(cmd, 0, 1, &buffer, &offset);
    vkCmdDraw(cmd, (uint32_t)(3 * buf_vbo_num_tris), 1, 0, 0);
    (void)fb;
}

bool GfxRenderingAPIVulkan::SupportsRayTracing() {
    return mVk->rayQuery && !mVk->rtFailed;
}

// ComboShip (ray tracing, steps 3-4): the lighting passes. Builds the scene's acceleration structures, traces the AO
// and the shadow per pixel into rtTarget (reading the current framebuffer's depth), then blurs the AO and multiplies
// both into the framebuffer's colour.
void GfxRenderingAPIVulkan::RtShadowPass(const RtShadowPassInfo& info) {
    VulkanState& v = *mVk;
    if (!v.rayQuery || info.triangleCount == 0 || (info.darkness <= 0.0f && info.aoStrength <= 0.0f && info.lightCount == 0) ||
        !v.EnsureRtPipelineObjects()) {
        return;
    }
    if (!v.EnsureRendering()) { // the target (and its swapchain image) exists
        return;
    }
    ImageVk* depth = v.DepthTarget(v.currentFb);
    ImageVk& color = v.ColorTarget(v.currentFb);
    if (depth == nullptr || color.image == VK_NULL_HANDLE) {
        return;
    }
    v.EndRendering();

    FrameVk& f = v.Frame();
    if (f.rtSlot >= f.rtSlots.size()) {
        f.rtSlots.emplace_back();
    }
    RtSlot& slot = f.rtSlots[f.rtSlot++];
    if (!v.BuildRtScene(slot, info.positions, info.vertexStride, info.triangleStride, (uint32_t)info.triangleCount)) {
        return;
    }

    // The traced target, the framebuffer's size.
    if (v.rtTarget.image == VK_NULL_HANDLE || v.rtTarget.width != color.width || v.rtTarget.height != color.height) {
        v.DeferDestroyImage(v.rtTarget);
        v.rtTarget = v.CreateImage(color.width, color.height, VulkanState::kRtTargetFormat,
                                   VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                   VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    }
    // The AO's target: about 720 lines whatever the framebuffer's size, as its cost goes with its pixels.
    const uint32_t aoScale = std::max(1u, (color.height + 719) / 720);
    const uint32_t aoWidth = (color.width + aoScale - 1) / aoScale;
    const uint32_t aoHeight = (color.height + aoScale - 1) / aoScale;
    if (v.rtAo.image == VK_NULL_HANDLE || v.rtAo.width != aoWidth || v.rtAo.height != aoHeight) {
        v.DeferDestroyImage(v.rtAo);
        v.rtAo = v.CreateImage(aoWidth, aoHeight, VulkanState::kRtAoFormat,
                               VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_SAMPLE_COUNT_1_BIT,
                               VK_IMAGE_ASPECT_COLOR_BIT);
    }

    VkCommandBuffer cmd = v.Cmd();
    const bool msDepth = depth->samples != VK_SAMPLE_COUNT_1_BIT;
    // Only the 3D viewport (Fast3D's rectangle has its origin at the bottom left).
    const int32_t top = (int32_t)color.height - info.viewport[1] - info.viewport[3];
    const int32_t x0 = std::clamp(info.viewport[0], 0, (int32_t)color.width);
    const int32_t y0 = std::clamp(top, 0, (int32_t)color.height);
    const int32_t x1 = std::clamp(info.viewport[0] + info.viewport[2], 0, (int32_t)color.width);
    const int32_t y1 = std::clamp(top + info.viewport[3], 0, (int32_t)color.height);
    const VkRect2D sc{ { x0, y0 }, { (uint32_t)std::max(0, x1 - x0), (uint32_t)std::max(0, y1 - y0) } };
    const VkViewport vp{ 0.0f, 0.0f, (float)color.width, (float)color.height, 0.0f, 1.0f };
    const int32_t as = (int32_t)aoScale;
    const VkRect2D aoSc{ { x0 / as, y0 / as },
                         { (uint32_t)std::max(0, (x1 + as - 1) / as - x0 / as),
                           (uint32_t)std::max(0, (y1 + as - 1) / as - y0 / as) } };
    const VkViewport aoVp{ 0.0f, 0.0f, (float)aoWidth, (float)aoHeight, 0.0f, 1.0f };

    RtShadowPush push{};
    memcpy(push.invViewProj, info.invViewProj, sizeof(push.invViewProj));
    push.light[0] = info.lightDir[0];
    push.light[1] = info.lightDir[1];
    push.light[2] = info.lightDir[2];
    push.light[3] = info.darkness;
    push.viewport[0] = (float)info.viewport[0];
    push.viewport[1] = (float)top;
    push.viewport[2] = (float)std::max(1, info.viewport[2]);
    push.viewport[3] = (float)std::max(1, info.viewport[3]);
    push.params[0] = info.aspectAdjust;
    push.params[1] = info.aoStrength;
    push.params[2] = std::max(1.0f, info.aoRadius);
    push.params[3] = (float)std::clamp(info.aoRays, 1, 32);
    push.extra[0] = (float)aoScale;
    const bool materials = info.materials && v.rtMaterial.image != VK_NULL_HANDLE &&
                           v.rtMaterial.width == color.width && v.rtMaterial.height == color.height;
    push.extra[1] = materials ? 1.0f : 0.0f;
    VkDescriptorImageInfo depthInfo{ v.rtDepthSampler, depth->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };

    auto begin = [&](ImageVk& target) {
        v.FullBarrier(); // what came before (the game's draws, the trace) is written
        VkRenderingAttachmentInfo att{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        att.imageView = target.view;
        att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        att.loadOp = (&target != &color) ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : VK_ATTACHMENT_LOAD_OP_LOAD;
        att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
        ri.renderArea = { { 0, 0 }, { target.width, target.height } };
        ri.layerCount = 1;
        ri.colorAttachmentCount = 1;
        ri.pColorAttachments = &att;
        vkCmdBeginRendering(cmd, &ri);
        vkCmdSetViewport(cmd, 0, 1, (&target == &v.rtAo || &target == &v.rtGlowLight) ? &aoVp : &vp);
        vkCmdSetScissor(cmd, 0, 1, (&target == &v.rtAo || &target == &v.rtGlowLight) ? &aoSc : &sc);
    };

    // The traces: the shadow, and the AO into its smaller target. Each only if it's wanted.
    v.Transition(*depth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    auto trace = [&](int pass, ImageVk& target, const VkDescriptorBufferInfo* lights = nullptr) {
        v.Transition(target, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        begin(target);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          v.GetRtPipeline(pass, target.format, VK_SAMPLE_COUNT_1_BIT, msDepth));
        {
            VkWriteDescriptorSetAccelerationStructureKHR asWrite{
                VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR
            };
            asWrite.accelerationStructureCount = 1;
            asWrite.pAccelerationStructures = &slot.tlas;
            VkWriteDescriptorSet writes[3] = { { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET },
                                               { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET },
                                               { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET } };
            writes[0].pNext = &asWrite;
            writes[0].dstBinding = 0;
            writes[0].descriptorCount = 1;
            writes[0].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
            writes[1].dstBinding = 1;
            writes[1].descriptorCount = 1;
            writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[1].pImageInfo = &depthInfo;
            writes[2].dstBinding = 2;
            writes[2].descriptorCount = 1;
            writes[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            writes[2].pBufferInfo = lights;
            vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v.rtPipelineLayout[pass], 0,
                                      (lights != nullptr) ? 3 : 2, writes);
        }
        vkCmdPushConstants(cmd, v.rtPipelineLayout[pass], VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
    };
    if (info.darkness > 0.0f) {
        trace(0, v.rtTarget);
    }
    if (info.aoStrength > 0.0f) {
        trace(3, v.rtAo);
    }

    // The composite: the AO, brought up to size, and the shadow, multiplied into the colour.
    v.Transition(v.rtTarget, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    v.Transition(v.rtAo, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    ImageVk& materialImage = materials ? v.rtMaterial : v.rtAo; // (any will do when it isn't read)
    v.Transition(materialImage, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    v.Transition(color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    begin(color);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v.GetRtPipeline(1, color.format, color.samples, msDepth));
    {
        VkDescriptorImageInfo rtInfo{ v.rtDepthSampler, v.rtTarget.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo aoInfo{ v.rtDepthSampler, v.rtAo.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkWriteDescriptorSet writes[4] = { { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET },
                                           { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET },
                                           { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET },
                                           { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET } };
        writes[0].dstBinding = 0;
        writes[0].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[0].pImageInfo = &rtInfo;
        writes[1].dstBinding = 1;
        writes[1].descriptorCount = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[1].pImageInfo = &depthInfo;
        writes[2].dstBinding = 2;
        writes[2].descriptorCount = 1;
        writes[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[2].pImageInfo = &aoInfo;
        VkDescriptorImageInfo matInfo{ v.rtDepthSampler, materialImage.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        writes[3].dstBinding = 3;
        writes[3].descriptorCount = 1;
        writes[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[3].pImageInfo = &matInfo;
        vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v.rtPipelineLayout[1], 0, 4, writes);
    }
    vkCmdPushConstants(cmd, v.rtPipelineLayout[1], VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);

    // The light from glowing things: traced small, then added.
    if (info.lightCount > 0 && info.lightStrength > 0.0f && (v.currentFb != 0 || v.swapchainCopyable)) {
        struct LightGlsl {
            float v[12];
        };
        const VkDeviceSize bytes = info.lightCount * sizeof(LightGlsl);
        v.EnsureHostBuffer(slot.glowLights, bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        LightGlsl* out = static_cast<LightGlsl*>(slot.glowLights.mapped);
        for (size_t i = 0; i < info.lightCount; i++) {
            const RtGlowLight& l = info.lights[i];
            out[i] = { { l.pos[0], l.pos[1], l.pos[2], l.area, l.color[0], l.color[1], l.color[2], l.radius, l.normal[0],
                         l.normal[1], l.normal[2], l.facing } };
        }
        vmaFlushAllocation(v.allocator, slot.glowLights.alloc, 0, VK_WHOLE_SIZE);
        if (v.rtGlowLight.image == VK_NULL_HANDLE || v.rtGlowLight.width != aoWidth || v.rtGlowLight.height != aoHeight) {
            v.DeferDestroyImage(v.rtGlowLight);
            v.rtGlowLight = v.CreateImage(aoWidth, aoHeight, VulkanState::kRtMaterialFormat,
                                          VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                          VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        }
        push.light[0] = (float)info.lightCount;
        push.params[1] = info.lightStrength;
        const VkDescriptorBufferInfo lightsInfo{ slot.glowLights.buffer, 0, bytes };
        trace(7, v.rtGlowLight, &lightsInfo);

        v.CopyColor(color);
        v.Transition(color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        v.Transition(v.rtGlowLight, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        begin(color);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v.GetRtPipeline(8, color.format, color.samples, msDepth));
        const VkDescriptorImageInfo infos[4] = {
            { v.rtDepthSampler, v.rtGlowLight.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            depthInfo,
            { v.rtDepthSampler, v.rtColorCopy.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { v.rtDepthSampler, materialImage.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        };
        VkWriteDescriptorSet writes[4];
        for (uint32_t k = 0; k < 4; k++) {
            writes[k] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            writes[k].dstBinding = k;
            writes[k].descriptorCount = 1;
            writes[k].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[k].pImageInfo = &infos[k];
        }
        vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v.rtPipelineLayout[8], 0, 4, writes);
        vkCmdPushConstants(cmd, v.rtPipelineLayout[8], VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
    }
    // The next game draw starts rendering again (depth back as an attachment) with its own pipeline and state.
    v.ResetBoundState();
}

void GfxRenderingAPIVulkan::RtReflectPass(const RtReflectPassInfo& info) {
    VulkanState& v = *mVk;
    if (!v.rayQuery || info.triangleCount == 0 || info.reflectorCount == 0 ||
        (info.strength <= 0.0f && info.glowStrength <= 0.0f) || !v.EnsureRtPipelineObjects()) {
        return;
    }
    if (!v.EnsureRendering()) {
        return;
    }
    if (v.currentFb == 0 && !v.swapchainCopyable) {
        return; // drawing straight to the window, and its images can't be read
    }
    ImageVk* depth = v.DepthTarget(v.currentFb);
    ImageVk& color = v.ColorTarget(v.currentFb);
    if (depth == nullptr || color.image == VK_NULL_HANDLE) {
        return;
    }
    v.EndRendering();

    FrameVk& f = v.Frame();
    if (f.rtSlot >= f.rtSlots.size()) {
        f.rtSlots.emplace_back();
    }
    RtSlot& slot = f.rtSlots[f.rtSlot++];
    if (!v.BuildRtScene(slot, info.positions, 3 * sizeof(float), 9 * sizeof(float), (uint32_t)info.triangleCount,
                        info.reflectors, info.reflectorStride, (uint32_t)info.reflectorCount)) {
        return;
    }

    v.CopyColor(color); // to look reflected points up in
    VkCommandBuffer cmd = v.Cmd();
    v.Transition(*depth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    v.Transition(color, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

    const bool msDepth = depth->samples != VK_SAMPLE_COUNT_1_BIT;
    const int32_t top = (int32_t)color.height - info.viewport[1] - info.viewport[3];
    const int32_t x0 = std::clamp(info.viewport[0], 0, (int32_t)color.width);
    const int32_t y0 = std::clamp(top, 0, (int32_t)color.height);
    const int32_t x1 = std::clamp(info.viewport[0] + info.viewport[2], 0, (int32_t)color.width);
    const int32_t y1 = std::clamp(top + info.viewport[3], 0, (int32_t)color.height);
    const VkRect2D sc{ { x0, y0 }, { (uint32_t)std::max(0, x1 - x0), (uint32_t)std::max(0, y1 - y0) } };
    const VkViewport vp{ 0.0f, 0.0f, (float)color.width, (float)color.height, 0.0f, 1.0f };

    RtShadowPush push{};
    memcpy(push.invViewProj, info.invViewProj, sizeof(push.invViewProj));
    push.light[0] = info.fog[0];
    push.light[1] = info.fog[1];
    push.light[2] = info.fog[2];
    push.viewport[0] = (float)info.viewport[0];
    push.viewport[1] = (float)top;
    push.viewport[2] = (float)std::max(1, info.viewport[2]);
    push.viewport[3] = (float)std::max(1, info.viewport[3]);
    push.params[0] = info.aspectAdjust;
    push.params[1] = info.strength;
    push.params[2] = info.time;
    push.params[3] = info.lightStrength;
    const bool materials = info.materials && v.rtMaterial.image != VK_NULL_HANDLE &&
                           v.rtMaterial.width == color.width && v.rtMaterial.height == color.height;
    push.extra[1] = materials ? 1.0f : 0.0f;
    { // the light's direction, octahedral
        const float* l = info.lightDir;
        const float sum = std::max(1e-6f, fabsf(l[0]) + fabsf(l[1]) + fabsf(l[2]));
        const float x = l[0] / sum, y = l[1] / sum;
        push.extra[2] = (l[2] >= 0.0f) ? x : (1.0f - fabsf(y)) * (x >= 0.0f ? 1.0f : -1.0f);
        push.extra[3] = (l[2] >= 0.0f) ? y : (1.0f - fabsf(x)) * (y >= 0.0f ? 1.0f : -1.0f);
    }
    ImageVk& materialImage = materials ? v.rtMaterial : v.rtColorCopy; // (any will do when it isn't read)
    v.Transition(materialImage, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    v.FullBarrier();
    VkRenderingAttachmentInfo att{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    att.imageView = color.view;
    att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea = { { 0, 0 }, { color.width, color.height } };
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &att;
    vkCmdBeginRendering(cmd, &ri);
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v.GetRtPipeline(2, color.format, color.samples, msDepth));
    {
        VkWriteDescriptorSetAccelerationStructureKHR asWrite{
            VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR
        };
        asWrite.accelerationStructureCount = 1;
        asWrite.pAccelerationStructures = &slot.tlas;
        VkDescriptorImageInfo depthInfo{ v.rtDepthSampler, depth->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo colorInfo{ v.rtDepthSampler, v.rtColorCopy.view,
                                         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorBufferInfo reflInfo{ slot.reflParams.buffer, 0, (VkDeviceSize)info.reflectorCount * 8 * sizeof(float) };
        VkDescriptorImageInfo matInfo{ v.rtDepthSampler, materialImage.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkWriteDescriptorSet writes[5] = { { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET },
                                           { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET },
                                           { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET },
                                           { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET },
                                           { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET } };
        writes[0].pNext = &asWrite;
        writes[0].dstBinding = 0;
        writes[0].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
        writes[1].dstBinding = 1;
        writes[1].descriptorCount = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[1].pImageInfo = &depthInfo;
        writes[2].dstBinding = 2;
        writes[2].descriptorCount = 1;
        writes[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[2].pImageInfo = &colorInfo;
        writes[3].dstBinding = 3;
        writes[3].descriptorCount = 1;
        writes[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[3].pBufferInfo = &reflInfo;
        writes[4].dstBinding = 4;
        writes[4].descriptorCount = 1;
        writes[4].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[4].pImageInfo = &matInfo;
        vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v.rtPipelineLayout[2], 0, 5, writes);
    }
    vkCmdPushConstants(cmd, v.rtPipelineLayout[2], VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);

    // The glow's halo (step 6): what glows, shrunk to about 270 lines, blurred (near, then wider), and added.
    if (materials && info.glowStrength > 0.0f) {
        const uint32_t scale = std::max(1u, (color.height + 269) / 270);
        const uint32_t gw = (color.width + scale - 1) / scale, gh = (color.height + scale - 1) / scale;
        for (ImageVk& g : v.rtGlow) {
            if (g.image == VK_NULL_HANDLE || g.width != gw || g.height != gh) {
                v.DeferDestroyImage(g);
                g = v.CreateImage(gw, gh, VulkanState::kRtMaterialFormat,
                                  VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_SAMPLE_COUNT_1_BIT,
                                  VK_IMAGE_ASPECT_COLOR_BIT);
            }
        }
        const VkRect2D all{ { 0, 0 }, { gw, gh } };
        const float shrink[3] = { (float)scale, 0.0f, 0.0f };
        v.RtGlowDraw(4, v.rtGlow[0], all, shrink, v.rtDepthSampler, v.rtColorCopy, &v.rtMaterial);
        for (const float step : { 1.0f, 2.0f }) {
            const float across[3] = { step, 0.0f, 0.0f }, down[3] = { 0.0f, step, 0.0f };
            v.RtGlowDraw(5, v.rtGlow[1], all, across, v.rtDepthSampler, v.rtGlow[0], nullptr);
            v.RtGlowDraw(5, v.rtGlow[0], all, down, v.rtDepthSampler, v.rtGlow[1], nullptr);
        }
        const float add[3] = { 1.0f / (float)(gw * scale), 1.0f / (float)(gh * scale), info.glowStrength };
        v.RtGlowDraw(6, color, sc, add,
                     v.GetSampler(true, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE),
                     v.rtGlow[0], nullptr);
    }
    v.ResetBoundState();
}

void GfxRenderingAPIVulkan::RtMaterialPass(const RtMaterialPassInfo& info) {
    VulkanState& v = *mVk;
    if (!v.rayQuery || info.batchCount == 0 || info.vertexCount == 0 || !v.EnsureRtPipelineObjects() ||
        !v.EnsureRendering()) {
        return;
    }
    ImageVk* depth = v.DepthTarget(v.currentFb);
    ImageVk& color = v.ColorTarget(v.currentFb);
    if (depth == nullptr || color.image == VK_NULL_HANDLE) {
        return;
    }
    v.EndRendering();
    bool clear = info.clear;
    if (v.rtMaterial.image == VK_NULL_HANDLE || v.rtMaterial.width != color.width ||
        v.rtMaterial.height != color.height) {
        v.DeferDestroyImage(v.rtMaterial);
        v.rtMaterial = v.CreateImage(color.width, color.height, VulkanState::kRtMaterialFormat,
                                     VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                     VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        clear = true;
    }
    FrameVk& f = v.Frame();
    if (f.rtSlot >= f.rtSlots.size()) {
        f.rtSlots.emplace_back();
    }
    RtSlot& slot = f.rtSlots[f.rtSlot++];
    const VkDeviceSize bytes = info.vertexCount * sizeof(RtMaterialVertex);
    v.EnsureHostBuffer(slot.materialVertices, bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    memcpy(slot.materialVertices.mapped, info.vertices, bytes);
    vmaFlushAllocation(v.allocator, slot.materialVertices.alloc, 0, VK_WHOLE_SIZE);

    // Each batch's textures (image, sampler), ready to sample; white for one that's missing.
    auto texture = [&](uint32_t id, uint8_t cms, uint8_t cmt) {
        if (id >= v.textures.size() || v.textures[id].img.image == VK_NULL_HANDLE) {
            id = 0;
        }
        v.Transition(v.textures[id].img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        return VkDescriptorImageInfo{ v.GetSampler(true, CmToVk(cms, v.mirrorClamp), CmToVk(cmt, v.mirrorClamp)),
                                      v.textures[id].img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    };
    std::vector<std::array<VkDescriptorImageInfo, 3>> images(info.batchCount);
    for (size_t i = 0; i < info.batchCount; i++) {
        const RtMaterialBatch& b = info.batches[i];
        images[i] = { texture(b.texture, b.cms, b.cmt), texture(b.texture2, b.cms2, b.cmt2),
                      texture(b.map, b.cms, b.cmt) };
    }

    VkCommandBuffer cmd = v.Cmd();
    v.Transition(*depth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    v.Transition(v.rtMaterial, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    v.FullBarrier();
    VkRenderingAttachmentInfo att{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    att.imageView = v.rtMaterial.view;
    att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    att.loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
    att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea = { { 0, 0 }, { color.width, color.height } };
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &att;
    vkCmdBeginRendering(cmd, &ri);
    const int32_t top = (int32_t)color.height - info.viewport[1] - info.viewport[3];
    // Fast3D's viewport, as the game's draws set it: y up, by a negative height.
    const VkViewport vp{ (float)info.viewport[0], (float)(top + info.viewport[3]), (float)std::max(1, info.viewport[2]),
                         -(float)std::max(1, info.viewport[3]), 0.0f, 1.0f };
    const int32_t x0 = std::clamp(info.viewport[0], 0, (int32_t)color.width);
    const int32_t y0 = std::clamp(top, 0, (int32_t)color.height);
    const int32_t x1 = std::clamp(info.viewport[0] + info.viewport[2], 0, (int32_t)color.width);
    const int32_t y1 = std::clamp(top + info.viewport[3], 0, (int32_t)color.height);
    const VkRect2D sc{ { x0, y0 }, { (uint32_t)std::max(0, x1 - x0), (uint32_t)std::max(0, y1 - y0) } };
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    const VkDeviceSize zero = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &slot.materialVertices.buffer, &zero);
    const bool msDepth = depth->samples != VK_SAMPLE_COUNT_1_BIT;
    const VkDescriptorImageInfo depthInfo{ v.rtDepthSampler, depth->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    for (size_t i = 0; i < info.batchCount; i++) {
        const RtMaterialBatch& b = info.batches[i];
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v.GetRtMaterialPipeline(b.translucent, msDepth));
        const VkDescriptorImageInfo* const infos[4] = { &images[i][0], &depthInfo, &images[i][1], &images[i][2] };
        VkWriteDescriptorSet writes[4];
        for (uint32_t k = 0; k < 4; k++) {
            writes[k] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            writes[k].dstBinding = k;
            writes[k].descriptorCount = 1;
            writes[k].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[k].pImageInfo = infos[k];
        }
        vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, v.rtMaterialLayout, 0, 4, writes);
        RtMaterialPush push{};
        push.amount[0] = b.glow;
        push.amount[1] = b.shine;
        push.amount[2] = b.translucent ? 1.0f : 0.0f;
        push.from[0] = b.glowFrom[0];
        push.from[1] = b.glowFrom[1];
        push.from[2] = b.shineFrom[0];
        push.from[3] = b.shineFrom[1];
        push.has[0] = (b.texture2 != 0) ? 1.0f : 0.0f;
        push.has[1] = (b.map != 0) ? 1.0f : 0.0f;
        vkCmdPushConstants(cmd, v.rtMaterialLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(cmd, b.count, 1, b.first, 0);
    }
    vkCmdEndRendering(cmd);
    v.ResetBoundState();
}

void GfxRenderingAPIVulkan::Init() {
    // The device was made in InitForWindow (from Fast3dGui, before this).
}

void GfxRenderingAPIVulkan::OnResize() {
}

void GfxRenderingAPIVulkan::StartFrame() {
    VulkanState& v = *mVk;
    v.frameCount++;
    const bool vsync = Ship::Context::GetRawInstance()->GetConsoleVariables()->GetInteger(CVAR_VSYNC_ENABLED, 1) != 0;
    if (vsync != v.vsync) {
        v.vsync = vsync;
        v.swapchainDirty = true;
    }
    v.EnsureRecording();
}

void GfxRenderingAPIVulkan::EndFrame() {
    VulkanState& v = *mVk;
    v.EnsureRecording();
    v.EndRendering();
    if (v.imageIndex != UINT32_MAX) {
        v.Transition(v.swapchainImages[v.imageIndex], VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
        v.Submit(v.renderDone[v.imageIndex]);
        v.presentPending = true;
    } else {
        v.Submit(VK_NULL_HANDLE);
    }
}

void GfxRenderingAPIVulkan::FinishRender() {
    VulkanState& v = *mVk;
    if (v.presentPending) {
        VkPresentInfoKHR pi{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores = &v.renderDone[v.imageIndex];
        pi.swapchainCount = 1;
        pi.pSwapchains = &v.swapchain;
        pi.pImageIndices = &v.imageIndex;
        VkResult r = vkQueuePresentKHR(v.queue, &pi);
        if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) {
            v.swapchainDirty = true;
        }
        v.presentPending = false;
    }
    v.imageIndex = UINT32_MAX;
    v.frameIndex = (v.frameIndex + 1) % kFramesInFlight;
}

int GfxRenderingAPIVulkan::CreateFramebuffer() {
    VulkanState& v = *mVk;
    const uint32_t texId = NewTexture();
    TextureVk& t = v.textures[texId];
    t.linear = true;
    t.cms = G_TX_WRAP;
    t.cmt = G_TX_WRAP;
    t.filtering = FILTER_THREE_POINT;
    v.framebuffers.emplace_back();
    v.framebuffers.back().texId = texId;
    return (int)v.framebuffers.size() - 1;
}

void GfxRenderingAPIVulkan::UpdateFramebufferParameters(int fb_id, uint32_t width, uint32_t height, uint32_t msaa_level,
                                                        bool opengl_invertY, bool render_target, bool has_depth_buffer,
                                                        bool can_extract_depth) {
    VulkanState& v = *mVk;
    if (fb_id < 0 || fb_id >= (int)v.framebuffers.size()) {
        return;
    }
    FramebufferVk& fb = v.framebuffers[fb_id];
    width = std::max(width, 1u);
    height = std::max(height, 1u);
    while (msaa_level > 1 && !(v.msaaCounts & msaa_level)) {
        msaa_level--;
    }
    msaa_level = std::max(msaa_level, 1u);

    if (fb_id == 0) {
        fb.hasDepth = has_depth_buffer;
        v.wantedWidth = width;
        v.wantedHeight = height;
        if (v.swapchainExtent.width != width || v.swapchainExtent.height != height) {
            v.swapchainDirty = true;
        }
        return;
    }

    TextureVk& t = v.textures[fb.texId];
    const bool sizeChanged = fb.width != width || fb.height != height || fb.msaa != msaa_level;
    if (sizeChanged || t.img.image == VK_NULL_HANDLE) {
        v.EnsureRecording();
        if (v.currentFb == fb_id) {
            v.EndRendering();
        }
        v.EndRendering();
        v.DeferDestroyImage(t.img);
        v.DeferDestroyImage(fb.msaaColor);
        v.DeferRemoveImGui(t.imgui);
        t.img = v.CreateImage(width, height, kOffscreenColorFormat,
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                  VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                              VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        // Ready to sample before anything is drawn into it (ImGui may show it first).
        v.ClearColorImage(t.img);
        v.Transition(t.img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        if (msaa_level > 1) {
            fb.msaaColor = v.CreateImage(width, height, kOffscreenColorFormat,
                                         VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                         (VkSampleCountFlagBits)msaa_level, VK_IMAGE_ASPECT_COLOR_BIT);
        }
        t.width = (uint16_t)width;
        t.height = (uint16_t)height;
    }
    if (has_depth_buffer && (sizeChanged || !fb.hasDepth || fb.depth.image == VK_NULL_HANDLE)) {
        v.EnsureRecording();
        v.EndRendering();
        v.DeferDestroyImage(fb.depth);
        v.DeferDestroyImage(fb.depthResolve);
        fb.depth = v.CreateImage(width, height, v.depthFormat,
                                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                     VK_IMAGE_USAGE_SAMPLED_BIT, // the shadow pass reads it
                                 (VkSampleCountFlagBits)msaa_level, VK_IMAGE_ASPECT_DEPTH_BIT);
        if (msaa_level > 1) {
            fb.depthResolve =
                v.CreateImage(width, height, v.depthFormat,
                              VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                              VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        }
    }
    if (!has_depth_buffer && fb.depth.image != VK_NULL_HANDLE) {
        v.EnsureRecording();
        v.EndRendering();
        v.DeferDestroyImage(fb.depth);
        v.DeferDestroyImage(fb.depthResolve);
    }
    fb.width = width;
    fb.height = height;
    fb.msaa = msaa_level;
    fb.hasDepth = has_depth_buffer;
}

void GfxRenderingAPIVulkan::StartDrawToFramebuffer(int fbId, float noiseScale) {
    VulkanState& v = *mVk;
    if (fbId < 0 || fbId >= (int)v.framebuffers.size()) {
        return;
    }
    if (fbId != v.currentFb) {
        v.EndRendering();
        v.currentFb = fbId;
    }
    v.viewportDirty = true;
    if (noiseScale != 0.0f) {
        v.noiseScale = 1.0f / noiseScale;
    }
}

void GfxRenderingAPIVulkan::ClearFramebuffer(bool color, bool depth) {
    VulkanState& v = *mVk;
    if (!v.EnsureRendering()) {
        return;
    }
    ImageVk& target = v.ColorTarget(v.currentFb);
    VkClearAttachment atts[2];
    uint32_t n = 0;
    if (color) {
        atts[n] = {};
        atts[n].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        atts[n].colorAttachment = 0;
        atts[n].clearValue.color.float32[3] = 1.0f;
        n++;
    }
    if (depth && v.DepthTarget(v.currentFb) != nullptr) {
        atts[n] = {};
        atts[n].aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        atts[n].clearValue.depthStencil = { 1.0f, 0 };
        n++;
    }
    if (n == 0) {
        return;
    }
    VkClearRect rect{ { { 0, 0 }, { target.width, target.height } }, 0, 1 };
    vkCmdClearAttachments(v.Cmd(), n, atts, 1, &rect);
}

void GfxRenderingAPIVulkan::ClearDepthRegion(int x, int y, int w, int h) {
    VulkanState& v = *mVk;
    if (!v.EnsureRendering() || v.DepthTarget(v.currentFb) == nullptr) {
        return;
    }
    ImageVk& target = v.ColorTarget(v.currentFb);
    int32_t x0 = std::max(0, x);
    int32_t y0 = std::max(0, (int32_t)target.height - y - h);
    int32_t x1 = std::min((int32_t)target.width, x + w);
    int32_t y1 = std::min((int32_t)target.height, (int32_t)target.height - y);
    if (x1 <= x0 || y1 <= y0) {
        return;
    }
    VkClearAttachment att{};
    att.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    att.clearValue.depthStencil = { 1.0f, 0 };
    VkClearRect rect{ { { x0, y0 }, { (uint32_t)(x1 - x0), (uint32_t)(y1 - y0) } }, 0, 1 };
    vkCmdClearAttachments(v.Cmd(), 1, &att, 1, &rect);
}

void GfxRenderingAPIVulkan::ResolveMSAAColorBuffer(int fbIdTarget, int fbIdSrc) {
    VulkanState& v = *mVk;
    if (fbIdTarget < 0 || fbIdSrc <= 0 || fbIdTarget >= (int)v.framebuffers.size() ||
        fbIdSrc >= (int)v.framebuffers.size()) {
        return;
    }
    v.EnsureRecording();
    v.EndRendering();
    ImageVk* src = v.ResolvedColor(fbIdSrc); // the source's own single-sample image, now resolved
    if (src == nullptr) {
        return;
    }
    ImageVk* dst = nullptr;
    if (fbIdTarget == 0) {
        if (!v.AcquireIfNeeded()) {
            v.SettleAfterTransfer(*src);
            return;
        }
        dst = &v.swapchainImages[v.imageIndex];
    } else {
        dst = &v.textures[v.framebuffers[fbIdTarget].texId].img;
    }
    if (dst != src && dst->image != VK_NULL_HANDLE) {
        v.Blit(*src, *dst, 0, 0, (int32_t)src->width, (int32_t)src->height, 0, 0, (int32_t)dst->width,
               (int32_t)dst->height);
        v.SettleAfterTransfer(*dst);
    }
    v.SettleAfterTransfer(*src);
}

void GfxRenderingAPIVulkan::CopyFramebuffer(int fbDstId, int fbSrcId, int srcX0, int srcY0, int srcX1, int srcY1,
                                            int dstX0, int dstY0, int dstX1, int dstY1) {
    VulkanState& v = *mVk;
    if (fbSrcId < 0 || fbDstId < 0 || fbSrcId >= (int)v.framebuffers.size() || fbDstId >= (int)v.framebuffers.size() ||
        fbSrcId == fbDstId) {
        return;
    }
    v.EnsureRecording();
    v.EndRendering();
    if (fbSrcId == 0 || fbDstId == 0) {
        if (!v.AcquireIfNeeded()) {
            return;
        }
    }
    ImageVk* src = v.ResolvedColor(fbSrcId);
    ImageVk* dst = fbDstId == 0 ? &v.swapchainImages[v.imageIndex] : &v.textures[v.framebuffers[fbDstId].texId].img;
    if (src == nullptr || dst->image == VK_NULL_HANDLE) {
        return;
    }
    // As the D3D11 backend: a whole copy when the sizes match, else the source rectangle copied unscaled.
    if (src->width == dst->width && src->height == dst->height) {
        v.Blit(*src, *dst, 0, 0, (int32_t)src->width, (int32_t)src->height, 0, 0, (int32_t)dst->width,
               (int32_t)dst->height);
    } else {
        const int w = srcX1 - srcX0;
        const int h = srcY1 - srcY0;
        if (w <= 0 || h <= 0 || srcX0 < 0 || srcY0 < 0 || srcX1 > (int)src->width || srcY1 > (int)src->height ||
            dstX0 < 0 || dstY0 < 0 || dstX0 + w > (int)dst->width || dstY0 + h > (int)dst->height) {
            v.SettleAfterTransfer(*src);
            return;
        }
        v.Blit(*src, *dst, srcX0, srcY0, srcX1, srcY1, dstX0, dstY0, dstX0 + w, dstY0 + h);
    }
    v.SettleAfterTransfer(*src);
    v.SettleAfterTransfer(*dst);
    (void)dstX1;
    (void)dstY1;
}

void GfxRenderingAPIVulkan::ReadFramebufferToCPU(int fbId, uint32_t width, uint32_t height, uint16_t* rgba16Buf) {
    VulkanState& v = *mVk;
    if (fbId < 0 || fbId >= (int)v.framebuffers.size() || width == 0 || height == 0) {
        return;
    }
    v.EnsureRecording();
    v.EndRendering();
    ImageVk* img = v.ResolvedColor(fbId);
    if (img == nullptr) {
        memset(rgba16Buf, 0, (size_t)width * height * sizeof(uint16_t));
        return;
    }
    const uint32_t iw = img->width;
    const uint32_t ih = img->height;
    BufferVk& rb = v.Readback((VkDeviceSize)iw * ih * 4);
    v.EnsureRecording();
    v.Transition(*img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy region{};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { iw, ih, 1 };
    vkCmdCopyImageToBuffer(v.Cmd(), img->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb.buffer, 1, &region);
    v.SettleAfterTransfer(*img);
    const bool bgra = img->format == VK_FORMAT_B8G8R8A8_UNORM;
    v.SubmitAndWait();
    vmaInvalidateAllocation(v.allocator, rb.alloc, 0, VK_WHOLE_SIZE);

    // RGBA8 -> RGBA5551 with nearest scaling, as the D3D11 backend.
    const uint8_t* data = static_cast<const uint8_t*>(rb.mapped);
    for (uint32_t j = 0; j < height; j++) {
        const uint32_t sy = j * ih / height;
        for (uint32_t i = 0; i < width; i++) {
            const uint32_t sx = i * iw / width;
            const uint8_t* p = data + ((size_t)sy * iw + sx) * 4;
            const uint8_t rr = bgra ? p[2] : p[0];
            const uint8_t gg = p[1];
            const uint8_t bb = bgra ? p[0] : p[2];
            const uint8_t r = ((rr + 4) * 0x1F) / 0xFF;
            const uint8_t g = ((gg + 4) * 0x1F) / 0xFF;
            const uint8_t b = ((bb + 4) * 0x1F) / 0xFF;
            const uint8_t a = p[3] ? 1 : 0;
            rgba16Buf[i + j * width] = (r << 11) | (g << 6) | (b << 1) | a;
        }
    }
}

std::unordered_map<std::pair<float, float>, uint16_t, hash_pair_ff>
GfxRenderingAPIVulkan::GetPixelDepth(int fb_id, const std::set<std::pair<float, float>>& coordinates) {
    VulkanState& v = *mVk;
    std::unordered_map<std::pair<float, float>, uint16_t, hash_pair_ff> res;
    if (fb_id < 0 || fb_id >= (int)v.framebuffers.size() || coordinates.empty()) {
        return res;
    }
    FramebufferVk& fb = v.framebuffers[fb_id];
    ImageVk* depth = nullptr;
    if (fb_id == 0) {
        depth = v.swapchainDepth.image != VK_NULL_HANDLE ? &v.swapchainDepth : nullptr;
    } else if (fb.hasDepth) {
        depth = (fb.msaa > 1 && fb.depthResolve.image != VK_NULL_HANDLE) ? &fb.depthResolve : &fb.depth;
    }
    if (depth == nullptr || depth->image == VK_NULL_HANDLE || depth->layout == VK_IMAGE_LAYOUT_UNDEFINED) {
        for (const auto& c : coordinates) {
            res.emplace(c, 0);
        }
        return res;
    }
    v.EnsureRecording();
    v.EndRendering();
    BufferVk& rb = v.Readback(coordinates.size() * 4);
    v.EnsureRecording();
    v.Transition(*depth, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    std::vector<VkBufferImageCopy> regions;
    regions.reserve(coordinates.size());
    for (const auto& c : coordinates) {
        // Fast3D's coordinates have their origin bottom-left.
        int32_t x = std::clamp((int32_t)c.first, 0, (int32_t)depth->width - 1);
        int32_t y = std::clamp((int32_t)depth->height - 1 - (int32_t)c.second, 0, (int32_t)depth->height - 1);
        VkBufferImageCopy region{};
        region.bufferOffset = regions.size() * 4;
        region.imageSubresource = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1 };
        region.imageOffset = { x, y, 0 };
        region.imageExtent = { 1, 1, 1 };
        regions.push_back(region);
    }
    vkCmdCopyImageToBuffer(v.Cmd(), depth->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb.buffer,
                           (uint32_t)regions.size(), regions.data());
    v.Transition(*depth, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
    v.SubmitAndWait();
    vmaInvalidateAllocation(v.allocator, rb.alloc, 0, VK_WHOLE_SIZE);
    const uint8_t* data = static_cast<const uint8_t*>(rb.mapped);
    size_t i = 0;
    for (const auto& c : coordinates) {
        float d;
        if (depth->format == VK_FORMAT_D32_SFLOAT) {
            memcpy(&d, data + i * 4, 4);
        } else {
            uint32_t raw;
            memcpy(&raw, data + i * 4, 4);
            d = (float)(raw & 0xFFFFFF) / (float)0xFFFFFF;
        }
        res.emplace(c, (uint16_t)(std::clamp(d, 0.0f, 1.0f) * 65532.0f));
        i++;
    }
    return res;
}

void* GfxRenderingAPIVulkan::GetFramebufferTextureId(int fbId) {
    VulkanState& v = *mVk;
    if (fbId <= 0 || fbId >= (int)v.framebuffers.size()) {
        return nullptr;
    }
    return GetTextureById((int)v.framebuffers[fbId].texId);
}

void GfxRenderingAPIVulkan::SelectTextureFb(int fbId) {
    VulkanState& v = *mVk;
    if (fbId <= 0 || fbId >= (int)v.framebuffers.size()) {
        return;
    }
    SelectTexture(0, v.framebuffers[fbId].texId);
}

void GfxRenderingAPIVulkan::DeleteTexture(uint32_t texId) {
    VulkanState& v = *mVk;
    if (texId == 0 || texId >= v.textures.size() || !v.textures[texId].inUse) {
        return;
    }
    TextureVk& t = v.textures[texId];
    v.DeferDestroyImage(t.img);
    v.DeferRemoveImGui(t.imgui);
    t = TextureVk{};
    v.freeTextureIds.push_back(texId);
    for (auto& cur : v.currentTextures) {
        if (cur == texId) {
            cur = 0;
        }
    }
}

void GfxRenderingAPIVulkan::SetTextureFilter(FilteringMode mode) {
    mVk->filterMode = mode;
    gfx_texture_cache_clear();
}

FilteringMode GfxRenderingAPIVulkan::GetTextureFilter() {
    return mVk->filterMode;
}

void GfxRenderingAPIVulkan::SetSrgbMode() {
    mSrgbMode = true;
}

ImTextureID GfxRenderingAPIVulkan::GetTextureById(int id) {
    VulkanState& v = *mVk;
    if (!v.imguiReady || id < 0 || id >= (int)v.textures.size()) {
        return nullptr;
    }
    TextureVk& t = v.textures[id];
    if (t.img.view == VK_NULL_HANDLE) {
        return nullptr;
    }
    if (t.imgui == VK_NULL_HANDLE) {
        t.imgui = ImGui_ImplVulkan_AddTexture(v.imguiSampler, t.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    return reinterpret_cast<ImTextureID>(t.imgui);
}

} // namespace Fast
#endif
