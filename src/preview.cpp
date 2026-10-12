#include "preview.h"
#include <rhi/qrhi.h>
#include <QFile>
#include <stdexcept>

struct PreviewReadback::Impl {
    QRhi *rhi;
    QRhiTexture *source = nullptr;
    std::unique_ptr<QRhiTexture> texture;
    std::unique_ptr<QRhiTextureRenderTarget> target;
    std::unique_ptr<QRhiRenderPassDescriptor> pass;
    std::unique_ptr<QRhiSampler> sampler;
    std::unique_ptr<QRhiBuffer> settings;
    std::unique_ptr<QRhiShaderResourceBindings> bindings;
    std::unique_ptr<QRhiGraphicsPipeline> pipeline;
    QRhiReadbackResult result;
    bool pending = false;
    std::function<void(QImage)> callback;
    explicit Impl(QRhi *r):rhi(r) {}
    ~Impl() {
        callback = {};
        if(pending)rhi->finish(); // Only resource destruction, never the sampling path.
        pipeline.reset();bindings.reset();target.reset();pass.reset();texture.reset();
    }
    void prepare(QRhiTexture *input) {
        if(source==input && pipeline)return;
        pipeline.reset();bindings.reset();target.reset();pass.reset();texture.reset();
        source=input;
        texture.reset(rhi->newTexture(QRhiTexture::RGBA8,QSize(420,240),1,
                                     QRhiTexture::RenderTarget|QRhiTexture::UsedAsTransferSource));
        if(!texture->create())throw std::runtime_error("Cannot allocate preview texture");
        target.reset(rhi->newTextureRenderTarget(QRhiTextureRenderTargetDescription(QRhiColorAttachment(texture.get()))));
        pass.reset(target->newCompatibleRenderPassDescriptor());target->setRenderPassDescriptor(pass.get());
        if(!target->create())throw std::runtime_error("Cannot create preview render target");
        sampler.reset(rhi->newSampler(QRhiSampler::Linear,QRhiSampler::Linear,QRhiSampler::None,QRhiSampler::ClampToEdge,QRhiSampler::ClampToEdge));
        if(!sampler->create())throw std::runtime_error("Cannot create preview sampler");
        settings.reset(rhi->newBuffer(QRhiBuffer::Dynamic,QRhiBuffer::UniformBuffer,16));
        if(!settings->create())throw std::runtime_error("Cannot allocate preview settings");
        bindings.reset(rhi->newShaderResourceBindings());
        bindings->setBindings({QRhiShaderResourceBinding::sampledTexture(0,QRhiShaderResourceBinding::FragmentStage,source,sampler.get()),
                               QRhiShaderResourceBinding::uniformBuffer(1,QRhiShaderResourceBinding::VertexStage,settings.get())});
        if(!bindings->create())throw std::runtime_error("Cannot bind preview texture");
        auto shader=[](const char *path){QFile file(QString::fromUtf8(path));if(!file.open(QIODevice::ReadOnly))throw std::runtime_error("Missing preview shader");return QShader::fromSerialized(file.readAll());};
        pipeline.reset(rhi->newGraphicsPipeline());
        pipeline->setShaderStages({{QRhiShaderStage::Vertex,shader(":/shaders/preview.vert.qsb")},
                                   {QRhiShaderStage::Fragment,shader(":/shaders/preview.frag.qsb")}});
        pipeline->setShaderResourceBindings(bindings.get());pipeline->setRenderPassDescriptor(pass.get());
        if(!pipeline->create())throw std::runtime_error("Cannot create preview pipeline");
    }
};
PreviewReadback::PreviewReadback(QRhi *rhi):d(std::make_unique<Impl>(rhi)) {}
PreviewReadback::~PreviewReadback()=default;
bool PreviewReadback::pending() const {return d->pending;}
void PreviewReadback::request(QRhiCommandBuffer *cb,QRhiTexture *source,std::function<void(QImage)> completed) {
    if(d->pending)return;
    d->prepare(source);d->callback=std::move(completed);
    float params[4]={d->rhi->isYUpInNDC()!=d->rhi->isYUpInFramebuffer()?1.f:0.f,0,0,0};
    auto updates=d->rhi->nextResourceUpdateBatch();updates->updateDynamicBuffer(d->settings.get(),0,16,params);
    cb->beginPass(d->target.get(),Qt::black,{1,0},updates);
    cb->setGraphicsPipeline(d->pipeline.get());cb->setViewport({0,0,420,240});cb->setShaderResources();cb->draw(3);cb->endPass();
    d->pending=true;
    auto state=d.get();
    // Impl can drain a pending readback from its destructor, after the owning
    // unique_ptr has already been cleared. Capture the still-live Impl itself.
    d->result.completed=[state]{
        state->pending=false;
        if(!state->callback)return;
        if(state->result.pixelSize!=QSize(420,240) || state->result.data.size()<420*240*4){
            auto callback=std::move(state->callback);callback({});return;
        }
        QImage image(reinterpret_cast<const uchar*>(state->result.data.constData()),state->result.pixelSize.width(),
                     state->result.pixelSize.height(),QImage::Format_RGBA8888);
        auto copy=state->rhi->isYUpInFramebuffer()?image.flipped(Qt::Vertical):image.copy();
        auto callback=std::move(state->callback);callback(copy);
    };
    auto readback=d->rhi->nextResourceUpdateBatch();readback->readBackTexture(QRhiReadbackDescription(d->texture.get()),&d->result);
    cb->resourceUpdate(readback);
}
