#include "viewport.h"
#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>
#include <iostream>

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    if(argc<3)return 2;
    sl::Document doc;
    sl::Node n;n.exposure=.4f;n.window.enabled=true;n.window.radius={1,1,1};
    doc.nodes.push_back(n);
    Viewport view;view.document=&doc;view.resize(960,540);view.setFixedColorBufferSize(960,540);
    auto scene=sl::loadPly(QString::fromLocal8Bit(argv[1]));view.setScene(scene);
    n.window.center=view.camera.target;doc.nodes[1]=n;
    QString output=QString::fromLocal8Bit(argv[2]);
    QJsonArray comparisons;
    QImage cpu,reference;
    QTimer timer;timer.setInterval(120);
    int stage=0,frame=0;bool passed=true,previewReceived=false;
    auto compare=[](const QImage &a,const QImage &b){
        if(a.isNull() || a.size()!=b.size())return QJsonObject{{"mean",1e9},{"changedFraction",1.0}};
        double sum=0;int changed=0;
        for(int y=0;y<a.height();++y)for(int x=0;x<a.width();++x){auto p=a.pixelColor(x,y),q=b.pixelColor(x,y);int d=std::abs(p.red()-q.red())+std::abs(p.green()-q.green())+std::abs(p.blue()-q.blue());sum+=d;if(d>8)++changed;}
        return QJsonObject{{"mean",sum/(a.width()*a.height()*3.)},{"changedFraction",double(changed)/(a.width()*a.height())}};
    };
    QObject::connect(&view,&Viewport::error,&app,[&](QString message){std::cerr<<message.toStdString()<<'\n';app.exit(1);});
    QObject::connect(&view,&Viewport::previewReady,&app,[&](QImage image){
        previewReceived=true;auto result=compare(reference,image);result["kind"]="asyncPreview";
        // GPU bilinear sampling and Qt's area downsampling differ at fine detail.
        passed &= result["mean"].toDouble()<8;
        comparisons.append(result);image.save(output+".preview.png");reference.save(output+".reference.png");
    },Qt::QueuedConnection);
    QObject::connect(&timer,&QTimer::timeout,&app,[&]{
        if(stage==0){doc.time=frame*1.5f;view.camera=scene->camera;if(frame%2)view.camera.eye+=QVector3D(.1f,.05f,0);doc.mask=frame==3;doc.bypass=frame==4;view.setSortBackend("cpu");stage=1;}
        else if(stage==1){cpu=view.grabFramebuffer();view.setSortBackend("gpu");stage=2;}
        else if(stage==2){auto result=compare(cpu,view.grabFramebuffer());result["time"]=doc.time;result["kind"]="cpuGpu";comparisons.append(result);
            passed &= result["mean"].toDouble()<.15 && result["changedFraction"].toDouble()<.005;
            passed &= view.property("performance").toJsonObject()["sortBackend"]=="gpu";
            if(++frame<7)stage=0;else {reference=view.grabFramebuffer().scaled(420,240,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);view.requestPreview();stage=3;}}
        else if(stage==3 && previewReceived){
            QJsonObject report{{"passed",passed},{"comparisons",comparisons},{"gpuSortAvailable",view.property("gpuSortAvailable").toBool()},
                               {"gpuSortError",view.property("gpuSortError").toString()}};
            QFile f(output);if(!f.open(QIODevice::WriteOnly)){app.exit(2);return;}f.write(QJsonDocument(report).toJson());
            std::cout<<QJsonDocument(report).toJson(QJsonDocument::Compact).toStdString()<<'\n';app.exit(passed?0:1);
        }
    });
    QTimer::singleShot(60000,&app,[&]{std::cerr<<"verification timeout at stage "<<stage<<", frame "<<frame
        <<", preview error: "<<view.property("previewError").toString().toStdString()<<"\n";app.exit(3);});
    view.show();view.raise();view.activateWindow();timer.start();return app.exec();
}
