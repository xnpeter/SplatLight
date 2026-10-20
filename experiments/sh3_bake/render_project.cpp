// Capture the same desktop Metal renderer at deterministic times/cameras.
#include "viewport.h"
#include "verify_sh_preview.h"
#include "project.h"
#include <QApplication>
#include <QDir>
#include <QTimer>
#include <QQuaternion>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <cstdio>
int main(int argc,char **argv){
 QApplication app(argc,argv);
 if(argc==3&&QString(argv[1])=="--verify-sh")return verifyShPreview(app,QString::fromLocal8Bit(argv[2]));
 if(argc<4){qCritical("Usage: splatlight_render_project project.splatlight output-dir live|bypass|mask [replacement.ply] [camera-angle-degrees]");return 1;}
 try {
  auto project=sl::ProjectCodec::load(QString::fromLocal8Bit(argv[1]));const QString dir=QString::fromLocal8Bit(argv[2]),mode=argv[3];
  QDir().mkpath(dir);auto scene=sl::loadPly(argc>4&&QString(argv[4])!="-"?QString::fromLocal8Bit(argv[4]):project.assetPath);
  scene->savedSelections=project.selections;
  bool needsFeatures=false;for(auto &n:project.document.nodes)if(n.selection){bool found=false;for(auto &saved:scene->savedSelections)found|=saved.matches(*scene,*n.selection);needsFeatures|=!found;}
  if(needsFeatures&&!project.analysisPath.isEmpty())scene->features=sl::FeatureField::load(project.analysisPath,*scene);
  auto doc=project.document;doc.guides=false;doc.mask=mode=="mask";doc.bypass=mode=="bypass";
  Viewport view;view.setFixedSize(960,540);view.setFixedColorBufferSize(QSize(1920,1080));view.document=&doc;view.setScene(scene);view.camera=project.camera;view.maxSigma=project.maxSigma;view.setSortBackend("gpu");
  if(argc>5){const auto rotation=QQuaternion::fromAxisAndAngle(view.camera.up,QString(argv[5]).toFloat());view.camera.eye=view.camera.target+rotation.rotatedVector(view.camera.eye-view.camera.target);}
  QObject::connect(&view,&Viewport::error,&app,[&](QString s){qCritical("%s",qPrintable(s));app.exit(2);});
  const std::vector<float> times{0,.5f,1,2,3,4,5,6,7,8,9,scene->duration};size_t index=0;bool capture=false;QJsonArray frames;
  QTimer timer;timer.setInterval(300);QObject::connect(&timer,&QTimer::timeout,&app,[&]{
   if(!capture){doc.time=times[index];view.invalidate(true);capture=true;return;}
   auto image=view.grabFramebuffer().convertToFormat(QImage::Format_RGB888);QString filename=QString("frame_%1.png").arg(index,3,10,QChar('0'));
   if(image.isNull()||!image.save(dir+"/"+filename)){qCritical("Capture failed");app.exit(3);return;}
   frames.append(QJsonObject{{"time",double(doc.time)},{"file",filename}});std::fprintf(stderr,"%s t=%.4f\n",qPrintable(filename),doc.time);capture=false;
   if(++index==times.size()){QFile f(dir+"/capture.json");f.open(QIODevice::WriteOnly);f.write(QJsonDocument(QJsonObject{{"asset",scene->path},{"camera",view.camera.json()},{"mode",mode},{"filter_max_sigma",view.maxSigma},{"size",QJsonArray{1920,1080}},{"frames",frames}}).toJson());app.quit();}
  });view.show();timer.start();return app.exec();
 }catch(const std::exception &e){qCritical("%s",e.what());return 1;}
}
