#include "../src/scopes.h"
#include <rhi/qrhi.h>
#include <rhi/qrhi_platform.h>
#include <QGuiApplication>
#include <qfloat16.h>
#include <QElapsedTimer>
#include <iostream>
#include <numeric>
#include <cmath>
#include <cstring>
#include <algorithm>
#include <limits>
#include <vector>
int main(int argc,char **argv){
 QGuiApplication app(argc,argv);
#ifdef Q_OS_MACOS
 QRhiMetalInitParams init;std::unique_ptr<QRhi> rhi(QRhi::create(QRhi::Metal,&init,QRhi::EnableTimestamps));if(!rhi)return 77;
 std::vector<QImage> retained;std::vector<QRgb> retainedPixels;
 for(int fixture=0;fixture<9;fixture++){
 auto size=fixture==0?QSize(1024,512):fixture==3?QSize(3840,2160):fixture==6?QSize(512,288):fixture==7?QSize(1024,293):fixture>=4?QSize(513,293):QSize(1920,1080);
 const QSize output=fixture==3?QSize(2048,1024):fixture==5?QSize(256,256):(fixture==4||fixture==7||fixture==8)?QSize(277,310):QSize(1024,512);
 std::unique_ptr<QRhiTexture> texture(rhi->newTexture(QRhiTexture::RGBA16F,size));if(!texture->create())return 1;
 QByteArray bytes(size.width()*size.height()*8,0);std::array<quint32,3072> expected{};
 for(int y=0;y<size.height();y++)for(int x=0;x<size.width();x++){
  qfloat16 rgba[4]={qfloat16(float(x%1024)/1023),qfloat16(float(y%1024)/1023),qfloat16(.5005f),qfloat16(1.f)};
  if(fixture>=4&&fixture!=7){rgba[0]=qfloat16(.2503f);rgba[1]=qfloat16(.5005f);rgba[2]=qfloat16(.7504f);}
  if(fixture==8){rgba[0]=qfloat16(.01173f);rgba[1]=qfloat16(.12413f);rgba[2]=qfloat16(.2503f);}
  if(fixture==2){rgba[0]=qfloat16(1.f);rgba[1]=qfloat16(0.f);rgba[2]=qfloat16(0.f);}
  if(x==0&&y==0)rgba[0]=qfloat16(-.1f);if(x==1&&y==0)rgba[0]=qfloat16(1.1f);
  if(x==2&&y==0)rgba[1]=qfloat16(std::numeric_limits<float>::quiet_NaN());
  bool valid=std::isfinite(float(rgba[0]))&&std::isfinite(float(rgba[1]))&&std::isfinite(float(rgba[2]));
  for(int c=0;c<3&&valid;c++)expected[c*1024+int(std::round(std::clamp(float(rgba[c]),0.f,1.f)*1023))]++;
  std::memcpy(bytes.data()+(y*size.width()+x)*8,rgba,8);
 }
 QRhiCommandBuffer *cb=nullptr;rhi->beginOffscreenFrame(&cb);auto u=rhi->nextResourceUpdateBatch();u->uploadTexture(texture.get(),QRhiTextureUploadDescription({QRhiTextureUploadEntry(0,0,QRhiTextureSubresourceUploadDescription(bytes))}));cb->resourceUpdate(u);rhi->endOffscreenFrame();
 ScopeReadback scopes(rhi.get());double sum=0;std::vector<double> times;
 for(int iteration=0;iteration<12;iteration++){
  ScopeFrame frame;bool done=false;rhi->beginOffscreenFrame(&cb);QElapsedTimer timer;timer.start();scopes.request(cb,texture.get(),iteration,output,[&](ScopeFrame result){frame=std::move(result);done=true;});
  if(!scopes.pending())return 1;bool duplicate=false;scopes.request(cb,texture.get(),99,output,[&](ScopeFrame){duplicate=true;});rhi->endOffscreenFrame();rhi->finish();double ms=timer.nsecsElapsed()/1e6;
  if(!done||duplicate||scopes.pending()||frame.sequence!=quint64(iteration)||frame.sourceSize!=size||frame.negative!=1||frame.overrange!=1||frame.nonfinite!=1){std::cerr<<"Lifecycle or metadata failed\n";return 1;}
  if(frame.histogram!=expected){for(int i=0;i<3072;i++)if(frame.histogram[i]!=expected[i])std::cerr<<"hist "<<i<<" got "<<frame.histogram[i]<<" expected "<<expected[i]<<'\n';return 1;}
  for(auto &image:frame.plots)if(image.size()!=output)return 1;
  if(fixture==2){
   auto nearby=[](const QImage &image,int x,int y){for(int yy=std::max(0,y-3);yy<=std::min(image.height()-1,y+3);yy++)for(int xx=std::max(0,x-3);xx<=std::min(image.width()-1,x+3);xx++)if(qGreen(image.pixel(xx,yy))>0)return true;return false;};
   int vx=int(std::round((-.2126/1.8556+.5)*511))*output.width()/512;
   int cx=int(std::round(.64/.8*511))*output.width()/512,cy=output.height()-1-int(std::round(.33/.9*511))*output.height()/512;
   if(!nearby(frame.plots[2],vx,0)||!nearby(frame.plots[4],cx,cy)){std::cerr<<"Red Cb/Cr or CIE target failed\n";return 1;}
  }
  if(fixture>=4){
   auto channel=[](QRgb rgb,int c){return c==0?qRed(rgb):c==1?qGreen(rgb):qBlue(rgb);};
   auto visible=[&](const QImage &image,int c,int first,int last){for(int x=first;x<last;x++){bool found=false;for(int y=0;y<image.height();y++)if(channel(image.pixel(x,y),c)>0){found=true;break;}if(!found){std::cerr<<"Dropped trace fixture="<<fixture<<" channel="<<c<<" column="<<x<<'\n';return false;}}return true;};
   for(int c=0;c<3;c++){
    if(!visible(frame.plots[0],c,0,output.width()))return 1;
    if(!visible(frame.plots[1],c,c*output.width()/3,(c+1)*output.width()/3))return 1;
    bool histogramSeen=false;for(int x=0;x<output.width();x++)histogramSeen|=channel(frame.plots[3].pixel(x,output.height()-1),c)>0;
    if(!histogramSeen){std::cerr<<"Histogram channel dropped\n";return 1;}
   }
   if(fixture==7&&!visible(frame.plots[3],0,0,output.width()))return 1;
   if(fixture!=7){
    float r=float(qfloat16(fixture==8?.01173f:.2503f)),g=float(qfloat16(fixture==8?.12413f:.5005f)),b=float(qfloat16(fixture==8?.2503f:.7504f));
    float luma=.2126f*r+.7152f*g+.0722f*b;
    float X=.4123908f*r+.3575843f*g+.1804808f*b,Y=.212639f*r+.7151687f*g+.0721923f*b,Z=.0193308f*r+.1191948f*g+.9505322f*b;
    auto bin=[](float value){return std::clamp(int(std::round(value*511.f)),0,511);};
    auto location=[&](int bx,int by){return QPoint(std::max(0,int(std::ceil(double(bx+1)*output.width()/512))-1),output.height()-std::max(0,int(std::ceil(double(by+1)*output.height()/512))-1)-1);};
    auto brightNear=[](const QImage &image,QPoint p){for(int y=std::max(0,p.y()-1);y<=std::min(image.height()-1,p.y()+1);y++)for(int x=std::max(0,p.x()-1);x<=std::min(image.width()-1,p.x()+1);x++)if(qGreen(image.pixel(x,y))>=250)return true;return false;};
    if(!brightNear(frame.plots[2],location(bin((b-luma)/1.8556f+.5f),bin((r-luma)/1.5748f+.5f)))||!brightNear(frame.plots[4],location(bin(X/(X+Y+Z)/.8f),bin(Y/(X+Y+Z)/.9f)))){std::cerr<<"Dominant nonaligned density location missing\n";return 1;}
   }
   // Density scopes must preserve occupied cells when reducing their 512-grid
   // to awkward or small widget dimensions. Check the actual rendered colors.
   for(int type:{2,4}){bool seen=false;for(int y=0;y<output.height();y++)for(int x=0;x<output.width();x++)seen|=qGreen(frame.plots[type].pixel(x,y))>0;if(!seen){std::cerr<<"Density scope dropped all occupied bins\n";return 1;}}
  }
  if(iteration==0){retained.push_back(frame.plots[0]);retainedPixels.push_back(frame.plots[0].pixel(20,20));}
  for(size_t i=0;i<retained.size();i++)if(retained[i].pixel(20,20)!=retainedPixels[i])return 1;
  if(iteration>1){sum+=ms;times.push_back(ms);}
 }
 std::sort(times.begin(),times.end());std::cout<<"PASS "<<(fixture==2?"flat red":fixture>=4&&fixture!=7?"nonaligned constant":"precision ramp")<<" full RGBA16F "<<size.width()<<'x'<<size.height()<<"; 1024 bins exact including sub8bit value, single-inflight, five "<<output.width()<<"x"<<output.height()<<" plots; scopecompute+readback mean "<<sum/10<<" ms p95 "<<times.back()<<" ms\n";
 }
 for(size_t i=0;i<retained.size();i++)if(retained[i].pixel(20,20)!=retainedPixels[i])return 1;
 return 0;
#else
 return 77;
#endif
}
