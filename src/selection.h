#pragma once
#include <QJsonObject>
#include <QJsonArray>
#include <QPointF>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector3D>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace sl {
struct Scene; struct Camera; struct Document;
QString newIdentity();
enum class AlphaOperation { Intersect=0, Union=1, Subtract=2, Xor=3, Multiply=4 };
QString alphaOperationName(AlphaOperation operation);
float combineAlpha(float a,float b,AlphaOperation operation);

struct SelectionPrompt {
    quint32 gaussian=0;
    bool positive=true;
    float time=0;
};
struct SmartSelection {
    QString id;
    QString featureId;
    float threshold=.7f, softness=.08f, scale=.5f;
    std::vector<SelectionPrompt> prompts;
    QJsonArray strokes; // normalized viewer paths, camera and time for prompt display
    QJsonObject json() const;
    static SmartSelection fromJson(const QJsonObject &object);
};

// Exact float32 mask snapshots embedded in the project, independent of feature files.
struct SelectionResult {
    QString queryKey, assetHash;
    std::shared_ptr<const std::vector<float>> weights;
    QJsonObject json() const;
    static SelectionResult fromJson(const QJsonObject &);
    bool matches(const Scene &,const SmartSelection &) const;
};
QString selectionQueryKey(const SmartSelection &);
std::vector<float> resolveSelection(const Scene &,const SmartSelection &,const std::function<bool()> &cancel={});
std::vector<SelectionResult> captureSelections(const Scene &,const Document &);

// Immutable analysis sidecar, in the ORIGINAL PLY vertex order. No reordering
// or nearest-neighbour remapping at import: mismatched assets are rejected.
struct FeatureField {
    QString path,id,assetHash,method;
    bool dynamic=false;
    quint32 count=0,dimensions=0;
    std::vector<float> features, support;
    // Optional sampled SAGA scale gate, equally spaced over normalized scale.
    std::vector<float> scaleGates;
    int gateCount=0;
    QJsonObject provenance;
    static std::shared_ptr<const FeatureField> load(const QString &path,const Scene &scene);
    std::vector<float> query(const SmartSelection &,const std::function<bool()> &cancel={}) const;
};

// Topological alpha evaluation is separate from serial RGB processing.
// Cycles, dangling/duplicate IDs and inputs are errors, not silent fallbacks.
std::vector<int> alphaOrder(const Document &document);
std::array<float,16> evaluateAlpha(const Document &,QVector3D position,
    const std::array<float,16> &selectionWeights);
bool hasAlphaGraph(const Document &);
struct PickResult {quint32 gaussian; float contribution;};
std::optional<PickResult> pickGaussian(const Scene &,const Camera &,QSize viewport,
    QPointF pixel,float time,float maxSigma=.06f);
}
