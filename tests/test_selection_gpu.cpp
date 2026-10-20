#include "viewport.h"
#include <QApplication>
#include <QTimer>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <iostream>
#include <cmath>
int main(int argc,char **argv){
    QApplication app(argc,argv);if(app.platformName()=="offscreen"||app.platformName()=="minimal")return 77;Viewport view;sl::Document doc;view.document=&doc;view.resize(640,360);view.setFixedColorBufferSize(640,360);view.maxSigma=0;view.show();
    QString output=argc>1?QString::fromLocal8Bit(argv[1]):QString();if(!output.isEmpty())QDir().mkpath(output);
    auto scene=std::make_shared<sl::Scene>();scene->assetHash="gpu-fixture";scene->dynamic=true;scene->duration=2;scene->camera.eye={0,0,5};scene->camera.up={0,1,0};
    for(int i=0;i<3;i++){sl::Splat g{};g.posTime[0]=(i==2?1.f:-1.f);g.posTime[3]=i==1?2:0;g.motionSigma[3]=i==2?100:.35;g.scaleOpacity[0]=g.scaleOpacity[1]=g.scaleOpacity[2]=.3;g.scaleOpacity[3]=.95;g.rotation[0]=1;g.color[0]=.18;g.color[1]=.3;g.color[2]=.4;scene->splats.push_back(g);}
    auto field=std::make_shared<sl::FeatureField>();field->id="gpu-test";field->count=3;field->dimensions=2;field->features={1,0,1,0,0,1};field->support={1,1,1};scene->features=field;
    auto selection=[&](quint32 id){sl::SmartSelection s;s.id=sl::newIdentity();s.featureId=field->id;s.prompts={{id,true,0}};return s;};
    int caseIndex=0,stage=0,wait=0;bool ready=false;QImage actual;QJsonArray reports;bool passed=true;
    QObject::connect(&view,&Viewport::selectionStatus,&view,[&](QString){ready=true;});
    QObject::connect(&view,&Viewport::error,&view,[&](QString s){std::cerr<<s.toStdString()<<'\n';app.exit(1);});
    QTimer timer;timer.setInterval(100);
    QObject::connect(&timer,&QTimer::timeout,&view,[&]{
        if(stage==0){
            scene->features=field;scene->savedSelections.clear();scene->dynamic=caseIndex!=11;
            doc=sl::Document{};doc.nodes.resize(3);doc.nodes[0].exposure=1;doc.nodes[0].alphaInputs={doc.nodes[1].id,doc.nodes[2].id};doc.nodes[0].alphaOperation=sl::AlphaOperation(caseIndex%5);
            doc.nodes[1].selection=selection(0);doc.nodes[1].maskOnly=true;doc.nodes[1].enabled=false;
            doc.nodes[2].selection=selection(caseIndex<5?2:0);doc.nodes[2].maskOnly=true;
            if(caseIndex==5){doc.nodes[1].selection->threshold=.98;doc.nodes[1].selection->softness=.1;doc.nodes[2].selection->threshold=.99;doc.nodes[2].selection->softness=.1;}
            if(caseIndex==6)doc.nodes[0].alphaInvert=true;
            if(caseIndex==7){doc.nodes[1].window.enabled=true;doc.nodes[1].window.center={100,0,0};}
            if(caseIndex==8){doc.nodes[1].selection->featureId="missing";doc.nodes[0].alphaInvert=true;}
            if(caseIndex==9){doc.time=2;doc.nodes[0].alphaOperation=sl::AlphaOperation::Union;}
            if(caseIndex>=10){doc.time=caseIndex==10?2:0;doc.nodes[0].alphaOperation=sl::AlphaOperation::Union;
                for(auto saved:sl::captureSelections(*scene,doc))scene->savedSelections.push_back(sl::SelectionResult::fromJson(saved.json()));scene->features.reset();}
            doc.guides=false;ready=false;view.setScene(scene);view.invalidate();stage=1;wait=0;return;
        }
        if(stage==1){if(!ready&&++wait<100)return;if(!ready){app.exit(1);return;}if(++wait<3)return;actual=view.grabFramebuffer();if(!output.isEmpty())actual.save(output+QString("/alpha-%1.png").arg(caseIndex));
            auto baked=std::make_shared<sl::Scene>(*scene);std::array<std::vector<float>,16> weights;
            for(size_t n=0;n<doc.nodes.size();n++)if(doc.nodes[n].selection&&doc.nodes[n].selection->featureId==field->id)weights[n]=field->query(*doc.nodes[n].selection);
            for(size_t i=0;i<baked->splats.size();i++){auto &g=baked->splats[i];std::array<float,16>w{};for(size_t n=0;n<doc.nodes.size();n++)if(doc.nodes[n].selection)w[n]=weights[n].empty()?-1:weights[n][i];float dt=doc.time-g.posTime[3];QVector3D p(g.posTime[0]+dt*g.motionSigma[0],g.posTime[1],g.posTime[2]);auto c=sl::evaluateWithSelections({g.color[0],g.color[1],g.color[2]},p,doc,w);for(int k=0;k<3;k++)g.color[k]=c[k];}
            doc.bypass=true;view.setScene(baked);view.invalidate();stage=2;wait=0;return;
        }
        if(++wait<3)return;auto expected=view.grabFramebuffer();int maximum=0,lit=0;for(int y=0;y<actual.height();y++)for(int x=0;x<actual.width();x++){auto a=actual.pixelColor(x,y),b=expected.pixelColor(x,y);maximum=std::max({maximum,std::abs(a.red()-b.red()),std::abs(a.green()-b.green()),std::abs(a.blue()-b.blue())});if(b.red()>30)lit++;}
        bool ok=maximum<=1&&lit>100;passed&=ok;reports.append(QJsonObject{{"case",caseIndex},{"max_pixel_error",maximum},{"lit",lit},{"passed",ok}});
        if(++caseIndex<12){stage=0;return;}if(!output.isEmpty()){QFile f(output+"/gpu-report.json");if(!f.open(QIODevice::WriteOnly)){app.exit(1);return;}f.write(QJsonDocument(QJsonObject{{"passed",passed},{"cases",reports}}).toJson());}std::cout<<QJsonDocument(reports).toJson().constData();app.exit(passed?0:1);
    });timer.start();QTimer::singleShot(60000,&app,[&]{app.exit(2);});return app.exec();
}
