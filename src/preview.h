#pragma once
#include <QImage>
#include <functional>
#include <memory>
class QRhi;
class QRhiTexture;
class QRhiCommandBuffer;

// GPU-downsampled, asynchronous SDR preview. Never waits for the GPU in normal
// use; at most one small readback is outstanding. Shutdown drains that readback.
class PreviewReadback {
public:
    explicit PreviewReadback(QRhi *rhi);
    ~PreviewReadback();
    bool pending() const;
    void request(QRhiCommandBuffer *cb, QRhiTexture *source,
                 std::function<void(QImage)> completed);
private:
    struct Impl;
    std::unique_ptr<Impl> d;
};
