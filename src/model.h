#pragma once
#include "colortransform.h"
#include "selection.h"
#include <optional>
#include <array>
#include <QVector3D>
#include <QMatrix4x4>
#include <QJsonObject>
#include <QString>
#include <memory>
#include <functional>
#include <vector>

namespace sl {
constexpr float ShC0 = 0.28209479177387814f;
constexpr int MaxNodes = 16;
constexpr int MaxWindows = 8;
struct Splat { // Five RGBA32F texels. Never quantize source colors.
    float posTime[4];
    float motionSigma[4];
    float scaleOpacity[4];
    float rotation[4]; // wxyz
    float color[4];
};
static_assert(sizeof(Splat) == 80);
struct Camera {
    QVector3D eye{4,0,1}, target{0,0,0}, up{0,0,1};
    float fov = 50;
    QMatrix4x4 view() const;
    QJsonObject json() const;
    static Camera fromJson(const QJsonObject &);
};
struct Scene {
    QString path;
    QString assetHash;
    std::shared_ptr<const FeatureField> features;
    std::vector<SelectionResult> savedSelections;
    std::vector<Splat> splats;
    // Channel-major: 15 higher SH coefficients + one padding float per channel.
    std::vector<std::array<float,48>> shRest;
    int shDegree = 0;
    Camera camera;
    float fps = 30, duration = 10;
    bool dynamic = false;
    int rejected = 0;
    QStringList properties;
    qint64 dataOffset = 0;
    int stride = 0;
};
struct Wheel {
    float x=0, y=0, master=0;
    QVector3D value() const;
};
enum class WindowShape { Ellipsoid=0, Box=1, Cylinder=2 };
struct Window {
    bool enabled=false, inverted=false;
    WindowShape shape=WindowShape::Ellipsoid;
    QVector3D center{0,0,0}, radius{1,1,1}, rotation{0,0,0};
    float feather=.25f, featherOut=0;
    QMatrix4x4 localToWorld() const;
    QMatrix4x4 worldToLocal() const;
    // The unit boundary is distance 1; Cylinder's axis is local Z.
    float normalizedDistance(QVector3D localPoint) const;
    float distance(QVector3D worldPoint) const;
    float weight(QVector3D position) const;
};
struct WindowKey {
    float time=0;
    QVector3D center{0,0,0}, radius{1,1,1}, rotation{0,0,0};
};
struct WindowSlot {
    Window window;
    std::vector<WindowKey> keys;
};
struct Node {
    QString id=newIdentity();
    QString name="Primary";
    bool enabled=true;
    std::optional<ColorSpaceTransform> cst; // Primary, then optional CST, then node mix / Window.
    Wheel lift, gamma, gain, offset;
    float exposure=0, contrast=1, pivot=.18f, saturation=1, mix=1;
    // Source-RGB primary adjustments; these do not emulate a proprietary color pipeline.
    float temperature=0, tint=0, colorBoost=0, shadows=0, highlights=0, hue=0, lumMix=100;
    Window window;
    std::vector<WindowKey> windowKeys;
    std::vector<WindowSlot> extraWindows;
    int selectedWindow=0;
    std::optional<SmartSelection> selection;
    QStringList alphaInputs;
    AlphaOperation alphaOperation=AlphaOperation::Intersect;
    bool alphaInvert=false, maskOnly=false;
    int windowCount() const;
    Window &activeWindow();
    const Window &activeWindow() const;
    std::vector<WindowKey> &activeWindowKeys();
    const std::vector<WindowKey> &activeWindowKeys() const;
    Window windowAt(float time,int index=-1) const;
    float windowWeight(float time,QVector3D position) const;
    bool hasEnabledWindow() const;
    void setWindowKey(float time);
    bool removeWindowKey(float time, float tolerance=1e-3f);
    QJsonObject json() const;
    static Node fromJson(const QJsonObject &);
};
struct TrackResult {
    std::vector<WindowKey> keys;
    QString message;
    bool completed=false;
};
struct TrackOptions {
    bool rotation=false, scale=false; // Off: retain the authored rotation / radius animation.
};
struct TrackProgress {
    WindowKey key;
    float start=0, end=0;
    int completedFrames=0, totalFrames=0; // Includes the initial sample.
};
// 3D world-space tracking from the asset's own Gaussian trajectories: a robust rigid fit
// over Gaussians alive in consecutive frames, corrected by opacity-weighted density.
// Not image, optical-flow, or AI subject tracking.
TrackResult trackWindow(const Scene &scene, const Node &node, float start, float end,
                        float fps, const std::function<bool()> &cancel = {},
                        TrackOptions options = {},
                        const std::function<void(const TrackProgress &)> &progress = {});
struct Document {
    std::vector<Node> nodes{Node{}};
    int selected=0;
    bool bypass=false, mask=false, guides=true;
    float time=0;
    QJsonObject json() const;
    static Document fromJson(const QJsonObject &);
};
std::shared_ptr<Scene> loadPly(const QString &path);
std::shared_ptr<Scene> demoScene();
QVector3D grade(QVector3D rgb, const Node &node);
QVector3D evaluate(QVector3D rgb, QVector3D pos, const Document &doc);
QVector3D evaluateWithSelections(QVector3D rgb,QVector3D pos,const Document &doc,
    const std::array<float,16> &selectionWeights);
// Formal export accepts global nodes only; nonlinear SH3 output is approximate.
bool canBake(const Document &doc);
struct ExportReport {
    quint64 analytic=0, fitted=0, validated=0, channels=0;
    double squaredError=0, maxError=0;
    double rmse() const;
    QJsonObject json() const;
};
ExportReport exportPly(const Scene &scene, const Document &doc, const QString &path,
                      const std::function<void(float)> &progress = {});
}
