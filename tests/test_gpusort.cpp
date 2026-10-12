#include "../src/gpusort.h"
#include <rhi/qrhi.h>
#include <rhi/qrhi_platform.h>
#include <QGuiApplication>
#include <QElapsedTimer>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <numeric>
#include <vector>

struct Splat { float p[4],m[4],s[4],q[4],c[4]; };
int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
#ifdef Q_OS_MACOS
    QRhiMetalInitParams params;
    std::unique_ptr<QRhi> rhi(QRhi::create(QRhi::Metal,&params,QRhi::EnableTimestamps));
#else
    // This real-device regression currently targets the shipping Mac renderer.
    std::cout<<"SKIP: Metal compute validation requires macOS\n";return 77;
#endif
#ifdef Q_OS_MACOS
    if(!rhi){std::cout<<"SKIP: Metal device unavailable\n";return 77;}
    constexpr unsigned n=1000003;
    std::vector<Splat> scene(n);
    for(unsigned i=0;i<n;i++) {
        auto &a=scene[i];a.p[2]=-float((i*1664525u)%10001u)*.01f-.1f;a.s[3]=.5f;a.m[3]=1.f;
        if(i%17==0)a.p[3]=100.f;
        if(i%19==0)a.p[2]=1.f;
        if(i%23==0)a.s[3]=.005f;
        if(i%31==0)a.m[3]=0.f;
    }
    int height=int((size_t(n)*5+2047)/2048);
    std::unique_ptr<QRhiTexture> texture(rhi->newTexture(QRhiTexture::RGBA32F,QSize(2048,height)));
    if(!texture->create()){std::cerr<<"Texture allocation failed\n";return 1;}
    QRhiCommandBuffer *cb=nullptr;
    rhi->beginOffscreenFrame(&cb);
    QByteArray bytes(2048*height*16,0);std::memcpy(bytes.data(),scene.data(),n*sizeof(Splat));
    auto upload=rhi->nextResourceUpdateBatch();
    upload->uploadTexture(texture.get(),QRhiTextureUploadDescription({QRhiTextureUploadEntry(0,0,QRhiTextureSubresourceUploadDescription(bytes))}));
    cb->resourceUpdate(upload);rhi->endOffscreenFrame();
    sl::GpuSort sorter;QString error;
    if(!sorter.create(rhi.get(),texture.get(),n,&error)){std::cerr<<error.toStdString()<<'\n';return 1;}
    for(unsigned count:{0u,1u,31u,255u,256u,257u,1025u,65539u,n,n/3,257u}) {
        std::vector<unsigned> candidates(count);std::iota(candidates.begin(),candidates.end(),0u);
        if(count==n/3)for(auto &id:candidates)id=id*3+1; // Sparse ordered source IDs, then shrink capacity.
        std::vector<unsigned> expected;
        for(auto id:candidates) {
            auto &a=scene[id];float half=a.s[3]>.01f&&a.m[3]>0?a.m[3]*std::sqrt(2*std::log(a.s[3]/.01f)):0;
            if(half>0 && std::abs(a.p[3])<=half && -a.p[2]>=.05f)expected.push_back(id);
        }
        std::stable_sort(expected.begin(),expected.end(),[&](unsigned a,unsigned b){return scene[a].p[2]<scene[b].p[2];});
        QRhiReadbackResult result;bool completed=false;result.completed=[&]{completed=true;};
        if(rhi->beginOffscreenFrame(&cb)!=QRhi::FrameOpSuccess)return 1;
        QElapsedTimer elapsed;elapsed.start();
        if(!sorter.sort(cb,candidates,QMatrix4x4(),0.f,&error)){std::cerr<<error.toStdString()<<'\n';return 1;}
        if(count)sorter.readback(cb,&result);
        rhi->endOffscreenFrame();rhi->finish();
        double ms=elapsed.nsecsElapsed()/1e6;
        if(!count){if(sorter.instanceCount()!=0)return 1;continue;}
        if(!completed || result.data.size()!=qsizetype(count*4)){std::cerr<<"Readback incomplete\n";return 1;}
        for(unsigned i=0;i<count;i++) {
            float actual;std::memcpy(&actual,result.data.constData()+i*4,4);
            float wanted=i<expected.size()?float(expected[i]):-1.f;
            if(actual!=wanted){std::cerr<<"Mismatch count="<<count<<" at "<<i<<": "<<actual<<" != "<<wanted<<'\n';return 1;}
        }
        std::cout<<"PASS "<<count<<" candidates, "<<expected.size()<<" visible, sort+readback "<<ms<<" ms\n";
    }
    return 0;
#endif
}
