#pragma once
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
    std::vector<Splat> splats;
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
struct Window {
    bool enabled=false, inverted=false;
    QVector3D center{0,0,0}, radius{1,1,1}, rotation{0,0,0};
    float feather=.25f;
    QMatrix4x4 localToWorld() const;
    QMatrix4x4 worldToLocal() const;
    float weight(QVector3D position) const;
};
struct WindowKey {
    float time=0;
    QVector3D center{0,0,0}, radius{1,1,1}, rotation{0,0,0};
};
struct Node {
    QString name="Primary";
    bool enabled=true;
    Wheel lift, gamma, gain, offset;
    float exposure=0, contrast=1, pivot=.18f, saturation=1, mix=1;
    Window window;
    std::vector<WindowKey> windowKeys;
    Window windowAt(float time) const;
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
// 3D world-space tracking from the asset's own Gaussian trajectories: a robust rigid fit
// over Gaussians alive in consecutive frames, corrected by opacity-weighted density.
// Not image, optical-flow, or AI subject tracking.
TrackResult trackWindow(const Scene &scene, const Node &node, float start, float end,
                        float fps, const std::function<bool()> &cancel = {},
                        TrackOptions options = {});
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
// Only time-invariant, window-free grades are exactly bakeable by this prototype.
bool canBake(const Document &doc);
void exportPly(const Scene &scene, const Document &doc, const QString &path);
}
