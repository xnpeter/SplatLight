#include "viewport.h"
#include "gpusort.h"
#include "preview.h"
#include <rhi/qrhi.h>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPainter>
#include <QPainterPath>
#include <QFile>
#include <QElapsedTimer>
#include <QQuaternion>
#include <QJsonObject>
#include <QTimer>
#include <array>
#include <cmath>
#include <cstring>

class GuideOverlay : public QWidget {
public:
    Viewport *view;
    explicit GuideOverlay(Viewport *v):QWidget(v),view(v){setAttribute(Qt::WA_TransparentForMouseEvents);setAttribute(Qt::WA_NoSystemBackground);}
    void paintEvent(QPaintEvent *) override {
        if(!view->document)return;
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        auto &d=*view->document;
        p.setPen(QColor("#95a7b6"));p.setFont(QFont("Arial",10));

        if(d.bypass){p.setPen(QColor("#ffca78"));p.drawText(QRect(18,12,width()-36,22),Qt::AlignRight,"BYPASS · 原始颜色");}
        if(d.mask){p.setPen(QColor("#7ae1ba"));p.drawText(QRect(18,40,width()-36,22),Qt::AlignRight,"WINDOW MASK");}
        if(!d.guides || d.selected<0 || d.selected>=int(d.nodes.size()))return;
        auto w=d.nodes[d.selected].windowAt(d.time);if(!w.enabled)return;
        auto m=w.localToWorld();
        for(int feather=0;feather<2;feather++) {
            float radius=feather?1-w.feather:1;
            QPen pen(feather?QColor(220,220,220,110):QColor(235,235,235,220),feather?1:1.3);
            if(feather)pen.setStyle(Qt::DashLine);p.setPen(pen);
            for(int axis=0;axis<3;axis++) {
                QPainterPath path;bool drawing=false;
                for(int i=0;i<=100;i++) {
                    float t=i*2*3.14159265f/100;QVector3D pos;
                    pos[(axis+1)%3]=std::cos(t)*radius;pos[(axis+2)%3]=std::sin(t)*radius;
                    bool visible;auto pt=view->project(m.map(pos),&visible);
                    if(!visible){drawing=false;continue;}if(!drawing)path.moveTo(pt);else path.lineTo(pt);drawing=true;
                }p.drawPath(path);
            }
        }
        bool visible;auto center=view->project(w.center,&visible);if(visible){
            p.setPen(QPen(QColor("#f44847"),2));p.drawLine(center+QPointF(-9,0),center+QPointF(9,0));p.drawLine(center+QPointF(0,-9),center+QPointF(0,9));
            p.setBrush(QColor("#28292d"));p.drawEllipse(center,4,4);
        }
    }
};

