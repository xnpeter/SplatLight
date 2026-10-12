#include "gpusort.h"
#include <rhi/qrhi.h>
#include <QFile>
#include <array>
#include <cstring>
#include <stdexcept>

namespace sl {
namespace {
constexpr unsigned Workgroup = 256;
struct Params { float view[16]; unsigned config[4]; float frame[4]; };
static_assert(sizeof(Params)==96);
QShader loadShader(const char *name) {
    QFile f(QStringLiteral(":/shaders/")+QString::fromLatin1(name)+QStringLiteral(".qsb"));
    if(!f.open(QIODevice::ReadOnly))throw std::runtime_error("Missing compute shader resource.");
    auto s=QShader::fromSerialized(f.readAll());
    if(!s.isValid())throw std::runtime_error("Invalid compute shader resource.");
    return s;
}
}
struct GpuSort::Impl {
    QRhi *rhi=nullptr;
    unsigned sceneCount=0,capacity=0,count=0;
    int alignment=0;
    std::unique_ptr<QRhiSampler> sampler;
    std::unique_ptr<QRhiBuffer> uniforms,candidates,histogram,prefix,output;
    std::array<std::unique_ptr<QRhiBuffer>,2> keys;
    std::array<std::unique_ptr<QRhiComputePipeline>,5> pipelines;
    std::unique_ptr<QRhiShaderResourceBindings> keyBindings,outputBindings;
    std::array<std::unique_ptr<QRhiShaderResourceBindings>,8> histogramBindings,prefixBindings,scatterBindings;
    std::unique_ptr<QRhiBuffer> buffer(QRhiBuffer::Type type,QRhiBuffer::UsageFlags usage,unsigned size) {
        std::unique_ptr<QRhiBuffer> b(rhi->newBuffer(type,usage,size));
        if(!b->create())throw std::runtime_error("GPU sorting buffer allocation failed.");
        return b;
    }
    std::unique_ptr<QRhiShaderResourceBindings> bindings(std::initializer_list<QRhiShaderResourceBinding> list) {
        std::unique_ptr<QRhiShaderResourceBindings> b(rhi->newShaderResourceBindings());
        b->setBindings(list);
        if(!b->create())throw std::runtime_error("GPU sorting bindings failed.");
        return b;
    }
    QRhiShaderResourceBinding uniform(unsigned pass) {
        return QRhiShaderResourceBinding::uniformBuffer(0,QRhiShaderResourceBinding::ComputeStage,uniforms.get(),pass*alignment,sizeof(Params));
    }
    void dispatch(QRhiCommandBuffer *cb,int pipeline,QRhiShaderResourceBindings *bindings,unsigned groups) {
        // Separate passes establish portable storage read/write barriers across all QRhi backends.
        cb->beginComputePass();
        cb->setComputePipeline(pipelines[pipeline].get());
        cb->setShaderResources(bindings);
        cb->dispatch(int(groups),1,1);
        cb->endComputePass();
    }
};
GpuSort::GpuSort()=default;
GpuSort::~GpuSort()=default;
bool GpuSort::create(QRhi *rhi,QRhiTexture *source,unsigned sceneCount,QString *error) {
    d.reset();
    try {
        if(!rhi || !source || !sceneCount)throw std::runtime_error("GPU sorting needs a non-empty scene.");
        if(!rhi->isFeatureSupported(QRhi::Compute) || rhi->resourceLimit(QRhi::MaxThreadsPerThreadGroup)<256 || rhi->resourceLimit(QRhi::MaxThreadGroupX)<256)
            throw std::runtime_error("GPU does not support 256-thread compute sorting.");
        // Float instance attributes encode every index exactly only through 2^24.
        if(sceneCount>16777216u || (sceneCount+255u)/256u>unsigned(rhi->resourceLimit(QRhi::MaxThreadGroupsPerDimension)))
            throw std::runtime_error("Scene exceeds GPU sorting index or dispatch limits.");
        auto p=std::make_unique<Impl>();p->rhi=rhi;p->sceneCount=sceneCount;p->capacity=sceneCount;p->alignment=rhi->ubufAligned(sizeof(Params));
        auto storage=QRhiBuffer::StorageBuffer;
        p->uniforms=p->buffer(QRhiBuffer::Dynamic,QRhiBuffer::UniformBuffer,p->alignment*8);
        p->candidates=p->buffer(QRhiBuffer::Static,storage,sceneCount*4);
        p->output=p->buffer(QRhiBuffer::Static,storage|QRhiBuffer::VertexBuffer,sceneCount*4);
        for(auto &key:p->keys)key=p->buffer(QRhiBuffer::Static,storage,sceneCount*8);
        unsigned groups=(sceneCount+255u)/256u;
        p->histogram=p->buffer(QRhiBuffer::Static,storage,groups*16*4);
        p->prefix=p->buffer(QRhiBuffer::Static,storage,groups*16*4);
        p->sampler.reset(rhi->newSampler(QRhiSampler::Nearest,QRhiSampler::Nearest,QRhiSampler::None,QRhiSampler::ClampToEdge,QRhiSampler::ClampToEdge));
        if(!p->sampler->create())throw std::runtime_error("GPU sorting sampler creation failed.");
        using B=QRhiShaderResourceBinding;constexpr auto stage=B::ComputeStage;
        p->keyBindings=p->bindings({p->uniform(0),B::sampledTexture(1,stage,source,p->sampler.get()),B::bufferLoad(2,stage,p->candidates.get()),B::bufferStore(3,stage,p->keys[0].get())});
        p->outputBindings=p->bindings({p->uniform(0),B::bufferLoad(1,stage,p->keys[0].get()),B::bufferStore(2,stage,p->output.get())});
        for(unsigned pass=0;pass<8;pass++) {
            auto input=p->keys[pass%2].get(),output=p->keys[(pass+1)%2].get();
            p->histogramBindings[pass]=p->bindings({p->uniform(pass),B::bufferLoad(1,stage,input),B::bufferStore(2,stage,p->histogram.get())});
            p->prefixBindings[pass]=p->bindings({p->uniform(pass),B::bufferLoad(1,stage,p->histogram.get()),B::bufferStore(2,stage,p->prefix.get())});
            p->scatterBindings[pass]=p->bindings({p->uniform(pass),B::bufferLoad(1,stage,input),B::bufferLoad(2,stage,p->prefix.get()),B::bufferStore(3,stage,output)});
        }
        std::array<const char *,5> names{"sort_keys.comp","sort_histogram.comp","sort_prefix.comp","sort_scatter.comp","sort_output.comp"};
        std::array<QRhiShaderResourceBindings *,5> layouts{p->keyBindings.get(),p->histogramBindings[0].get(),p->prefixBindings[0].get(),p->scatterBindings[0].get(),p->outputBindings.get()};
        for(unsigned i=0;i<5;i++) {
            p->pipelines[i].reset(rhi->newComputePipeline());
            p->pipelines[i]->setShaderStage({QRhiShaderStage::Compute,loadShader(names[i])});
            p->pipelines[i]->setShaderResourceBindings(layouts[i]);
            if(!p->pipelines[i]->create())throw std::runtime_error("GPU sorting compute pipeline failed.");
        }
        d=std::move(p);return true;
    }catch(const std::exception &e){if(error)*error=QString::fromUtf8(e.what());return false;}
}
bool GpuSort::sort(QRhiCommandBuffer *cb,std::span<const unsigned> candidates,const QMatrix4x4 &view,float time,QString *error) {
    if(!d || candidates.size()>d->capacity){if(error)*error=QStringLiteral("GPU sorting is unavailable or candidate capacity exceeded.");return false;}
    d->count=unsigned(candidates.size());
    if(!d->count)return true;
    unsigned groups=(d->count+Workgroup-1)/Workgroup;
    auto updates=d->rhi->nextResourceUpdateBatch();
    updates->uploadStaticBuffer(d->candidates.get(),0,d->count*4,candidates.data());
    Params params{};std::memcpy(params.view,view.constData(),64);params.config[0]=d->count;params.config[1]=groups;params.config[3]=d->sceneCount;params.frame[0]=time;
    for(unsigned pass=0;pass<8;pass++) {
        params.config[2]=pass*4;
        updates->updateDynamicBuffer(d->uniforms.get(),pass*d->alignment,sizeof(params),&params);
    }
    cb->resourceUpdate(updates);
    d->dispatch(cb,0,d->keyBindings.get(),groups);
    for(unsigned pass=0;pass<8;pass++) {
        d->dispatch(cb,1,d->histogramBindings[pass].get(),groups);
        d->dispatch(cb,2,d->prefixBindings[pass].get(),16);
        d->dispatch(cb,3,d->scatterBindings[pass].get(),groups);
    }
    d->dispatch(cb,4,d->outputBindings.get(),groups);
    return true;
}
QRhiBuffer *GpuSort::outputBuffer() const {return d?d->output.get():nullptr;}
unsigned GpuSort::instanceCount() const {return d?d->count:0;}
void GpuSort::readback(QRhiCommandBuffer *cb,QRhiReadbackResult *result) {
    if(!d || !d->count)return;
    auto updates=d->rhi->nextResourceUpdateBatch();updates->readBackBuffer(d->output.get(),0,d->count*4,result);cb->resourceUpdate(updates);
}
}
