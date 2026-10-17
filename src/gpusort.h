#pragma once
#include <QMatrix4x4>
#include <QString>
#include <memory>
#include <span>
class QRhi;
class QRhiBuffer;
class QRhiTexture;
class QRhiCommandBuffer;
class QRhiReadbackResult;
namespace sl {
// Portable QRhi compute sorting of 5-RGBA32F-texel splats in a texture of any supported width.
// Input IDs must be ascending for stable index ties.
// Invalid/culled IDs sort to the end and are emitted as -1 float vertex indices.
class GpuSort {
public:
    GpuSort();
    ~GpuSort();
    GpuSort(const GpuSort &) = delete;
    GpuSort &operator=(const GpuSort &) = delete;
    bool create(QRhi *, QRhiTexture *source, unsigned sceneCount, QString *error = nullptr);
    bool sort(QRhiCommandBuffer *, std::span<const unsigned> candidates,
              const QMatrix4x4 &view, float time, QString *error = nullptr);
    QRhiBuffer *outputBuffer() const;
    unsigned instanceCount() const;
    // Optional asynchronous validation only. Caller owns result until completion.
    void readback(QRhiCommandBuffer *, QRhiReadbackResult *result);
private:
    struct Impl;
    std::unique_ptr<Impl> d;
};
}
