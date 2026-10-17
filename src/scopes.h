#pragma once
#include <QImage>
#include <QMetaType>
#include <array>
#include <functional>
#include <memory>
class QRhi; class QRhiTexture; class QRhiCommandBuffer;
// Display samples are interpreted as linear RGB with Rec.709 primaries for xy.
// Waveform/histogram use the native numeric RGB values without 8-bit quantization.
struct ScopeFrame {
    std::array<QImage,5> plots; // Waveform, RGB parade, vectorscope, histogram, CIE xy
    std::array<quint32,3072> histogram{}; // Exact 1024 bins for each RGB channel.
    QSize sourceSize;
    quint64 sequence=0;
    quint32 negative=0,overrange=0,nonfinite=0;
    double latencyMs=0;
};
Q_DECLARE_METATYPE(ScopeFrame)
class ScopeReadback {
public:
    explicit ScopeReadback(QRhi *);
    ~ScopeReadback();
    bool pending() const;
    void request(QRhiCommandBuffer *,QRhiTexture *,quint64,QSize,std::function<void(ScopeFrame)>);
private:
    struct Impl; std::unique_ptr<Impl> d;
};
