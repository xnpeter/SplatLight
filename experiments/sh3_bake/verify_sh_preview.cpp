#include "verify_sh_preview.h"
#include "bake.h"
#include "viewport.h"
#include <QFile>
#include <QTimer>
#include <QQuaternion>
#include <QJsonDocument>
#include <QJsonArray>
#include <cmath>
int verifyShPreview(QApplication &app,const QString &output){
 auto source=std::make_shared<sl::Scene>();source->shDegree=3;
 source->camera.eye={0,0,4};source->camera.target={0,0,0};source->camera.up={0,1,0};
 for(int i=0;i<48;i++){
  sl::Splat a{};a.posTime[0]=(i%8-3.5f)*.32f;a.posTime[1]=(i/8-2.5f)*.32f;
  a.motionSigma[0]=.12f;a.motionSigma[1]=-.07f;a.motionSigma[3]=100;
  a.scaleOpacity[0]=a.scaleOpacity[1]=a.scaleOpacity[2]=.055f;a.scaleOpacity[3]=.85f;a.rotation[0]=1;
  for(int c=0;c<3;c++)a.color[c]=.4f;source->splats.push_back(a);
  std::array<float,48> rest{};rest[(i%3)*16+(i%15)]=(i%2?1:-1)*.9f;
  if(i>=45)for(int k=0;k<48;k++)if(k%16!=15)rest[k]=.08f*std::sin(float(k*11+i));
  source->shRest.push_back(rest);
 }
 Viewport view;sl::Document doc;view.document=&doc;view.setFixedSize(640,360);view.setFixedColorBufferSize(QSize(640,360));view.maxSigma=0;
 QJsonArray results;int index=0,stage=0;bool passed=true;QImage actual;sl::Camera camera;
 auto prepare=[&]{doc={};doc.guides=false;doc.time=float(index%3)*1.7f;
  if(index%2){doc.nodes[0].gamma.master=.3f;doc.nodes[0].exposure=.5f;doc.nodes[0].window.enabled=true;doc.nodes[0].window.radius={.9f,.8f,1.f};}
  sl::Node recovery;recovery.exposure=-1;recovery.offset.master=.4f;doc.nodes.push_back(recovery);
  camera=source->camera;camera.eye=QQuaternion::fromAxisAndAngle(QVector3D(0,1,0),float(index/6-1)*27).rotatedVector(camera.eye);
  view.setScene(source);view.camera=camera;view.setSortBackend("gpu");};
 QTimer timer;timer.setInterval(80);
 QObject::connect(&view,&Viewport::error,&app,[&](QString message){qCritical("%s",qPrintable(message));app.exit(2);});
 QObject::connect(&timer,&QTimer::timeout,&app,[&]{
  if(stage==0){prepare();stage=1;return;}
  if(stage==1){actual=view.grabFramebuffer();auto reference=std::make_shared<sl::Scene>(*source);reference->shDegree=0;reference->shRest.clear();
   for(size_t i=0;i<reference->splats.size();i++){
    auto &a=reference->splats[i];QVector3D p(a.posTime[0],a.posTime[1],a.posTime[2]);p+=QVector3D(a.motionSigma[0],a.motionSigma[1],a.motionSigma[2])*(doc.time-a.posTime[3]);
    sl::experiment::Coefficients coefficients{};for(int c=0;c<3;c++){coefficients[0][c]=(a.color[c]-.5)/sl::ShC0;for(int k=1;k<16;k++)coefficients[k][c]=source->shRest[i][c*16+k-1];}
    auto color=sl::evaluate(sl::experiment::color(coefficients,sl::experiment::basis(p-camera.eye)),p,doc);
    for(int c=0;c<3;c++)a.color[c]=color[c];
   }doc.bypass=true;view.setScene(reference);view.camera=camera;stage=2;return;
  }
  auto expected=view.grabFramebuffer();double maximum=0,sum=0;int count=0;
  if(actual.isNull()||expected.size()!=actual.size()){app.exit(3);return;}
  for(int y=0;y<actual.height();y++)for(int x=0;x<actual.width();x++){
   auto a=actual.pixelColor(x,y),b=expected.pixelColor(x,y);for(double d:{std::abs(a.redF()-b.redF()),std::abs(a.greenF()-b.greenF()),std::abs(a.blueF()-b.blueF())}){maximum=std::max(maximum,d);sum+=d;++count;}
  }
  bool ok=maximum<.002&&sum/count<.00005;passed&=ok;results.append(QJsonObject{{"case",index},{"time",doc.time},{"camera",camera.json()},{"max_channel_error",maximum},{"mean_channel_error",sum/count},{"passed",ok}});
  if(!ok){actual.save(output+QString(".%1.actual.png").arg(index));expected.save(output+QString(".%1.expected.png").arg(index));}
  if(++index==18){QFile f(output);if(!f.open(QIODevice::WriteOnly)){app.exit(4);return;}f.write(QJsonDocument(QJsonObject{{"passed",passed},{"cases",results},{"method","GPU SH3 + nodes versus double-precision CPU SH basis + same CPU nodes baked to SH0; 3 views, moving Gaussians, signed RGB"}}).toJson());app.exit(passed?0:1);return;}stage=0;
 });
 QTimer::singleShot(60000,&app,[&]{app.exit(5);});view.show();timer.start();return app.exec();
}
