#pragma once
#include "model.h"
#include <QSize>
#include <cstddef>
#include <type_traits>

namespace sl {
// std140 ABI shared with shaders/splat.vert. Changes require coordinated shader
// migration; these are GPU records, not the persistent document representation.
struct WindowGpu { float state[4], info[4], inverse[16]; };
struct NodeGpu {
    float lift[4], gamma[4], gain[4], offset[4], basic[4], balanceTone[4], chroma[4], state[4];
    WindowGpu windows[MaxWindows];
};
struct RenderParameters {
    float view[16], proj[16], correction[16], frame[4], options[4];
    NodeGpu nodes[MaxNodes];
};
static_assert(std::is_standard_layout_v<RenderParameters>);
static_assert(MaxNodes == 16 && MaxWindows == 8);
static_assert(sizeof(WindowGpu) == 96 && offsetof(WindowGpu, info) == 16 && offsetof(WindowGpu, inverse) == 32);
static_assert(sizeof(NodeGpu) == 896);
static_assert(offsetof(NodeGpu, gamma) == 16 && offsetof(NodeGpu, gain) == 32 && offsetof(NodeGpu, offset) == 48);
static_assert(offsetof(NodeGpu, basic) == 64 && offsetof(NodeGpu, balanceTone) == 80);
static_assert(offsetof(NodeGpu, chroma) == 96 && offsetof(NodeGpu, state) == 112 && offsetof(NodeGpu, windows) == 128);
static_assert(sizeof(RenderParameters) == 14560);
static_assert(offsetof(RenderParameters, proj) == 64 && offsetof(RenderParameters, correction) == 128);
static_assert(offsetof(RenderParameters, frame) == 192 && offsetof(RenderParameters, options) == 208);
static_assert(offsetof(RenderParameters, nodes) == 224);

// Separate std140 binding 2; the main grade buffer remains below 16 KiB.
struct ColorTransformGpu { float state[4]; float matrix[16]; };
struct ColorTransforms { ColorTransformGpu nodes[MaxNodes]; };
static_assert(sizeof(ColorTransformGpu)==80 && offsetof(ColorTransformGpu,matrix)==16);
static_assert(sizeof(ColorTransforms)==1280 && std::is_standard_layout_v<ColorTransforms>);
ColorTransforms packColorTransforms(const Document &document);

// Pure CPU packing. Throws std::invalid_argument for unsupported document
// structure or selection; never silently truncates nodes or Window slots.
RenderParameters packRenderParameters(const Document &document, const QMatrix4x4 &view,
    const QMatrix4x4 &projection, const QMatrix4x4 &correction, QSize pixelSize, float maxSigma);
}
