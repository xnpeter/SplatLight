#include "scopes.h"
#include <rhi/qrhi.h>
#include <QFile>
#include <QElapsedTimer>
#include <stdexcept>
#include <cstring>
#include <algorithm>
struct ScopeReadback::Impl {
 QRhi *rhi; QRhiTexture *source=nullptr;
 std::unique_ptr<QRhiBuffer> bins,pixels,params;
 std::unique_ptr<QRhiSampler> sampler;
 std::unique_ptr<QRhiShaderResourceBindings> accumulateBindings,plotBindings,clearBindings;
 std::unique_ptr<QRhiComputePipeline> accumulate,plot,clear;
 QRhiReadbackResult result; bool busy=false;
 std::function<void(ScopeFrame)> callback; ScopeFrame frame;QSize plotSize;QElapsedTimer timer;
 explicit Impl(QRhi *r):rhi(r){}
 ~Impl(){callback={};if(busy)rhi->finish();}
 static QShader shader(const char *name){QFile f(QString(":/shaders/")+name+".qsb");if(!f.open(QIODevice::ReadOnly))throw std::runtime_error("Missing scope shader");auto s=QShader::fromSerialized(f.readAll());if(!s.isValid())throw std::runtime_error("Invalid scope shader");return s;}
 void prepare(QRhiTexture *texture,QSize requested){
  if(source==texture&&plotSize==requested&&accumulate)return;
  plotSize=requested;
  if(!rhi->isFeatureSupported(QRhi::Compute))throw std::runtime_error("Scopes require compute support");
  accumulate.reset();plot.reset();clear.reset();clearBindings.reset();accumulateBindings.reset();plotBindings.reset();source=texture;
  auto buffer=[&](QRhiBuffer::Type t,QRhiBuffer::UsageFlags u,int size){std::unique_ptr<QRhiBuffer>b(rhi->newBuffer(t,u,size));if(!b->create())throw std::runtime_error("Scope buffer allocation failed");return b;};
  bins=buffer(QRhiBuffer::Static,QRhiBuffer::StorageBuffer,3673091*4);pixels=buffer(QRhiBuffer::Static,QRhiBuffer::StorageBuffer,(5*plotSize.width()*plotSize.height()+3075)*4);params=buffer(QRhiBuffer::Dynamic,QRhiBuffer::UniformBuffer,16);
  sampler.reset(rhi->newSampler(QRhiSampler::Nearest,QRhiSampler::Nearest,QRhiSampler::None,QRhiSampler::ClampToEdge,QRhiSampler::ClampToEdge));if(!sampler->create())throw std::runtime_error("Scope sampler failed");
  using B=QRhiShaderResourceBinding;constexpr auto stage=B::ComputeStage;
  accumulateBindings.reset(rhi->newShaderResourceBindings());accumulateBindings->setBindings({B::uniformBuffer(0,stage,params.get()),B::sampledTexture(1,stage,source,sampler.get()),B::bufferLoadStore(2,stage,bins.get())});if(!accumulateBindings->create())throw std::runtime_error("Scope bindings failed");
  plotBindings.reset(rhi->newShaderResourceBindings());plotBindings->setBindings({B::bufferLoad(0,stage,bins.get()),B::bufferStore(1,stage,pixels.get()),B::uniformBuffer(2,stage,params.get())});if(!plotBindings->create())throw std::runtime_error("Scope plot bindings failed");
  auto pipeline=[&](const char *name,QRhiShaderResourceBindings *binding){std::unique_ptr<QRhiComputePipeline>p(rhi->newComputePipeline());p->setShaderStage({QRhiShaderStage::Compute,shader(name)});p->setShaderResourceBindings(binding);if(!p->create())throw std::runtime_error("Scope pipeline failed");return p;};
  clearBindings.reset(rhi->newShaderResourceBindings());clearBindings->setBindings({B::bufferStore(0,stage,bins.get())});if(!clearBindings->create())throw std::runtime_error("Scope clear bindings failed");clear=pipeline("scopes_clear.comp",clearBindings.get());
  accumulate=pipeline("scopes_accumulate.comp",accumulateBindings.get());plot=pipeline("scopes_plot.comp",plotBindings.get());
 }
};
ScopeReadback::ScopeReadback(QRhi *r):d(std::make_unique<Impl>(r)){}
ScopeReadback::~ScopeReadback()=default;
bool ScopeReadback::pending()const{return d->busy;}
void ScopeReadback::request(QRhiCommandBuffer *cb,QRhiTexture *texture,quint64 sequence,QSize requested,std::function<void(ScopeFrame)> callback){
 if(d->busy||!texture)return;requested=QSize(std::clamp(requested.width(),256,2048),std::clamp(requested.height(),256,1024));d->prepare(texture,requested);d->callback=std::move(callback);d->frame={};d->frame.sequence=sequence;d->frame.sourceSize=texture->pixelSize();d->timer.start();
 const quint32 dimensions[4]={quint32(texture->pixelSize().width()),quint32(texture->pixelSize().height()),quint32(requested.width()),quint32(requested.height())};
 auto updates=d->rhi->nextResourceUpdateBatch();updates->updateDynamicBuffer(d->params.get(),0,16,dimensions);cb->resourceUpdate(updates);
 cb->beginComputePass();cb->setComputePipeline(d->clear.get());cb->setShaderResources(d->clearBindings.get());cb->dispatch((3673091+255)/256,1,1);cb->endComputePass();
 cb->beginComputePass();cb->setComputePipeline(d->accumulate.get());cb->setShaderResources(d->accumulateBindings.get());cb->dispatch((dimensions[0]+15)/16,(dimensions[1]+15)/16,1);cb->endComputePass();
 cb->beginComputePass();cb->setComputePipeline(d->plot.get());cb->setShaderResources(d->plotBindings.get());cb->dispatch((requested.width()+15)/16,(requested.height()+15)/16,1);cb->endComputePass();
 d->busy=true;auto state=d.get();d->result.completed=[state]{state->busy=false;if(!state->callback)return;auto callback=std::move(state->callback);if(state->result.data.size()!=(5*state->plotSize.width()*state->plotSize.height()+3075)*4){callback({});return;}auto payload=std::make_shared<QByteArray>(std::move(state->result.data));for(int i=0;i<5;i++){auto owner=new std::shared_ptr<QByteArray>(payload);QImage image(reinterpret_cast<const uchar*>(payload->constData())+i*state->plotSize.width()*state->plotSize.height()*4,state->plotSize.width(),state->plotSize.height(),QImage::Format_RGBA8888,[](void *info){delete static_cast<std::shared_ptr<QByteArray>*>(info);},owner);state->frame.plots[i]=std::move(image);}quint32 metadata[3];std::memcpy(metadata,payload->constData()+5*state->plotSize.width()*state->plotSize.height()*4,12);std::memcpy(state->frame.histogram.data(),payload->constData()+5*state->plotSize.width()*state->plotSize.height()*4+12,3072*4);state->frame.negative=metadata[0];state->frame.overrange=metadata[1];state->frame.nonfinite=metadata[2];state->frame.latencyMs=state->timer.nsecsElapsed()/1e6;callback(std::move(state->frame));};
 auto readback=d->rhi->nextResourceUpdateBatch();readback->readBackBuffer(d->pixels.get(),0,(5*d->plotSize.width()*d->plotSize.height()+3075)*4,&d->result);cb->resourceUpdate(readback);
}
