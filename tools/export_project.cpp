// Command-line entry to the same exporter used by the desktop application.
#include "project.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QSaveFile>
#include <QJsonDocument>
#include <QElapsedTimer>
#include <cstdio>
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        if(argc!=4)throw std::runtime_error("Usage: splatlight_export PROJECT.splatlight NEW.ply NEW.report.json");
        const QString output=QString::fromLocal8Bit(argv[2]),reportPath=QString::fromLocal8Bit(argv[3]);
        if(QFileInfo::exists(output)||QFileInfo::exists(reportPath)||QFileInfo(output).absoluteFilePath()==QFileInfo(reportPath).absoluteFilePath())
            throw std::runtime_error("Output and report must be distinct new paths.");
        auto project=sl::ProjectCodec::load(QString::fromLocal8Bit(argv[1]));
        auto scene=sl::loadPly(project.assetPath);QElapsedTimer timer;timer.start();int last=-1;
        auto report=sl::exportPly(*scene,project.document,output,[&](float p){int percent=int(p*100);if(percent!=last){last=percent;std::fprintf(stderr,"%d%% %.1fs\n",percent,timer.elapsed()/1000.);}});
        auto json=report.json();json["seconds"]=timer.elapsed()/1000.;json["source"]=project.assetPath;json["output"]=output;
        QSaveFile f(reportPath);auto bytes=QJsonDocument(json).toJson();
        if(!f.open(QIODevice::WriteOnly)||f.write(bytes)!=bytes.size()||!f.commit())throw std::runtime_error("PLY exported, report write failed.");
        std::printf("%s",bytes.constData());return 0;
    }catch(const std::exception &e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
