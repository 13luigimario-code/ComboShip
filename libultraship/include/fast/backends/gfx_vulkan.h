#ifdef ENABLE_VULKAN
#pragma once

// ComboShip: a Vulkan renderer backend for Fast3D (Windows and Linux), selectable beside DirectX 11 and OpenGL.
// It is the first step of the ray tracing plan: a modern API the later steps (scene capture, ray-traced shadows,
// ambient occlusion, reflections) can build on. It draws exactly what the other backends draw.
//
// The Vulkan objects live in an implementation struct (gfx_vulkan.cpp), so this header needs no Vulkan headers.

#include "gfx_rendering_api.h"
#include "../interpreter.h"

#include <memory>

struct SDL_Window;
struct ImDrawData;

namespace Fast {

struct VulkanState;

class GfxRenderingAPIVulkan final : public GfxRenderingAPI {
  public:
    GfxRenderingAPIVulkan();
    ~GfxRenderingAPIVulkan() override;

    // Whether this machine has a usable Vulkan driver (a Vulkan 1.3 device that can present). Cheap after the first
    // call; used to decide whether to offer the backend at all.
    static bool IsSupported();
    // Whether SDL itself was built with Vulkan (the window then needs SDL_WINDOW_VULKAN). Without it (vcpkg's sdl2
    // on Windows) the backend loads the Vulkan loader and makes the window surface itself.
    static bool SdlHasVulkan();

    // Fast3dGui: creates the device, swapchain and ImGui's Vulkan backend. Called before Init(), while the SDL window
    // backend initializes ImGui (the same point the Metal backend sets itself up).
    bool InitForWindow(SDL_Window* window);
    void ImGuiNewFrame();
    void ImGuiRenderDrawData(ImDrawData* drawData);
    void ImGuiRebuildFonts();
    void ImGuiShutdown();

    const char* GetName() override;
    int GetMaxTextureSize() override;
    GfxClipParameters GetClipParameters() override;
    void UnloadShader(ShaderProgram* oldPrg) override;
    void LoadShader(ShaderProgram* newPrg) override;
    void ClearShaderCache() override;
    ShaderProgram* CreateAndLoadNewShader(uint64_t shaderId0, uint64_t shaderId1) override;
    ShaderProgram* LookupShader(uint64_t shaderId0, uint64_t shaderId1) override;
    void ShaderGetInfo(ShaderProgram* prg, uint8_t* numInputs, bool usedTextures[2]) override;
    uint32_t NewTexture() override;
    void SelectTexture(int tile, uint32_t textureId) override;
    void UploadTexture(const uint8_t* rgba32Buf, uint32_t width, uint32_t height) override;
    void SetSamplerParameters(int sampler, bool linear_filter, uint32_t cms, uint32_t cmt) override;
    void SetDepthTestAndMask(bool depth_test, bool z_upd) override;
    void SetZmodeDecal(bool decal) override;
    void SetViewport(int x, int y, int width, int height) override;
    void SetScissor(int x, int y, int width, int height) override;
    void SetUseAlpha(bool useAlpha) override;
    void DrawTriangles(float buf_vbo[], size_t buf_vbo_len, size_t buf_vbo_num_tris) override;
    void Init() override;
    void OnResize() override;
    void StartFrame() override;
    void EndFrame() override;
    void FinishRender() override;
    int CreateFramebuffer() override;
    void UpdateFramebufferParameters(int fb_id, uint32_t width, uint32_t height, uint32_t msaa_level,
                                     bool opengl_invertY, bool render_target, bool has_depth_buffer,
                                     bool can_extract_depth) override;
    void StartDrawToFramebuffer(int fbId, float noiseScale) override;
    void CopyFramebuffer(int fbDstId, int fbSrcId, int srcX0, int srcY0, int srcX1, int srcY1, int dstX0, int dstY0,
                         int dstX1, int dstY1) override;
    void ClearFramebuffer(bool color, bool depth) override;
    void ClearDepthRegion(int x, int y, int w, int h) override;
    void ReadFramebufferToCPU(int fbId, uint32_t width, uint32_t height, uint16_t* rgba16Buf) override;
    void ResolveMSAAColorBuffer(int fbIdTarger, int fbIdSrc) override;
    std::unordered_map<std::pair<float, float>, uint16_t, hash_pair_ff>
    GetPixelDepth(int fb_id, const std::set<std::pair<float, float>>& coordinates) override;
    void* GetFramebufferTextureId(int fbId) override;
    void SelectTextureFb(int fbId) override;
    void DeleteTexture(uint32_t texId) override;
    void SetTextureFilter(FilteringMode mode) override;
    FilteringMode GetTextureFilter() override;
    void SetSrgbMode() override;
    ImTextureID GetTextureById(int id) override;
    void SetCurrentPrimDepth(float depth) override;
    bool SupportsRayTracing() override;
    void RtShadowPass(const RtShadowPassInfo& info) override;
    void RtReflectPass(const RtReflectPassInfo& info) override;
    void RtMaterialPass(const RtMaterialPassInfo& info) override;

  private:
    std::unique_ptr<VulkanState> mVk;
};

} // namespace Fast
#endif
