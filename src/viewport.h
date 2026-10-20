#pragma once
#include "model.h"
#include "visibility.h"
#include "windowgizmo.h"
#include "scopes.h"
#include <QRhiWidget>
#include <QPoint>
#include <functional>
#include <memory>
#include <span>
#include <atomic>
#include <QByteArray>
class QRhi;class QRhiBuffer;class QRhiTexture;class QRhiSampler;
class QRhiShaderResourceBindings;class QRhiGraphicsPipeline;
class GuideOverlay;
class PreviewReadback;
namespace sl { class GpuSort; }

class Viewport : public QRhiWidget {
    Q_OBJECT
public:
    explicit Viewport(QWidget *parent=nullptr);
    ~Viewport() override;
    sl::Document *document=nullptr;
    bool windowEditingEnabled=true;
    int selectionTool=-1; // -1 navigate, 0 replace, 1 add, 2 subtract
    QJsonArray pendingSelectionStrokes; // visible while the first local analysis runs
    std::function<void()> selectionStrokeStarted;
    std::function<void(const std::vector<quint32> &,int,const QJsonObject &)> selectionStrokeFinished;
    void cancelSelectionStroke();
    quint64 selectionGesture=0;
    bool showSelectionStrokes=true;
    bool drawingSelection=false,selectionInputPending=false;
    int strokeMode=1;
    QPolygonF strokePath;
    std::shared_ptr<sl::Scene> scene;
    sl::Camera camera;
    float maxSigma=.06f;
    void setScene(std::shared_ptr<sl::Scene>);
    void invalidate(bool sort=false);
    void resetCamera();
    void requestPreview();
    void requestScopes(QSize plotSize);
    void setSortBackend(QString backend);
    QMatrix4x4 projection() const;
    QPointF project(QVector3D p,bool *visible=nullptr) const;
    std::function<void()> windowChanged;
    std::function<void()> windowEditStarted,windowEditFinished;
    bool windowEditInProgress() const { return draggingWindow; }
    bool windowTransformEdit() const { return !draggingWindow || (dragHandle.action!=sl::GizmoAction::Feather && dragHandle.action!=sl::GizmoAction::FeatherOuter); }
signals:
    void frameStats(int visible,double milliseconds);
    void error(QString message);
    void previewReady(QImage image);
    void contentChanged();
    void previewError(QString message);
    void scopesReady(ScopeFrame frame);
    void scopesError(QString message);
    void selectionStatus(QString message);
protected:
    void initialize(QRhiCommandBuffer *) override;
    void render(QRhiCommandBuffer *) override;
    void releaseResources() override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
private:
    void sampleSelection(QPointF point);
    int strokeNode=-1;
    QString strokeNodeId;
    QJsonObject strokeCamera;
    float strokeTime=0;
    void sortVisible(std::span<const uint32_t> candidates);
    void uploadScene(QRhiCommandBuffer *);
    void bindScene();
    void updateSelections();
    void uploadSelections(QRhiCommandBuffer *);
    QByteArray selectionKey,requestedSelectionKey;
    std::shared_ptr<std::atomic<bool>> selectionCancel;
    std::vector<float> selectionData{0};
    std::array<int,16> selectionSlots{};
    bool selectionDirty=true;
    QRhi *owner=nullptr;
    std::unique_ptr<QRhiBuffer> indexBuffer,uniformBuffer,colorTransformBuffer,shViewBuffer,alphaBuffer;
    std::unique_ptr<QRhiTexture> texture,shTexture,selectionTexture;
    std::unique_ptr<QRhiSampler> sampler;
    std::unique_ptr<QRhiShaderResourceBindings> bindings;
    std::unique_ptr<QRhiGraphicsPipeline> pipeline;
    std::unique_ptr<sl::GpuSort> gpuSort;
    std::unique_ptr<PreviewReadback> preview;
    std::unique_ptr<ScopeReadback> scopeReadback;
    QSize scopePlotSize{512,320};
    bool scopesRequested=false, scopesDisabled=false;
    quint64 scopeSequence=0;
    sl::TemporalVisibilityIndex temporalIndex;
    QString sortBackend;
    bool gpuAvailable=false, gpuActive=false, previewRequested=false;
    bool previewDisabled=false;
    int drawnInstances=0;
    quint64 sceneGeneration=0;
    double queryMs=0,sortMs=0;
    std::vector<float> indices,halfWidths;
    struct Key {quint32 depth,index;};
    std::vector<Key> keys,scratch;
    bool sourceDirty=true,sortDirty=true,failed=false;
    GuideOverlay *overlay;
    QPoint lastMouse;
    bool draggingWindow=false;
    int dragNode=-1, dragWindowIndex=-1;
    sl::Document *dragDocument=nullptr;
    QPointF dragStart;
    sl::Window dragWindow;
    sl::WindowGizmo dragGizmo;
    sl::GizmoHandle dragHandle;
};
