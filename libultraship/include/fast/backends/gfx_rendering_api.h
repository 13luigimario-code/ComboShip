#pragma once

#include <stdint.h>

#include <unordered_map>
#include <set>
#include "imconfig.h"

namespace Fast {
struct ShaderProgram;

struct GfxClipParameters {
    bool z_is_from_0_to_1;
    bool invertY;
};

// ComboShip (ray tracing, steps 3-4): one lighting pass (shadows from one light and/or ambient occlusion), over the
// opaque 3D scene drawn so far in the current framebuffer.
// ComboShip (ray tracing): a light from something that glows (material packs' "light"), for the lighting pass.
struct RtGlowLight {
    float pos[3];
    float area;      // of what glows, world units squared
    float color[3];  // times its strength
    float radius;    // how far it spreads around pos (soft shadows)
    float normal[3]; // which way it faces
    float facing;    // 0: shines all around (flames) .. 1: only that way (a lava surface)
};

struct RtShadowPassInfo {
    const float* positions = nullptr; // triangleCount triangles, 3 vertices of 3 floats each, vertexStride apart
    size_t vertexStride = 0;          // bytes between two vertices of a triangle
    size_t triangleStride = 0;        // bytes between two triangles' first vertices
    size_t triangleCount = 0;
    float invViewProj[4][4] = {}; // clip -> world, row vectors (the interpreter's convention)
    float lightDir[3] = {};       // towards the light, normalized
    float darkness = 0.0f;        // 0..1: how much a shadowed pixel darkens (0: no shadows)
    float aoStrength = 0.0f;      // 0..1: how much a fully occluded pixel darkens (0: no ambient occlusion)
    float aoRadius = 40.0f;       // how far (world units) nearby geometry occludes
    int aoRays = 8;               // rays per pixel
    bool materials = false;       // the material target holds this frame's: glowing pixels aren't darkened
    const RtGlowLight* lights = nullptr; // what glowing things light up, lightCount of them
    size_t lightCount = 0;
    float lightStrength = 1.0f;
    int viewport[4] = {};         // the 3D viewport, Fast3D style (x, y from the bottom left, width, height)
    float aspectAdjust = 1.0f;    // the interpreter's widescreen factor applied to clip x
};

// ComboShip (ray tracing, step 5): reflections on the given surfaces (reflectors), of the opaque 3D scene, over what's
// drawn so far in the current framebuffer (its colour is where on-screen reflections come from).
struct RtReflectPassInfo {
    const float* positions = nullptr; // the scene: triangleCount triangles, 9 packed floats each
    size_t triangleCount = 0;
    const float* reflectors = nullptr; // reflectorCount reflectors, reflectorStride bytes apart: 9 floats (corners),
    size_t reflectorStride = 0;        // reflectivity, kind (G_RT_REFLECT_*)
    size_t reflectorCount = 0;
    float invViewProj[4][4] = {}; // clip -> world, row vectors
    float strength = 1.0f;        // 0..1, the player's setting
    float fog[3] = {};            // 0..1: the colour of reflected things off screen
    float time = 0.0f;            // seconds (water ripples)
    bool materials = false;       // the material target holds this frame's: shining pixels reflect, glowing ones bloom
    float glowStrength = 0.0f;    // the glow's halo, the player's setting (1: as the pack says)
    float lightDir[3] = { 0.0f, 1.0f, 0.0f }; // towards the light, normalized: shining pixels' highlight
    float lightStrength = 0.0f;               // 0..1 (0: no light, no highlight)
    int viewport[4] = {};         // the 3D viewport, Fast3D style
    float aspectAdjust = 1.0f;
};

// ComboShip (ray tracing, step 6): material packs. The visible triangles whose texture has a material, drawn again into
// a target of their own (the picture's size): how much each pixel glows and shines, and its normal. The lighting and
// reflection passes read it.
struct RtMaterialVertex {
    float pos[4];    // clip space, as the game's draw had it
    float uv[2];     // the material's texture
    float uv2[2];    // the draw's other texture, if any
    float normal[3]; // world space; zero if the draw had none (unlit)
};

struct RtMaterialBatch {
    uint32_t first = 0; // vertex
    uint32_t count = 0;
    uint32_t texture = 0;  // the game's texture (NewTexture's ids)
    uint32_t texture2 = 0; // the other one, 0: none
    uint32_t map = 0;      // the pack's map (red: glow, green: shine), 0: none
    uint8_t cms = 0, cmt = 0, cms2 = 0, cmt2 = 0;
    bool translucent = false; // doesn't write depth (flames): only glows, where its textures aren't transparent
    float glow = 0.0f, shine = 0.0f;
    float glowFrom[2] = { 0.0f, 0.0f }; // texture brightness where it starts and is full (equal: everywhere)
    float shineFrom[2] = { 0.0f, 0.0f };
};

struct RtMaterialPassInfo {
    const RtMaterialVertex* vertices = nullptr;
    size_t vertexCount = 0;
    const RtMaterialBatch* batches = nullptr;
    size_t batchCount = 0;
    int viewport[4] = {}; // the 3D viewport, Fast3D style
    bool clear = true;    // the frame's first: start from nothing
};

enum FilteringMode { FILTER_THREE_POINT, FILTER_LINEAR, FILTER_NONE };

// A hash function used to hash a: pair<float, float>
struct hash_pair_ff {
    size_t operator()(const std::pair<float, float>& p) const {
        const auto hash1 = std::hash<float>{}(p.first);
        const auto hash2 = std::hash<float>{}(p.second);

        // If hash1 == hash2, their XOR is zero.
        return (hash1 != hash2) ? hash1 ^ hash2 : hash1;
    }
};

class GfxRenderingAPI {
  public:
    virtual ~GfxRenderingAPI() = default;
    virtual const char* GetName() = 0;
    virtual int GetMaxTextureSize() = 0;
    virtual GfxClipParameters GetClipParameters() = 0;
    virtual void UnloadShader(ShaderProgram* oldPrg) = 0;
    virtual void LoadShader(ShaderProgram* newPrg) = 0;
    virtual void ClearShaderCache() = 0;
    virtual ShaderProgram* CreateAndLoadNewShader(uint64_t shaderId0, uint64_t shaderId1) = 0;
    virtual ShaderProgram* LookupShader(uint64_t shaderId0, uint64_t shaderId1) = 0;
    virtual void ShaderGetInfo(ShaderProgram* prg, uint8_t* numInputs, bool usedTextures[2]) = 0;
    virtual uint32_t NewTexture() = 0;
    virtual void SelectTexture(int tile, uint32_t textureId) = 0;
    virtual void UploadTexture(const uint8_t* rgba32Buf, uint32_t width, uint32_t height) = 0;
    virtual void SetSamplerParameters(int sampler, bool linear_filter, uint32_t cms, uint32_t cmt) = 0;
    virtual void SetDepthTestAndMask(bool depth_test, bool z_upd) = 0;
    virtual void SetZmodeDecal(bool decal) = 0;
    virtual void SetViewport(int x, int y, int width, int height) = 0;
    virtual void SetScissor(int x, int y, int width, int height) = 0;
    virtual void SetUseAlpha(bool useAlpha) = 0;
    virtual void DrawTriangles(float buf_vbo[], size_t buf_vbo_len, size_t buf_vbo_num_tris) = 0;
    virtual void Init() = 0;
    virtual void OnResize() = 0;
    virtual void StartFrame() = 0;
    virtual void EndFrame() = 0;
    virtual void FinishRender() = 0;
    virtual int CreateFramebuffer() = 0;
    virtual void UpdateFramebufferParameters(int fb_id, uint32_t width, uint32_t height, uint32_t msaa_level,
                                             bool opengl_invertY, bool render_target, bool has_depth_buffer,
                                             bool can_extract_depth) = 0;
    virtual void StartDrawToFramebuffer(int fbId, float noiseScale) = 0;
    virtual void CopyFramebuffer(int fbDstId, int fbSrcId, int srcX0, int srcY0, int srcX1, int srcY1, int dstX0,
                                 int dstY0, int dstX1, int dstY1) = 0;
    virtual void ClearFramebuffer(bool color, bool depth) = 0;
    virtual void ClearDepthRegion(int x, int y, int w, int h) {
        // Default: full depth clear. Backends that support scissored depth clears
        // (e.g. OpenGL) should override for a more precise partial clear.
        ClearFramebuffer(false, true);
    }
    virtual void ReadFramebufferToCPU(int fbId, uint32_t width, uint32_t height, uint16_t* rgba16Buf) = 0;
    virtual void ResolveMSAAColorBuffer(int fbIdTarger, int fbIdSrc) = 0;
    virtual std::unordered_map<std::pair<float, float>, uint16_t, hash_pair_ff>
    GetPixelDepth(int fb_id, const std::set<std::pair<float, float>>& coordinates) = 0;
    virtual void* GetFramebufferTextureId(int fbId) = 0;
    virtual void SelectTextureFb(int fbId) = 0;
    virtual void DeleteTexture(uint32_t texId) = 0;
    virtual void SetTextureFilter(FilteringMode mode) = 0;
    virtual FilteringMode GetTextureFilter() = 0;
    virtual void SetSrgbMode() = 0;
    virtual ImTextureID GetTextureById(int id) = 0;
    virtual void SetCurrentPrimDepth(float depth) = 0;
    // ComboShip (ray tracing): whether this backend can trace rays (Vulkan with ray queries), and the shadow pass.
    virtual bool SupportsRayTracing() {
        return false;
    }
    virtual void RtShadowPass(const RtShadowPassInfo& info) {
    }
    virtual void RtReflectPass(const RtReflectPassInfo& info) {
    }
    virtual void RtMaterialPass(const RtMaterialPassInfo& info) {
    }

  protected:
    int8_t mCurrentDepthTest = 0;
    int8_t mCurrentDepthMask = 0;
    int8_t mCurrentZmodeDecal = 0;
    int8_t mLastDepthTest = -1;
    int8_t mLastDepthMask = -1;
    int8_t mLastZmodeDecal = -1;
    bool mSrgbMode = false;
    float mCurrentPrimDepth = 0.0f;
    bool mPrimDepthDirty = true;
};
} // namespace Fast
