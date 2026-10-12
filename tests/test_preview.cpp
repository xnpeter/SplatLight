#include "../src/preview.h"
#include <rhi/qrhi.h>
#include <rhi/qrhi_platform.h>
#include <QGuiApplication>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool value,const char *message) {if(!value)throw std::runtime_error(message);}
struct Surface {
    std::unique_ptr<QRhiTexture> texture;
    std::unique_ptr<QRhiRenderPassDescriptor> pass;
    std::unique_ptr<QRhiTextureRenderTarget> target;
    Surface(QRhi *rhi,QSize size) {
        texture.reset(rhi->newTexture(QRhiTexture::RGBA16F,size,1,QRhiTexture::RenderTarget));
        require(texture->create(),"Cannot allocate HDR source texture");
        target.reset(rhi->newTextureRenderTarget(QRhiTextureRenderTargetDescription(QRhiColorAttachment(texture.get()))));
        pass.reset(target->newCompatibleRenderPassDescriptor());target->setRenderPassDescriptor(pass.get());
        require(target->create(),"Cannot create HDR source render target");
    }
    void clear(QRhiCommandBuffer *cb,QColor color) {cb->beginPass(target.get(),color,{1,0});cb->endPass();}
};
}
int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
#ifndef Q_OS_MACOS
    std::cout<<"SKIP: Metal preview lifecycle validation requires macOS\n";return 77;
#else
    QRhiMetalInitParams params;
    std::unique_ptr<QRhi> rhi(QRhi::create(QRhi::Metal,&params));
    if(!rhi){std::cout<<"SKIP: Metal device unavailable\n";return 77;}
    try {
        auto source=std::make_unique<Surface>(rhi.get(),QSize(840,480));
        auto preview=std::make_unique<PreviewReadback>(rhi.get());
        QRhiCommandBuffer *cb=nullptr;
        int completed=0,ignored=0;
        QImage image;
        require(rhi->beginOffscreenFrame(&cb)==QRhi::FrameOpSuccess,"Cannot begin normal frame");
        source->clear(cb,QColor::fromRgbF(.25,.5,.75));
        preview->request(cb,source->texture.get(),[&](QImage result){++completed;image=result;});
        require(preview->pending(),"Expected a queued asynchronous readback");
        preview->request(cb,source->texture.get(),[&](QImage){++ignored;});
        require(rhi->endOffscreenFrame()==QRhi::FrameOpSuccess,"Cannot end normal frame");
        rhi->finish();
        require(completed==1 && ignored==0 && !preview->pending(),"Readback completion/backpressure mismatch");
        require(image.size()==QSize(420,240),"Wrong downsampled image size");
        const auto pixel=image.pixelColor(200,100);
        require(std::abs(pixel.red()-64)<=1 && std::abs(pixel.green()-128)<=1 && std::abs(pixel.blue()-191)<=1,"HDR-to-SDR preview pixels differ");
        std::cout<<"PASS HDR preview pixels, asynchronous completion, single pending readback\n";
        // Finish is legal inside a frame outside a pass. Destruction must drain
        // the submitted readback while its callback's Impl is still alive.
        for(int iteration=0;iteration<12;++iteration) {
            int staleCallbacks=0;
            require(rhi->beginOffscreenFrame(&cb)==QRhi::FrameOpSuccess,"Cannot begin teardown frame");
            source->clear(cb,Qt::red);
            preview->request(cb,source->texture.get(),[&](QImage){++staleCallbacks;});
            require(preview->pending(),"Teardown test requires a genuinely pending readback");
            preview.reset();
            require(staleCallbacks==0,"Destroyed preview delivered stale user callback");
            require(rhi->endOffscreenFrame()==QRhi::FrameOpSuccess,"Cannot end drained frame");
            // Simulate viewport resize/source replacement after pending teardown,
            // including possible allocator reuse of the previous texture address.
            source.reset();
            source=std::make_unique<Surface>(rhi.get(),QSize(320+iteration*7,190+iteration*3));
            preview=std::make_unique<PreviewReadback>(rhi.get());
            require(rhi->beginOffscreenFrame(&cb)==QRhi::FrameOpSuccess,"Cannot begin resized frame");
            source->clear(cb,Qt::blue);image={};
            preview->request(cb,source->texture.get(),[&](QImage result){image=result;});
            require(rhi->endOffscreenFrame()==QRhi::FrameOpSuccess,"Cannot end resized frame");
            rhi->finish();
            require(!image.isNull() && image.pixelColor(200,100)==QColor(Qt::blue),"Resized preview retained stale source or resources");
            require(!preview->pending(),"Resized preview remains pending");
        }
        std::cout<<"PASS 12 pending teardown / resize / fresh-preview cycles\n";
        return 0;
    }catch(const std::exception &e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
#endif
}
