// Full-resolution export for rendered validation. One fixed grade node, animated Window.
#include "bake.h"
#include "project.h"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QJsonDocument>
#include <QElapsedTimer>
#include <QtConcurrent>
#include <QtEndian>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <stdexcept>
using namespace sl;
using namespace sl::experiment;
int main(int argc,char **argv){
 QCoreApplication app(argc,argv);
 try {
  if(argc!=4)throw std::runtime_error("Usage: splatlight_full_bake project.splatlight NEW.ply NEW.report.json");
  const QString output=QString::fromLocal8Bit(argv[2]),report=QString::fromLocal8Bit(argv[3]);
  if(QFileInfo::exists(output)||QFileInfo::exists(report))throw std::runtime_error("Outputs must be new files.");
  auto project=ProjectCodec::load(QString::fromLocal8Bit(argv[1]));auto &doc=project.document;
  if(doc.nodes.size()!=1||doc.bypass)throw std::runtime_error("This validation exporter requires one active fixed grade node.");
  auto scene=loadPly(project.assetPath);if(scene->shDegree!=3||scene->rejected)throw std::runtime_error("Valid SH3 source required.");
  auto &node=doc.nodes[0];
  // Conservative world AABB of all Window poses. Radius length encloses all supported shapes.
  QVector3D low(1e30f,1e30f,1e30f),high(-1e30f,-1e30f,-1e30f);bool bounded=node.hasEnabledWindow();
  for(int slot=0;slot<node.windowCount();slot++){
   auto w=node.windowAt(0,slot);if(!w.enabled)continue;if(w.inverted){bounded=false;break;}
   auto include=[&](QVector3D center,QVector3D radius){float r=radius.length()*(1+w.featherOut);for(int c=0;c<3;c++){low[c]=std::min(low[c],center[c]-r);high[c]=std::max(high[c],center[c]+r);}};
   include(w.center,w.radius);const auto &keys=slot?node.extraWindows[slot-1].keys:node.windowKeys;
   for(const auto &key:keys)include(key.center,key.radius);
  }
  QFile input(scene->path);if(!input.open(QIODevice::ReadOnly))throw std::runtime_error("Cannot open source");
  QSaveFile out(output);if(!out.open(QIODevice::WriteOnly))throw std::runtime_error("Cannot open destination");
  auto write=[&](const QByteArray &b){if(out.write(b)!=b.size())throw std::runtime_error("Output write failed");};
  write(input.read(scene->dataOffset));int offsets[16][3];for(int c=0;c<3;c++){offsets[0][c]=scene->properties.indexOf(QString("f_dc_%1").arg(c))*4;for(int k=1;k<16;k++)offsets[k][c]=scene->properties.indexOf(QString("f_rest_%1").arg(c*15+k-1))*4;}
  Fitter fitter(128);std::atomic<quint64> changed=0,candidates=0;QElapsedTimer timer;timer.start();
  QThreadPool pool;pool.setMaxThreadCount(8);
  const size_t total=scene->splats.size(),block=65536;
  for(size_t base=0;base<total;base+=block){
   size_t n=std::min(block,total-base);auto bytes=input.read(qint64(n)*scene->stride);if(bytes.size()!=qint64(n)*scene->stride)throw std::runtime_error("Truncated source");char *raw=bytes.data();
   std::vector<int> workers{0,1,2,3,4,5,6,7};
   QtConcurrent::blockingMap(&pool,workers,[&](int worker){
    for(size_t j=size_t(worker)*n/8;j<size_t(worker+1)*n/8;j++){
     const auto &a=scene->splats[base+j];Trajectory p{{a.posTime[0],a.posTime[1],a.posTime[2]},{a.motionSigma[0],a.motionSigma[1],a.motionSigma[2]},a.posTime[3],a.motionSigma[3],a.scaleOpacity[3],scene->dynamic};
     auto interval=visibleInterval(p,0,scene->duration,.01);if(!interval)continue;
     if(bounded){auto a=p.at(interval->start),b=p.at(interval->end);bool outside=false;for(int c=0;c<3;c++)outside|=std::max(a[c],b[c])<low[c]||std::min(a[c],b[c])>high[c];if(outside)continue;}
     ++candidates;auto states=temporalSamples(doc,p,*interval,64);double mass=0,weighted=0;
     for(const auto &state:states){mass+=state.measure();weighted+=state.measure()*state.nodeWeights[0];}
     if(mass<=0||weighted<=0)continue;
     // For ONE node, temporal averaging commutes with the final mix, even when grade() is nonlinear.
     // c + E[w] * (grade(c)-c). This identity does not extend to general serial node stacks.
     Coefficients source{};char *record=raw+j*scene->stride;
     for(int k=0;k<16;k++)for(int c=0;c<3;c++){quint32 u=qFromLittleEndian<quint32>(record+offsets[k][c]);float v;std::memcpy(&v,&u,4);source[k][c]=v;}
     auto baked=fitter.fit(source,doc,{float(weighted/mass)});
     if(baked!=source){++changed;for(int k=0;k<16;k++)for(int c=0;c<3;c++){float v=float(baked[k][c]);if(!std::isfinite(v))throw std::runtime_error("Nonfinite result");quint32 u;std::memcpy(&u,&v,4);qToLittleEndian(u,record+offsets[k][c]);}}
    }
   });write(bytes);
   if(base%(block*8)==0){std::fprintf(stderr,"%.1f%% · %llu changed · %.1fs\n",100.*(base+n)/total,changed.load(),timer.elapsed()/1000.);std::fflush(stderr);}
  }
  while(!input.atEnd())write(input.read(1024*1024));if(!out.commit())throw std::runtime_error("Commit failed");
  QJsonObject result{{"source",scene->path},{"project",QString::fromLocal8Bit(argv[1])},{"output",output},{"full_asset",true},{"gaussians",double(total)},{"changed",double(changed.load())},{"candidates",double(candidates.load())},{"seconds",timer.elapsed()/1000.},{"fit_directions",128},{"lifetime_subdivisions_min",64},{"alpha_cutoff",.01},{"policy","single-node alpha-squared lifetime fit; signed RGB; float32 SH3"}};
  QSaveFile resultFile(report);auto json=QJsonDocument(result).toJson();if(!resultFile.open(QIODevice::WriteOnly)||resultFile.write(json)!=json.size()||!resultFile.commit())throw std::runtime_error("Report write failed");
  std::printf("%s",json.constData());return 0;
 }catch(const std::exception &e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
