#include <QFutureWatcher>
#include <QtConcurrent>
#include <QJsonDocument>
#include <QJsonArray>
#include "viewport.h"
#include "gpusort.h"
#include "preview.h"
#include "renderparameters.h"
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
        if(d.mask){p.setPen(QColor("#7ae1ba"));p.drawText(QRect(18,40,width()-36,22),Qt::AlignRight,"MASK / ALPHA");}
        if(view->selectionTool>=0&&view->showSelectionStrokes){
            auto draw=[&](const QPolygonF &points,bool positive){if(points.empty())return;p.setBrush(Qt::NoBrush);p.setPen(QPen(QColor(0,0,0,190),5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));if(points.size()>1)p.drawPolyline(points);p.drawEllipse(points.front(),5,5);p.setPen(QPen(positive?QColor("#71efaf"):QColor("#ff6378"),3,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));if(points.size()>1)p.drawPolyline(points);p.drawEllipse(points.front(),5,5);p.drawText(points.front()+QPointF(8,-7),positive?"+":"−");};
            if(d.selected>=0&&d.selected<int(d.nodes.size())){auto &s=d.nodes[d.selected].selection;if(s)for(auto v:s->strokes){auto stroke=v.toObject();if(stroke["camera"].toObject()!=view->camera.json()||std::abs(stroke["time"].toDouble()-d.time)>.001)continue;QPolygonF points;for(auto v:stroke["points"].toArray()){auto xy=v.toArray();points.append({xy[0].toDouble()*width(),xy[1].toDouble()*height()});}draw(points,stroke["positive"].toBool());}}
            if(view->drawingSelection)draw(view->strokePath,view->strokeMode!=2);
            for(auto value:view->pendingSelectionStrokes){auto stroke=value.toObject();if(d.selected<0||stroke["node"].toString()!=d.nodes[d.selected].id||stroke["camera"].toObject()!=view->camera.json()||std::abs(stroke["time"].toDouble()-d.time)>.001)continue;QPolygonF points;for(auto value:stroke["points"].toArray()){auto xy=value.toArray();points.append({xy[0].toDouble()*width(),xy[1].toDouble()*height()});}draw(points,stroke["positive"].toBool());}
        }
        if(!d.guides || d.selected<0 || d.selected>=int(d.nodes.size()))return;
        const auto &node=d.nodes[d.selected];
        p.setBrush(Qt::NoBrush);p.setPen(QPen(QColor(180,195,215,85),1,Qt::DashLine));
        for(int i=0;i<node.windowCount();++i)if(i!=node.selectedWindow){
            auto other=node.windowAt(d.time,i);if(!other.enabled)continue;
            auto outline=sl::windowGizmo(other,view->camera,view->projection(),view->size());if(outline.valid)p.drawPath(outline.outline);
        }
        auto w=node.windowAt(d.time);if(!w.enabled)return;
        auto g=sl::windowGizmo(w,view->camera,view->projection(),view->size());if(!g.valid)return;
        const QColor blue("#3786ff"),magenta("#ed44ec"),outerColor("#ffa45c");
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(220,230,240,45),.8));p.drawPath(g.context);
        p.setPen(QPen(QColor(0,0,0,165),3.3));p.drawPath(g.outline);
        p.setPen(QPen(QColor(248,248,248,240),1.6));p.drawPath(g.outline);
        p.setPen(QPen(QColor(0,0,0,100),2.2));p.drawPath(g.inner);
        p.setPen(QPen(QColor(190,198,208,190),.9));p.drawPath(g.inner);
        if(w.featherOut>0){p.setPen(QPen(outerColor,1,Qt::DashLine));p.drawPath(g.outer);}
        p.setPen(QPen(blue,1.1));p.drawRect(g.bounds);
        p.setFont(QFont("Arial",8,QFont::DemiBold));
        for(const auto &h:g.handles){
            if(h.action==sl::GizmoAction::Move)continue;
            if(h.action==sl::GizmoAction::Rotate){
                p.setPen(QPen(blue,1));p.drawLine(h.point,QPointF(h.point.x(),g.bounds.top()));
            }
            if(h.action==sl::GizmoAction::Axis){
                p.setPen(QPen(QColor(55,134,255,120),1));p.drawLine(g.center,h.point);
                p.setPen(QPen(QColor(0,0,0,210),3));p.drawText(h.point+QPointF(8,-5),QString("S%1").arg(QChar('X'+h.axis)));
                p.setPen(QColor("#b4d3ff"));p.drawText(h.point+QPointF(8,-5),QString("S%1").arg(QChar('X'+h.axis)));
            }
            if(h.action==sl::GizmoAction::MoveAxis){
                const QColor colors[]={QColor("#ff5555"),QColor("#5ee47d"),QColor("#519cff")};
                const auto color=colors[h.axis];auto direction=h.point-g.center;const auto length=std::hypot(direction.x(),direction.y());
                if(length>1)direction/=length;const QPointF side(-direction.y(),direction.x());
                p.setPen(QPen(QColor(0,0,0,175),4));p.drawLine(g.center,h.point);
                p.setPen(QPen(color,2));p.drawLine(g.center,h.point);p.setBrush(color);
                QPolygonF arrow;arrow<<h.point<<h.point-direction*10+side*4<<h.point-direction*10-side*4;p.drawPolygon(arrow);
                p.drawText(h.point+QPointF(7,-7),QString(QChar('X'+h.axis)));continue;
            }
            p.setPen(QPen(QColor(0,0,0,140),3.4));p.setBrush(Qt::white);p.drawEllipse(h.point,4.6,4.6);
            p.setPen(QPen(h.action==sl::GizmoAction::Feather?magenta:h.action==sl::GizmoAction::FeatherOuter?outerColor:blue,1.7));p.drawEllipse(h.point,4.6,4.6);
        }
        p.setPen(QPen(QColor(0,0,0,180),3.5));
        for(int axis=0;axis<2;++axis){QPointF d=axis?QPointF(0,1):QPointF(1,0);p.drawLine(g.center-d*17,g.center-d*6);p.drawLine(g.center+d*6,g.center+d*17);}
        p.setPen(QPen(Qt::white,1.7));
        for(int axis=0;axis<2;++axis){QPointF d=axis?QPointF(0,1):QPointF(1,0);p.drawLine(g.center-d*17,g.center-d*6);p.drawLine(g.center+d*6,g.center+d*17);}
        p.setPen(QPen(Qt::white,2));p.setBrush(QColor("#14161a"));p.drawEllipse(g.center,4.3,4.3);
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
    setColorBufferFormat(TextureFormat::RGBA16F);setMinimumSize(320,180);setFocusPolicy(Qt::StrongFocus);setMouseTracking(true);
    setToolTip("Window：白色中心平移 · 红绿蓝 X/Y/Z 世界轴移动 · SX/SY/SZ 局部半尺寸\n顶部蓝点旋转 · 品红向内增加内羽化 · 橙色向外增加外羽化 · Shift+中心拖动调整深度\nAlt+拖动移动 Window · Alt+滚轮缩放 Window");
    overlay=new GuideOverlay(this);
    connect(this,&QRhiWidget::renderFailed,this,[this]{emit error("GPU 视口初始化失败。请检查显卡驱动与 Qt 后端。");});
}
Viewport::~Viewport(){if(selectionCancel)selectionCancel->store(true);releaseResources();}
void Viewport::releaseResources(){scopesRequested|=scopeReadback && scopeReadback->pending();scopeReadback.reset();previewRequested|=preview && preview->pending();preview.reset();gpuSort.reset();gpuAvailable=false;pipeline.reset();bindings.reset();sampler.reset();texture.reset();shTexture.reset();selectionTexture.reset();alphaBuffer.reset();selectionDirty=true;indexBuffer.reset();uniformBuffer.reset();colorTransformBuffer.reset();shViewBuffer.reset();owner=nullptr;sourceDirty=true;}
void Viewport::setSortBackend(QString backend){sortBackend=backend;invalidate(true);}
void Viewport::requestPreview(){if(!previewDisabled && (!preview || !preview->pending())){previewRequested=true;update();}}
void Viewport::requestScopes(QSize size){
    scopePlotSize=size;
    // Retain one latest request while the prior readback is in flight. Dropping
    // it would add a whole timer interval whenever completion misses a tick.
    if(!scopesDisabled){scopesRequested=true;update();}
}
void Viewport::setScene(std::shared_ptr<sl::Scene> s) {
    drawingSelection=false;strokePath.clear();
    ++sceneGeneration;
    if(selectionCancel)selectionCancel->store(true);selectionKey.clear();requestedSelectionKey.clear();selectionData={0};selectionSlots.fill(-2);selectionDirty=true;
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
    scopesRequested|=scopeReadback && scopeReadback->pending();scopeReadback.reset();
    scopeReadback=std::make_unique<ScopeReadback>(rhi());scopesDisabled=false;
    // Color attachments may be recreated (even at the same address) on resize.
    previewRequested|=preview && preview->pending();
    preview.reset();preview=std::make_unique<PreviewReadback>(rhi());previewDisabled=false;
}
void Viewport::uploadScene(QRhiCommandBuffer *cb) {
    scopesRequested|=scopeReadback && scopeReadback->pending();scopeReadback.reset();
    previewRequested|=preview && preview->pending();
    preview.reset();gpuSort.reset();gpuAvailable=false;
    pipeline.reset();bindings.reset();texture.reset();shTexture.reset();indexBuffer.reset();
    // Tile uploads to avoid multi-gigabyte QByteArray / backend integer limits.
    auto upload=[&](std::unique_ptr<QRhiTexture> &target,const void *data,size_t bytes) {
        const int limit=rhi()->resourceLimit(QRhi::TextureSizeMax);
        const int width=std::min(16384,limit);
        const int height=int((bytes+size_t(width)*16-1)/(size_t(width)*16));
        if(height>limit)throw std::runtime_error("Scene exceeds GPU texture limit.");
        target.reset(rhi()->newTexture(QRhiTexture::RGBA32F,QSize(width,std::max(1,height))));
        if(!target->create())throw std::runtime_error("Cannot allocate float32 Gaussian texture.");
        for(int row=0;row<std::max(1,height);row+=128){
            const int rows=std::min(128,std::max(1,height)-row);
            QByteArray payload(qsizetype(width)*rows*16,0);
            const size_t offset=size_t(row)*width*16;
            if(offset<bytes)std::memcpy(payload.data(),static_cast<const char*>(data)+offset,std::min(size_t(payload.size()),bytes-offset));
            QRhiTextureSubresourceUploadDescription part(payload);
            part.setDestinationTopLeft(QPoint(0,row));part.setSourceSize(QSize(width,rows));
            auto updates=rhi()->nextResourceUpdateBatch();
            updates->uploadTexture(target.get(),QRhiTextureUploadDescription({QRhiTextureUploadEntry(0,0,part)}));
            cb->resourceUpdate(updates);
        }
    };
    if(scene->shDegree && scene->shRest.size()!=scene->splats.size())throw std::runtime_error("Incomplete SH3 scene.");
    upload(texture,scene->splats.data(),scene->splats.size()*sizeof(sl::Splat));
    upload(shTexture,scene->shRest.data(),scene->shRest.size()*sizeof(std::array<float,48>));
    if(!shViewBuffer){shViewBuffer.reset(rhi()->newBuffer(QRhiBuffer::Dynamic,QRhiBuffer::UniformBuffer,16));if(!shViewBuffer->create())throw std::runtime_error("Cannot allocate SH camera buffer.");}
    indexBuffer.reset(rhi()->newBuffer(QRhiBuffer::Dynamic,QRhiBuffer::VertexBuffer,int(scene->splats.size()*4)));
    if(!indexBuffer->create())throw std::runtime_error("Cannot allocate index buffer.");
    if(!uniformBuffer){uniformBuffer.reset(rhi()->newBuffer(QRhiBuffer::Dynamic,QRhiBuffer::UniformBuffer,sizeof(sl::RenderParameters)));if(!uniformBuffer->create())throw std::runtime_error("Cannot allocate grade buffer.");}
    if(!colorTransformBuffer){colorTransformBuffer.reset(rhi()->newBuffer(QRhiBuffer::Dynamic,QRhiBuffer::UniformBuffer,sizeof(sl::ColorTransforms)));if(!colorTransformBuffer->create())throw std::runtime_error("Cannot allocate CST buffer.");}
    if(!sampler){sampler.reset(rhi()->newSampler(QRhiSampler::Nearest,QRhiSampler::Nearest,QRhiSampler::None,QRhiSampler::ClampToEdge,QRhiSampler::ClampToEdge));sampler->create();}
    if(!alphaBuffer){alphaBuffer.reset(rhi()->newBuffer(QRhiBuffer::Dynamic,QRhiBuffer::UniformBuffer,1616));if(!alphaBuffer->create())throw std::runtime_error("Cannot allocate alpha graph buffer.");}
    selectionDirty=true;uploadSelections(cb);
    gpuSort=std::make_unique<sl::GpuSort>();QString computeError;
    gpuAvailable=gpuSort->create(rhi(),texture.get(),unsigned(scene->splats.size()),&computeError);
    setProperty("gpuSortAvailable",gpuAvailable);setProperty("gpuSortError",computeError);
    if(!gpuAvailable)gpuSort.reset();
    preview=std::make_unique<PreviewReadback>(rhi());previewDisabled=false;
    scopeReadback=std::make_unique<ScopeReadback>(rhi());scopesDisabled=false;
    sourceDirty=false;sortDirty=true;
}
void Viewport::bindScene(){
    bindings.reset(rhi()->newShaderResourceBindings());bindings->setBindings({
        QRhiShaderResourceBinding::uniformBuffer(0,QRhiShaderResourceBinding::VertexStage,uniformBuffer.get()),
        QRhiShaderResourceBinding::sampledTexture(1,QRhiShaderResourceBinding::VertexStage,texture.get(),sampler.get()),
        QRhiShaderResourceBinding::uniformBuffer(2,QRhiShaderResourceBinding::VertexStage,colorTransformBuffer.get()),
        QRhiShaderResourceBinding::sampledTexture(3,QRhiShaderResourceBinding::VertexStage,shTexture.get(),sampler.get()),
        QRhiShaderResourceBinding::uniformBuffer(4,QRhiShaderResourceBinding::VertexStage,shViewBuffer.get()),
        QRhiShaderResourceBinding::uniformBuffer(5,QRhiShaderResourceBinding::VertexStage,alphaBuffer.get()),
        QRhiShaderResourceBinding::sampledTexture(6,QRhiShaderResourceBinding::VertexStage,selectionTexture.get(),sampler.get())});
    if(!bindings->create())throw std::runtime_error("Cannot bind GPU scene resources.");
}
void Viewport::updateSelections(){
    QJsonArray keys;for(auto &n:document->nodes)keys.append(n.selection?QJsonValue(n.selection->json()):QJsonValue());
    QJsonObject keyObject{{"nodes",keys},{"features",scene->features?scene->features->id:QString()}};
    auto key=QJsonDocument(keyObject).toJson(QJsonDocument::Compact);
    if(key==requestedSelectionKey)return;
    requestedSelectionKey=key;if(selectionCancel)selectionCancel->store(true);
    auto cancel=selectionCancel=std::make_shared<std::atomic<bool>>(false);
    auto selectionScene=std::make_shared<sl::Scene>();selectionScene->assetHash=scene->assetHash;selectionScene->features=scene->features;selectionScene->savedSelections=scene->savedSelections;
    auto nodes=document->nodes;size_t count=scene->splats.size();
    struct Result{std::vector<float> data;std::array<int,16> mapping;QString error;};
    QElapsedTimer queryTimer;queryTimer.start();auto watcher=new QFutureWatcher<Result>(this);
    connect(watcher,&QFutureWatcher<Result>::finished,this,[this,watcher,key,cancel,queryTimer]{
        auto result=watcher->result();watcher->deleteLater();if(cancel->load()||key!=requestedSelectionKey)return;
        setProperty("selectionQueryMs",queryTimer.elapsed());selectionKey=key;selectionData=std::move(result.data);selectionSlots=result.mapping;selectionDirty=true;
        if(!result.error.isEmpty()||std::any_of(selectionSlots.begin(),selectionSlots.end(),[](int slot){return slot>=0;}))emit selectionStatus(result.error.isEmpty()?"选区已更新":result.error);invalidate();
    });
    watcher->setFuture(QtConcurrent::run([selectionScene,nodes,count,cancel]{
        Result r;r.mapping.fill(-2);int slot=0;
        try{for(int i=0;i<int(nodes.size());i++)if(nodes[i].selection){
            std::vector<float> w;auto query=sl::selectionQueryKey(*nodes[i].selection);
            for(auto &saved:selectionScene->savedSelections)if(saved.assetHash==selectionScene->assetHash&&saved.queryKey==query&&saved.weights&&saved.weights->size()==count){w=*saved.weights;break;}
            if(w.empty()){
                auto field=selectionScene->features;
                if(!field||field->id!=nodes[i].selection->featureId){r.error="未找到此选区的已保存结果或分析，选区保持关闭";continue;}
                w=field->query(*nodes[i].selection,[cancel]{return cancel->load();});
            }
            if(cancel->load())return r;
            if(w.size()!=count)throw std::runtime_error("Incomplete selection weights.");
            r.mapping[i]=slot++;r.data.insert(r.data.end(),w.begin(),w.end());
        }}catch(const std::exception&e){r.error=QString::fromUtf8(e.what());r.mapping.fill(-2);r.data.clear();}
        if(r.data.empty())r.data={0};return r;
    }));
}
void Viewport::uploadSelections(QRhiCommandBuffer *cb){
    if(!selectionDirty&&selectionTexture)return;
    pipeline.reset();bindings.reset();selectionTexture.reset();
    int limit=rhi()->resourceLimit(QRhi::TextureSizeMax),width=std::min(16384,limit);
    size_t bytes=selectionData.size()*4;int height=int((bytes+size_t(width)*16-1)/(size_t(width)*16));
    if(height>limit)throw std::runtime_error("Selection exceeds GPU texture limit.");
    selectionTexture.reset(rhi()->newTexture(QRhiTexture::RGBA32F,QSize(width,std::max(1,height))));
    if(!selectionTexture->create())throw std::runtime_error("Cannot allocate selection texture.");
    for(int row=0;row<std::max(1,height);row+=128){int rows=std::min(128,std::max(1,height)-row);QByteArray payload(qsizetype(width)*rows*16,0);size_t offset=size_t(row)*width*16;
        if(offset<bytes)std::memcpy(payload.data(),reinterpret_cast<const char*>(selectionData.data())+offset,std::min(size_t(payload.size()),bytes-offset));
        QRhiTextureSubresourceUploadDescription part(payload);part.setDestinationTopLeft({0,row});part.setSourceSize({width,rows});auto updates=rhi()->nextResourceUpdateBatch();updates->uploadTexture(selectionTexture.get(),QRhiTextureUploadDescription({QRhiTextureUploadEntry(0,0,part)}));cb->resourceUpdate(updates);
    }selectionDirty=false;bindScene();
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
        const auto size=renderTarget()->pixelSize();
        const auto u=sl::packRenderParameters(*document,camera.view(),projection(),rhi()->clipSpaceCorrMatrix(),size,maxSigma);
        const auto transforms=sl::packColorTransforms(*document);
        updateSelections();
        if(sourceDirty)uploadScene(cb);else uploadSelections(cb);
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
        QElapsedTimer uploadTimer;uploadTimer.start();
        auto updates=rhi()->nextResourceUpdateBatch();
        struct AlphaNode{float state[4],info[4],inputs[16];};
        struct AlphaGraph{AlphaNode nodes[16];float order[16],info[4];} graph{};
        static_assert(sizeof(graph)==1616);
        auto order=sl::alphaOrder(*document);for(size_t k=0;k<order.size();k++)graph.order[k]=float(order[k]);
        graph.info[0]=float(scene->splats.size());
        for(size_t i=0;i<document->nodes.size();i++){auto &n=document->nodes[i];auto &g=graph.nodes[i];
            g.state[0]=n.selection?(selectionKey==requestedSelectionKey?selectionSlots[i]:-2):-1;
            g.state[1]=n.alphaInvert;g.state[2]=n.maskOnly;g.state[3]=n.selection.has_value()||n.hasEnabledWindow();
            g.info[0]=int(n.alphaOperation);g.info[1]=n.alphaInputs.size();g.info[2]=n.selection.has_value()||!n.alphaInputs.empty()||n.alphaInvert;
            for(int k=0;k<n.alphaInputs.size();k++){int j=0;while(document->nodes[j].id!=n.alphaInputs[k])j++;g.inputs[k]=float(j);}
        }
        updates->updateDynamicBuffer(alphaBuffer.get(),0,sizeof(graph),&graph);
        const float shView[4]={camera.eye.x(),camera.eye.y(),camera.eye.z(),float(scene->shDegree)};
        updates->updateDynamicBuffer(shViewBuffer.get(),0,16,shView);updates->updateDynamicBuffer(uniformBuffer.get(),0,sizeof(u),&u);updates->updateDynamicBuffer(colorTransformBuffer.get(),0,sizeof(transforms),&transforms);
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
        if(scopesRequested && !scopesDisabled && scopeReadback && !scopeReadback->pending()){
            scopesRequested=false;const auto generation=sceneGeneration;
            try{
                scopeReadback->request(cb,colorTexture(),++scopeSequence,scopePlotSize,[this,generation](ScopeFrame frame){
                    if(generation==sceneGeneration){setProperty("scopeLatencyMs",frame.latencyMs);emit scopesReady(std::move(frame));}
                });
            }catch(const std::exception &e){
                scopesDisabled=true;setProperty("scopesError",QString::fromUtf8(e.what()));
                emit scopesError(QString("示波器不可用：%1").arg(QString::fromUtf8(e.what())));
            }
        }
        if(scopeReadback && scopeReadback->pending())QTimer::singleShot(16,this,[this]{if(scopeReadback && scopeReadback->pending())update();});
        if(preview && preview->pending())QTimer::singleShot(16,this,[this]{if(preview && preview->pending())update();});
        const auto &stats=temporalIndex.stats();
        setProperty("performance",QJsonObject{{"queryMs",queryMs},{"sortMs",sortMs},{"uploadRecordMs",uploadMs},
                    {"sortBackend",gpuActive?"gpu":"cpu"},{"temporalCandidates",int(stats.candidateCount)},
                    {"intervalTests",int(stats.intervalTests)},{"indexBytes",double(stats.memoryBytes)}});
        emit frameStats(drawnInstances,timer.nsecsElapsed()/1e6);
    } catch(const std::exception &e) {failed=true;emit error(QString::fromUtf8(e.what()));cb->beginPass(renderTarget(),Qt::black,{1,0});cb->endPass();}
}
static bool selectedWindow(const sl::Document *doc) {
    return doc && doc->selected>=0 && doc->selected<int(doc->nodes.size()) && doc->nodes[doc->selected].selectedWindow>=0
        && doc->nodes[doc->selected].selectedWindow<doc->nodes[doc->selected].windowCount() && doc->nodes[doc->selected].activeWindow().enabled;
}
static const sl::GizmoHandle *hitHandle(const sl::WindowGizmo &g,QPointF point) {
    if(!g.valid)return nullptr;
    for(auto i=g.handles.rbegin();i!=g.handles.rend();++i)
        if(QLineF(i->point,point).length()<=9)return &*i;
    // The shafts are drag targets too; exclude the center so free-plane movement
    // remains easy to pick where the three arrows meet.
    for(auto i=g.handles.rbegin();i!=g.handles.rend();++i)if(i->action==sl::GizmoAction::MoveAxis){
        auto axis=i->point-g.center;double squared=QPointF::dotProduct(axis,axis);
        if(squared<1)continue;
        double t=QPointF::dotProduct(point-g.center,axis)/squared;
        if(t>.22&&t<1&&QLineF(point,g.center+axis*t).length()<=6)return &*i;
    }
    return nullptr;
}
static bool worldAxisParameter(QPointF point,QSize size,const sl::Camera &camera,const QMatrix4x4 &projection,QVector3D center,int axis,double &parameter) {
    bool invertible=false;auto inverse=(projection*camera.view()).inverted(&invertible);if(!invertible)return false;
    const QVector3D farPoint=inverse.map(QVector3D(float(point.x()/std::max(1,size.width())*2-1),float(1-point.y()/std::max(1,size.height())*2),1));
    const auto ray=(farPoint-camera.eye).normalized(),origin=camera.eye-center;
    const double parallel=ray[axis],denominator=1-parallel*parallel;if(denominator<.002)return false;
    parameter=(origin[axis]-parallel*QVector3D::dotProduct(ray,origin))/denominator;
    return std::isfinite(parameter);
}
void Viewport::cancelSelectionStroke(){++selectionGesture;drawingSelection=false;strokePath.clear();overlay->update();}
void Viewport::sampleSelection(QPointF point){
    point.setX(std::clamp(point.x(),0.,double(width())));point.setY(std::clamp(point.y(),0.,double(height())));
    if(strokePath.size()<2048)strokePath.append(point);
    overlay->update();
}
void Viewport::mousePressEvent(QMouseEvent *e) {
    setFocus();lastMouse=e->pos();draggingWindow=false;
    if(selectionTool>=0&&e->button()==Qt::LeftButton&&scene&&document){
        if(selectionInputPending){emit selectionStatus("正在处理上一笔，请稍候…");e->accept();return;}
        if(selectionStrokeStarted)selectionStrokeStarted();
        drawingSelection=true;strokeMode=selectionTool;if(e->modifiers()&(Qt::ControlModifier|Qt::MetaModifier))strokeMode=2;else if(e->modifiers()&Qt::ShiftModifier)strokeMode=1;
        strokeNode=document->selected;strokeNodeId=document->nodes[strokeNode].id;strokeCamera=camera.json();strokeTime=document->time;
        strokePath.clear();sampleSelection(e->position());e->accept();return;
    }
    if(windowEditingEnabled && selectedWindow(document) && e->button()==Qt::LeftButton) {
        auto w=document->nodes[document->selected].windowAt(document->time);
        auto g=sl::windowGizmo(w,camera,projection(),size());
        auto h=document->guides?hitHandle(g,e->position()):nullptr;
        if(h || (e->modifiers()&Qt::AltModifier)) {
            if(windowEditStarted)windowEditStarted();
            draggingWindow=true;dragDocument=document;dragNode=document->selected;dragWindowIndex=document->nodes[dragNode].selectedWindow;dragStart=e->position();dragWindow=w;dragGizmo=g;
            dragHandle=h?*h:sl::GizmoHandle{g.center,sl::GizmoAction::Move,-1,{}};
            document->nodes[dragNode].activeWindow()=w;e->accept();
        }
    }
}
void Viewport::mouseMoveEvent(QMouseEvent *e) {
    if(selectionTool>=0&&(e->buttons()&Qt::LeftButton)){if(drawingSelection)sampleSelection(e->position());e->accept();return;}
    if(e->buttons()==Qt::NoButton){
        const sl::GizmoHandle *h=nullptr;
        sl::WindowGizmo g;
        if(windowEditingEnabled && selectedWindow(document) && document->guides){g=sl::windowGizmo(document->nodes[document->selected].windowAt(document->time),camera,projection(),size());h=hitHandle(g,e->position());}
        setCursor(h?(h->action==sl::GizmoAction::Move?Qt::SizeAllCursor:h->action==sl::GizmoAction::Rotate?Qt::CrossCursor:(h->action==sl::GizmoAction::Feather || h->action==sl::GizmoAction::FeatherOuter)?Qt::PointingHandCursor:Qt::SizeFDiagCursor):(selectionTool>=0?Qt::CrossCursor:Qt::ArrowCursor));
        return;
    }
    auto delta=e->pos()-lastMouse;lastMouse=e->pos();
    QVector3D forward=(camera.target-camera.eye).normalized(),right=QVector3D::crossProduct(forward,camera.up).normalized(),up=QVector3D::crossProduct(right,forward).normalized();
    float dist=(camera.eye-camera.target).length(),scale=2*dist*std::tan(qDegreesToRadians(camera.fov*.5f))/std::max(1,height());
    if(draggingWindow) {
        if(!windowEditingEnabled || document!=dragDocument || !selectedWindow(document) || document->selected!=dragNode || document->nodes[dragNode].selectedWindow!=dragWindowIndex)return;
        auto &w=document->nodes[dragNode].activeWindow();w=dragWindow;
        auto movement=e->position()-dragStart;
        switch(dragHandle.action){
        case sl::GizmoAction::Move: {
            float depth=std::max(.05f,QVector3D::dotProduct(dragWindow.center-camera.eye,forward));
            float unit=2*depth*std::tan(qDegreesToRadians(camera.fov*.5f))/std::max(1,height());
            if(e->modifiers()&Qt::ShiftModifier)w.center+=forward*(-movement.y()*unit);
            else w.center+=right*(movement.x()*unit)-up*(movement.y()*unit);
            break;
        }
        case sl::GizmoAction::MoveAxis: {
            double start=0,current=0;
            if(worldAxisParameter(dragStart,size(),camera,projection(),dragWindow.center,dragHandle.axis,start)
                && worldAxisParameter(e->position(),size(),camera,projection(),dragWindow.center,dragHandle.axis,current))
                w.center[dragHandle.axis]+=float(current-start);
            break;
        }
        case sl::GizmoAction::Scale: {
            auto start=QLineF(dragGizmo.center,dragStart).length();
            float factor=start>1?QLineF(dragGizmo.center,e->position()).length()/start:1;
            w.radius*=factor;break;
        }
        case sl::GizmoAction::Axis: {
            auto axis=dragHandle.point-dragGizmo.center;double squared=QPointF::dotProduct(axis,axis);
            if(squared>1)w.radius[dragHandle.axis]*=std::max(.001,1+QPointF::dotProduct(movement,axis)/squared);
            break;
        }
        case sl::GizmoAction::Rotate: {
            auto a=dragStart-dragGizmo.center,b=e->position()-dragGizmo.center;
            float angle=qRadiansToDegrees(std::atan2(b.y(),b.x())-std::atan2(a.y(),a.x()));
            w.rotation=(QQuaternion::fromAxisAndAngle(forward,angle)*QQuaternion::fromEulerAngles(dragWindow.rotation)).toEulerAngles();break;
        }
        case sl::GizmoAction::FeatherOuter: {
            const float extent=dragHandle.direction.x()?dragGizmo.bounds.width()/2:dragGizmo.bounds.height()/2;
            w.featherOut=std::clamp(dragWindow.featherOut+float(QPointF::dotProduct(movement,dragHandle.direction)/std::max(1.f,extent)),0.f,1.f);break;
        }
        case sl::GizmoAction::Feather: {
            float extent=dragHandle.direction.x()?dragGizmo.bounds.width()/2:dragGizmo.bounds.height()/2;
            w.feather=std::clamp(dragWindow.feather-float(QPointF::dotProduct(movement,dragHandle.direction)/std::max(1.f,extent)),0.f,1.f);break;
        }
        }
        for(int k=0;k<3;++k)w.radius[k]=std::clamp(w.radius[k],.001f,10000.f);
        if(windowChanged)windowChanged();invalidate();return;
    }
    if((e->buttons()&Qt::RightButton && selectionTool<0) || e->buttons()&Qt::MiddleButton || e->modifiers()&Qt::ShiftModifier) {
        auto move=-right*(delta.x()*scale)+up*(delta.y()*scale);camera.eye+=move;camera.target+=move;
    } else {
        auto v=camera.eye-camera.target;auto yaw=QQuaternion::fromAxisAndAngle(camera.up,-delta.x()*.3f);v=yaw.rotatedVector(v);
        right=QVector3D::crossProduct(-v.normalized(),camera.up).normalized();auto pitch=QQuaternion::fromAxisAndAngle(right,-delta.y()*.3f);
        auto candidate=pitch.rotatedVector(v);if(std::abs(QVector3D::dotProduct(candidate.normalized(),camera.up.normalized()))<.995f)v=candidate;
        camera.eye=camera.target+v;
    }invalidate(true);
}
void Viewport::mouseReleaseEvent(QMouseEvent *event){
    if(drawingSelection&&event->button()==Qt::LeftButton){
        if(selectionTool>=0&&document&&document->selected==strokeNode&&document->nodes[strokeNode].id==strokeNodeId&&camera.json()==strokeCamera&&document->time==strokeTime){
            sampleSelection(event->position());QJsonArray points;for(auto p:strokePath)points.append(QJsonArray{p.x()/width(),p.y()/height()});
            auto path=strokePath;auto pickedScene=scene;auto pickedCamera=camera;auto renderSize=renderTarget()?renderTarget()->pixelSize():size();auto logicalSize=size();auto time=strokeTime;auto sigma=maxSigma;
            auto nodeSnapshot=document->nodes[strokeNode].json();auto target=strokeNode;int mode=strokeMode;
            QJsonObject stroke{{"points",points},{"camera",strokeCamera},{"time",strokeTime},{"positive",strokeMode!=2}};
            auto gesture=++selectionGesture;selectionInputPending=true;emit selectionStatus("正在识别笔画…");
            auto watcher=new QFutureWatcher<std::vector<quint32>>(this);QElapsedTimer timer;timer.start();
            connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,pickedScene,nodeSnapshot,target,mode,stroke,timer,gesture]{
                auto ids=watcher->result();watcher->deleteLater();selectionInputPending=false;setProperty("selectionPickMs",timer.elapsed());
                if(gesture!=selectionGesture)return;
                if(scene!=pickedScene||!document||document->selected!=target||target>=int(document->nodes.size())||document->nodes[target].json()!=nodeSnapshot){emit selectionStatus("节点已更改，本次笔画已取消");return;}
                if(!ids.empty()&&selectionStrokeFinished)selectionStrokeFinished(ids,mode,stroke);else emit selectionStatus("笔画未碰到可见高斯，请画在物体内部");
            });
            watcher->setFuture(QtConcurrent::run([path,pickedScene,pickedCamera,renderSize,logicalSize,time,sigma]{
                std::vector<quint32> ids;std::vector<double> distance(path.size(),0);for(int i=1;i<path.size();i++)distance[i]=distance[i-1]+QLineF(path[i-1],path[i]).length();
                int samples=std::clamp(int(std::ceil(distance.back()/12))+1,1,32);size_t segment=1;
                for(int i=0;i<samples;i++){double at=samples==1?0:distance.back()*i/(samples-1);while(segment<distance.size()&&distance[segment]<at)segment++;auto p=path.front();
                    if(segment<distance.size()&&distance[segment]>distance[segment-1])p=path[int(segment)-1]+(path[int(segment)]-path[int(segment)-1])*((at-distance[segment-1])/(distance[segment]-distance[segment-1]));
                    QPointF pixel(p.x()*renderSize.width()/logicalSize.width(),p.y()*renderSize.height()/logicalSize.height());auto hit=sl::pickGaussian(*pickedScene,pickedCamera,renderSize,pixel,time,sigma);
                    if(hit&&std::find(ids.begin(),ids.end(),hit->gaussian)==ids.end())ids.push_back(hit->gaussian);
                }return ids;
            }));
        }
        drawingSelection=false;strokePath.clear();overlay->update();event->accept();return;
    }
    bool edited=draggingWindow;draggingWindow=false;dragNode=dragWindowIndex=-1;dragDocument=nullptr;
    if(edited && windowEditFinished)windowEditFinished();
}
void Viewport::wheelEvent(QWheelEvent *e) {
    float factor=std::exp(-e->angleDelta().y()*.001f);
    if(windowEditingEnabled && (e->modifiers()&Qt::AltModifier) && selectedWindow(document)) {
        auto &n=document->nodes[document->selected];n.activeWindow()=n.windowAt(document->time);auto &r=n.activeWindow().radius;r*=factor;for(int k=0;k<3;k++)r[k]=std::clamp(r[k],.001f,10000.f);if(windowChanged)windowChanged();invalidate();
    } else {auto dir=camera.eye-camera.target;camera.eye=camera.target+dir.normalized()*std::clamp(dir.length()*factor,.1f,10000.f);invalidate(true);}e->accept();
}