Viewport::Viewport(QWidget *parent):QRhiWidget(parent) {
    sortBackend=qEnvironmentVariable("SPLATLIGHT_SORT","auto");
#ifdef Q_OS_MACOS
    setApi(Api::Metal);
#elif defined(Q_OS_WIN)
    setApi(Api::Direct3D12);
#else
    setApi(Api::Vulkan);
#endif
    setColorBufferFormat(TextureFormat::RGBA16F);setMinimumSize(320,180);setFocusPolicy(Qt::StrongFocus);
    overlay=new GuideOverlay(this);
    connect(this,&QRhiWidget::renderFailed,this,[this]{emit error("GPU 视口初始化失败。请检查显卡驱动与 Qt 后端。");});
}
Viewport::~Viewport(){releaseResources();}
void Viewport::releaseResources(){previewRequested|=preview && preview->pending();preview.reset();gpuSort.reset();gpuAvailable=false;pipeline.reset();bindings.reset();sampler.reset();texture.reset();indexBuffer.reset();uniformBuffer.reset();owner=nullptr;sourceDirty=true;}
void Viewport::setSortBackend(QString backend){sortBackend=backend;invalidate(true);}
void Viewport::requestPreview(){if(!previewDisabled && (!preview || !preview->pending())){previewRequested=true;update();}}
void Viewport::setScene(std::shared_ptr<sl::Scene> s) {
    ++sceneGeneration;
    scene=std::move(s);camera=scene->camera;sourceDirty=true;sortDirty=true;failed=false;
    halfWidths.resize(scene->splats.size());
    for(size_t i=0;i<scene->splats.size();i++) {auto &a=scene->splats[i];halfWidths[i]=a.scaleOpacity[3]>.01f?a.motionSigma[3]*std::sqrt(2*std::log(a.scaleOpacity[3]/.01f)):0;}
    temporalIndex.build(*scene);
    emit contentChanged();update();overlay->update();
}
void Viewport::invalidate(bool sort){sortDirty|=sort;emit contentChanged();update();overlay->update();}
void Viewport::resetCamera(){if(scene)camera=scene->camera;invalidate(true);}
QMatrix4x4 Viewport::projection() const {QMatrix4x4 m;m.perspective(camera.fov,float(width())/std::max(1,height()),.05f,10000);return m;}
QPointF Viewport::project(QVector3D p,bool *visible) const {
    auto v=projection()*camera.view()*QVector4D(p,1);bool ok=v.w()>.05f;if(visible)*visible=ok;
    if(!ok)return {};return {(v.x()/v.w()*.5f+.5f)*width(),(.5f-v.y()/v.w()*.5f)*height()};
}
void Viewport::resizeEvent(QResizeEvent *e){QRhiWidget::resizeEvent(e);overlay->setGeometry(rect());sortDirty=true;emit contentChanged();}
static QShader shader(const char *path){QFile f(QString::fromUtf8(path));if(!f.open(QIODevice::ReadOnly))return {};return QShader::fromSerialized(f.readAll());}
void Viewport::initialize(QRhiCommandBuffer *) {
    if(owner!=rhi()){releaseResources();owner=rhi();}
    // A resize may replace the render-pass descriptor. Rebuild the lightweight pipeline.
    pipeline.reset();
    // Color attachments may be recreated (even at the same address) on resize.
    previewRequested|=preview && preview->pending();
    preview.reset();preview=std::make_unique<PreviewReadback>(rhi());previewDisabled=false;
}
struct NodeGpu {float lift[4],gamma[4],gain[4],offset[4],basic[4],state[4],windowInfo[4],inverse[16];};
struct Uniforms {float view[16],proj[16],correction[16],frame[4],options[4];NodeGpu nodes[16];};
static_assert(sizeof(NodeGpu)==176);
void Viewport::uploadScene(QRhiCommandBuffer *cb) {
    previewRequested|=preview && preview->pending();
    preview.reset();gpuSort.reset();gpuAvailable=false;
    pipeline.reset();bindings.reset();texture.reset();indexBuffer.reset();
    int height=int((scene->splats.size()*5+2047)/2048);
    if(height>rhi()->resourceLimit(QRhi::TextureSizeMax))throw std::runtime_error("Scene exceeds GPU texture limit.");
    texture.reset(rhi()->newTexture(QRhiTexture::RGBA32F,QSize(2048,height)));
    if(!texture->create())throw std::runtime_error("Cannot allocate floating-point Gaussian texture.");
    QByteArray payload(2048*height*16,0);std::memcpy(payload.data(),scene->splats.data(),scene->splats.size()*sizeof(sl::Splat));
    auto updates=rhi()->nextResourceUpdateBatch();
    updates->uploadTexture(texture.get(),QRhiTextureUploadDescription({QRhiTextureUploadEntry(0,0,QRhiTextureSubresourceUploadDescription(payload))}));
    cb->resourceUpdate(updates);
    indexBuffer.reset(rhi()->newBuffer(QRhiBuffer::Dynamic,QRhiBuffer::VertexBuffer,int(scene->splats.size()*4)));
    if(!indexBuffer->create())throw std::runtime_error("Cannot allocate index buffer.");
    if(!uniformBuffer){uniformBuffer.reset(rhi()->newBuffer(QRhiBuffer::Dynamic,QRhiBuffer::UniformBuffer,sizeof(Uniforms)));if(!uniformBuffer->create())throw std::runtime_error("Cannot allocate grade buffer.");}
    if(!sampler){sampler.reset(rhi()->newSampler(QRhiSampler::Nearest,QRhiSampler::Nearest,QRhiSampler::None,QRhiSampler::ClampToEdge,QRhiSampler::ClampToEdge));sampler->create();}
    bindings.reset(rhi()->newShaderResourceBindings());bindings->setBindings({
        QRhiShaderResourceBinding::uniformBuffer(0,QRhiShaderResourceBinding::VertexStage,uniformBuffer.get()),
        QRhiShaderResourceBinding::sampledTexture(1,QRhiShaderResourceBinding::VertexStage,texture.get(),sampler.get())});
    if(!bindings->create())throw std::runtime_error("Cannot bind GPU scene resources.");
    gpuSort=std::make_unique<sl::GpuSort>();QString computeError;
    gpuAvailable=gpuSort->create(rhi(),texture.get(),unsigned(scene->splats.size()),&computeError);
    setProperty("gpuSortAvailable",gpuAvailable);setProperty("gpuSortError",computeError);
    if(!gpuAvailable)gpuSort.reset();
    preview=std::make_unique<PreviewReadback>(rhi());previewDisabled=false;
    sourceDirty=false;sortDirty=true;
}
void Viewport::sortVisible(std::span<const uint32_t> candidates) {
    keys.clear();auto view=camera.view();const float *v=view.constData();float t=document->time;
    QElapsedTimer timer;timer.start();
    auto visit=[&](size_t i) {
        const auto &a=scene->splats[i];float dt=t-a.posTime[3];
        if(halfWidths[i]==0 || std::abs(dt)>halfWidths[i])return;
        float x=a.posTime[0]+a.motionSigma[0]*dt,y=a.posTime[1]+a.motionSigma[1]*dt,z=a.posTime[2]+a.motionSigma[2]*dt;
        float depth=-(v[2]*x+v[6]*y+v[10]*z+v[14]);if(depth<.05f)return;
        quint32 bits;std::memcpy(&bits,&depth,4);keys.push_back({~bits,quint32(i)});
    };
    if(sortBackend=="legacy")for(size_t i=0;i<scene->splats.size();++i)visit(i);
    else for(auto i:candidates)visit(i);
    // Stable exact 32-bit radix order: far to near, no depth quantization.
    scratch.resize(keys.size());std::array<size_t,65536> counts{};
    for(int shift:{0,16}) {
        counts.fill(0);for(auto &k:keys)++counts[(k.depth>>shift)&65535];
        size_t sum=0;for(auto &n:counts){size_t old=n;n=sum;sum+=old;}
        for(auto &k:keys)scratch[counts[(k.depth>>shift)&65535]++]=k;keys.swap(scratch);
    }
    indices.resize(keys.size());for(size_t i=0;i<keys.size();i++)indices[i]=float(keys[i].index);
    sortMs=timer.nsecsElapsed()/1e6;drawnInstances=int(indices.size());gpuActive=false;
    sortDirty=false;
}
void Viewport::render(QRhiCommandBuffer *cb) {
    if(!scene || !document || failed){cb->beginPass(renderTarget(),QColor("#0c1017"),{1,0});cb->endPass();return;}
    QElapsedTimer timer;timer.start();
    try {
        if(sourceDirty)uploadScene(cb);
        if(!pipeline) {
            pipeline.reset(rhi()->newGraphicsPipeline());
            pipeline->setShaderStages({{QRhiShaderStage::Vertex,shader(":/shaders/splat.vert.qsb")},{QRhiShaderStage::Fragment,shader(":/shaders/splat.frag.qsb")}});
            QRhiVertexInputLayout layout;layout.setBindings({{4,QRhiVertexInputBinding::PerInstance}});
            layout.setAttributes({{0,0,QRhiVertexInputAttribute::Float,0}});pipeline->setVertexInputLayout(layout);
            pipeline->setTopology(QRhiGraphicsPipeline::TriangleStrip);
            QRhiGraphicsPipeline::TargetBlend blend;blend.enable=true;pipeline->setTargetBlends({blend});
            pipeline->setShaderResourceBindings(bindings.get());pipeline->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
            if(!pipeline->create())throw std::runtime_error("GPU shader pipeline creation failed.");
        }
        bool changed=sortDirty;
        queryMs=sortMs=0;
        if(changed) {
            QElapsedTimer phase;phase.start();
            const std::vector<uint32_t> noCandidates;
            const auto &candidates=sortBackend=="legacy"?noCandidates:temporalIndex.candidates(document->time);
            queryMs=phase.nsecsElapsed()/1e6;phase.restart();
            gpuActive=gpuAvailable && (sortBackend=="gpu" || (sortBackend=="auto" && candidates.size()>=131072));
            if(gpuActive) {
                QString message;
                if(!gpuSort->sort(cb,candidates,camera.view(),document->time,&message)) {
                    gpuActive=false;gpuAvailable=false;setProperty("gpuSortError",message);
                } else {drawnInstances=int(gpuSort->instanceCount());sortDirty=false;}
                sortMs=phase.nsecsElapsed()/1e6;
            }
            if(!gpuActive)sortVisible(candidates);
        }
        Uniforms u{};auto view=camera.view(),proj=projection(),correction=rhi()->clipSpaceCorrMatrix();
        std::memcpy(u.view,view.constData(),64);std::memcpy(u.proj,proj.constData(),64);std::memcpy(u.correction,correction.constData(),64);
        auto size=renderTarget()->pixelSize();u.frame[0]=document->time;u.frame[1]=size.width();u.frame[2]=size.height();u.frame[3]=maxSigma;
        u.options[0]=document->nodes.size();u.options[1]=document->selected;u.options[2]=document->bypass;u.options[3]=document->mask;
        auto put=[](float *out,QVector3D v){out[0]=v.x();out[1]=v.y();out[2]=v.z();};
        for(size_t i=0;i<document->nodes.size();i++) {
            auto &n=document->nodes[i];auto &g=u.nodes[i];put(g.lift,n.lift.value());put(g.gamma,n.gamma.value());put(g.gain,n.gain.value());put(g.offset,n.offset.value());
            g.basic[0]=n.exposure;g.basic[1]=n.contrast;g.basic[2]=n.pivot;g.basic[3]=n.saturation;
            auto window=n.windowAt(document->time);g.state[0]=n.enabled;g.state[1]=n.mix;g.state[2]=window.enabled;g.state[3]=window.inverted;g.windowInfo[0]=window.feather;
            auto inv=window.worldToLocal();std::memcpy(g.inverse,inv.constData(),64);
        }
        QElapsedTimer uploadTimer;uploadTimer.start();
        auto updates=rhi()->nextResourceUpdateBatch();updates->updateDynamicBuffer(uniformBuffer.get(),0,sizeof(u),&u);
        if(changed && !gpuActive && !indices.empty())updates->updateDynamicBuffer(indexBuffer.get(),0,int(indices.size()*4),indices.data());
        double uploadMs=uploadTimer.nsecsElapsed()/1e6;
        cb->beginPass(renderTarget(),QColor("#050709"),{1,0},updates);
        cb->setGraphicsPipeline(pipeline.get());cb->setViewport({0,0,float(size.width()),float(size.height())});cb->setShaderResources();
        QRhiCommandBuffer::VertexInput input(gpuActive?gpuSort->outputBuffer():indexBuffer.get(),0);cb->setVertexInput(0,1,&input);
        if(drawnInstances)cb->draw(4,drawnInstances);cb->endPass();
        if(previewRequested && !previewDisabled && preview && !preview->pending()) {
            previewRequested=false;const auto generation=sceneGeneration;
            try {
                preview->request(cb,colorTexture(),[this,generation](QImage image){if(generation==sceneGeneration)emit previewReady(image);});
            }catch(const std::exception &e){
                previewDisabled=true;setProperty("previewError",QString::fromUtf8(e.what()));
                emit previewError(QString("示波器预览不可用：%1").arg(QString::fromUtf8(e.what())));
            }
        }
        if(preview && preview->pending())QTimer::singleShot(16,this,[this]{if(preview && preview->pending())update();});
        const auto &stats=temporalIndex.stats();
        setProperty("performance",QJsonObject{{"queryMs",queryMs},{"sortMs",sortMs},{"uploadRecordMs",uploadMs},
                    {"sortBackend",gpuActive?"gpu":"cpu"},{"temporalCandidates",int(stats.candidateCount)},
                    {"intervalTests",int(stats.intervalTests)},{"indexBytes",double(stats.memoryBytes)}});
        emit frameStats(drawnInstances,timer.nsecsElapsed()/1e6);
    } catch(const std::exception &e) {failed=true;emit error(QString::fromUtf8(e.what()));cb->beginPass(renderTarget(),Qt::black,{1,0});cb->endPass();}
}
void Viewport::mousePressEvent(QMouseEvent *e) {
    setFocus();lastMouse=e->pos();draggingWindow=false;
    if(document && document->nodes[document->selected].window.enabled && e->button()==Qt::LeftButton) {
        auto &n=document->nodes[document->selected];n.window=n.windowAt(document->time);bool visible;auto c=project(n.window.center,&visible);
        draggingWindow=(e->modifiers()&Qt::AltModifier) || (document->guides && visible && (c-e->position()).manhattanLength()<20);
    }
}
void Viewport::mouseMoveEvent(QMouseEvent *e) {
    if(e->buttons()==Qt::NoButton)return;auto delta=e->pos()-lastMouse;lastMouse=e->pos();
    QVector3D forward=(camera.target-camera.eye).normalized(),right=QVector3D::crossProduct(forward,camera.up).normalized(),up=QVector3D::crossProduct(right,forward).normalized();
    float dist=(camera.eye-camera.target).length(),scale=2*dist*std::tan(qDegreesToRadians(camera.fov*.5f))/std::max(1,height());
    if(draggingWindow) {
        auto &w=document->nodes[document->selected].window;w.center+=right*(delta.x()*scale)-up*(delta.y()*scale);
        if(windowChanged)windowChanged();invalidate();return;
    }
    if(e->buttons()&Qt::RightButton || e->buttons()&Qt::MiddleButton || e->modifiers()&Qt::ShiftModifier) {
        auto move=-right*(delta.x()*scale)+up*(delta.y()*scale);camera.eye+=move;camera.target+=move;
    } else {
        auto v=camera.eye-camera.target;auto yaw=QQuaternion::fromAxisAndAngle(camera.up,-delta.x()*.3f);v=yaw.rotatedVector(v);
        right=QVector3D::crossProduct(-v.normalized(),camera.up).normalized();auto pitch=QQuaternion::fromAxisAndAngle(right,-delta.y()*.3f);
        auto candidate=pitch.rotatedVector(v);if(std::abs(QVector3D::dotProduct(candidate.normalized(),camera.up.normalized()))<.995f)v=candidate;
        camera.eye=camera.target+v;
    }invalidate(true);
}
void Viewport::mouseReleaseEvent(QMouseEvent *){draggingWindow=false;}
void Viewport::wheelEvent(QWheelEvent *e) {
    float factor=std::exp(-e->angleDelta().y()*.001f);
    if((e->modifiers()&Qt::AltModifier) && document && document->nodes[document->selected].window.enabled) {
        auto &n=document->nodes[document->selected];n.window=n.windowAt(document->time);auto &r=n.window.radius;r*=factor;for(int k=0;k<3;k++)r[k]=std::clamp(r[k],.001f,10000.f);if(windowChanged)windowChanged();invalidate();
    } else {auto dir=camera.eye-camera.target;camera.eye=camera.target+dir.normalized()*std::clamp(dir.length()*factor,.1f,10000.f);invalidate(true);}e->accept();
}
