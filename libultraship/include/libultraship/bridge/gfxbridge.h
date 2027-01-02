#pragma once

#include "stdint.h"
#include <stdbool.h>
#include "fast/ucodehandlers.h"
#include "ship/Api.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Sets the native (un-scaled) rendering resolution used by the graphics backend.
 *
 * @param width  Native framebuffer width in pixels.
 * @param height Native framebuffer height in pixels.
 */
API_EXPORT void GfxSetNativeDimensions(uint32_t width, uint32_t height);

/**
 * @brief Prepares the graphics backend to sample the pixel depth at screen coordinate (@p x, @p y).
 *
 * Call this before GfxGetPixelDepth() to ensure the depth value is ready.
 *
 * @param x Screen X coordinate in pixels.
 * @param y Screen Y coordinate in pixels.
 */
API_EXPORT void GfxGetPixelDepthPrepare(float x, float y);

/**
 * @brief Returns the pixel depth at screen coordinate (@p x, @p y).
 *
 * Must be called after GfxGetPixelDepthPrepare() for the same coordinates.
 *
 * @param x Screen X coordinate in pixels.
 * @param y Screen Y coordinate in pixels.
 * @return Depth value in the range [0, 65535] (16-bit fixed-point).
 */
API_EXPORT uint16_t GfxGetPixelDepth(float x, float y);

/**
 * @brief ComboShip (ray tracing): whether ray-traced shadows will be drawn: the renderer can trace rays (Vulkan with
 * ray queries) and the player turned them on (gRayTracing.Shadows). A game draws gSPRtShadow only when this is true,
 * and can drop its own blob shadows then.
 */
API_EXPORT bool GfxRtShadowsAvailable(void);

/**
 * @brief ComboShip (ray tracing): whether ray-traced ambient occlusion will be drawn: the renderer can trace rays and
 * the player turned it on (gRayTracing.AmbientOcclusion). It comes from the same gSPRtShadow command, drawn with
 * strength 0 where there's no light for shadows (indoors).
 */
API_EXPORT bool GfxRtAoAvailable(void);

/**
 * @brief ComboShip (ray tracing): whether ray-traced reflections will be drawn: the renderer can trace rays and the
 * player turned them on (gRayTracing.Reflections). Drawn by gSPRtReflect.
 */
API_EXPORT bool GfxRtReflectionsAvailable(void);

/**
 * @brief ComboShip (ray tracing): whether material packs (glow and shine) will be drawn: the renderer can trace rays and
 * the player turned them on (gRayTracing.Materials). They come with gSPRtShadow and gSPRtReflect.
 */
API_EXPORT bool GfxRtMaterialsAvailable(void);

#ifdef __cplusplus
}
#endif
