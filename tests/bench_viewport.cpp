#include "viewport.h"
#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>
#include <algorithm>
#include <iostream>

// Real-window benchmark: CPU recording and frame submission intervals are
// deliberately separate from GPU execution time. No synchronous grabs in samples.
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    if (argc < 3) { std::cerr << "bench_viewport asset.ply output.json [frames]\n"; return 2; }
    sl::Document document;
    Viewport viewport;
    viewport.document = &document;
    viewport.resize(960, 540);
    viewport.setFixedColorBufferSize(960, 540);
    viewport.setScene(sl::loadPly(QString::fromLocal8Bit(argv[1])));
    const int sampleCount = argc > 3 ? std::max(10, QString::fromLocal8Bit(argv[3]).toInt()) : 90;
    int frame = -10;
    double cpu = 0;
    int count = 0;
    bool finished = false;
    QJsonArray samples;
    QElapsedTimer wall;
    wall.start();
    QObject::connect(&viewport, &Viewport::error, &app, [&](QString error) {
        std::cerr << error.toStdString() << '\n'; app.exit(1);
    });
    QObject::connect(&viewport, &Viewport::frameStats, &app, [&](int n, double ms) {count = n; cpu = ms;});
    QObject::connect(&viewport, &QRhiWidget::frameSubmitted, &app, [&] {
        if(finished)return;
        double elapsed = wall.nsecsElapsed()/1e6;
        wall.restart();
        if (frame >= 0) {
            QJsonObject sample{{"time",document.time},{"instances",count},{"cpuRecordMs",cpu},{"submissionIntervalMs",elapsed}};
            auto phases=viewport.property("performance").toJsonObject();
            for(auto it=phases.begin();it!=phases.end();++it)sample[it.key()]=it.value();
            samples.append(sample);
        }
        if (++frame >= sampleCount) {
            finished=true;
            QJsonObject report{{"samples",samples},{"sceneCount",int(viewport.scene->splats.size())},
                               {"resolution","960x540"},{"note","Submission intervals include Qt scheduling and GPU backpressure; CPU recording is not GPU execution time."}};
            for(const auto &key:{"cpuRecordMs","submissionIntervalMs","queryMs","sortMs","uploadRecordMs"}) {
                std::vector<double> values;
                for(auto s:samples)if(s.toObject().contains(key))values.push_back(s.toObject()[key].toDouble());
                if(values.empty())continue;
                std::sort(values.begin(),values.end());
                report[QString(key)+"Median"]=values[values.size()/2];
                report[QString(key)+"P95"]=values[size_t((values.size()-1)*.95)];
            }
            QFile file(QString::fromLocal8Bit(argv[2]));
            if(!file.open(QIODevice::WriteOnly)){app.exit(2);return;}
            file.write(QJsonDocument(report).toJson());
            std::cout<<QJsonDocument(report).toJson(QJsonDocument::Compact).toStdString()<<'\n';
            app.exit(0);return;
        }
        QTimer::singleShot(0,&viewport,[&]{document.time=float(std::max(0,frame)) / sampleCount * viewport.scene->duration; viewport.invalidate(true);});
    });
    QTimer::singleShot(60000,&app,[&]{std::cerr<<"benchmark timeout\n";app.exit(3);});
    viewport.show();
    return app.exec();
}
