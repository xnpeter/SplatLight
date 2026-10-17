#include "bake.h"
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <set>
#include <stdexcept>

using namespace sl;
using namespace sl::experiment;
namespace {
[[noreturn]] void fail(const QString &s) {throw std::runtime_error(s.toStdString());}
struct Ply {
    QFile file;
    QByteArray header;
    QStringList fields;
    qint64 count=0, offset=0;
    int stride=0;
    std::array<std::array<int,3>,16> sh{};
    explicit Ply(const QString &path):file(path) {
        if(!file.open(QIODevice::ReadOnly))fail(file.errorString());
        bool ended=false, little=false, vertex=false;
        if(file.readLine()!="ply\n")fail("Expected PLY magic and LF header.");
        header="ply\n";
        while(!file.atEnd() && header.size()<1024*1024) {
            auto line=file.readLine();header+=line;
            auto p=line.simplified().split(' ');
            if(p[0]=="end_header"){ended=true;break;}
            if(p[0]=="format")little=p.value(1)=="binary_little_endian" && p.value(2)=="1.0";
            if(p[0]=="element") {
                if(p.value(1)!="vertex" || vertex)fail("Only one vertex element is supported.");
                vertex=true;count=p.value(2).toLongLong();
            }
            if(p[0]=="property") {
                if(!vertex || p.size()!=3 || (p[1]!="float" && p[1]!="float32"))fail("Only scalar float32 vertex properties supported.");
                const QString name=QString::fromLatin1(p[2]);
                if(fields.contains(name))fail("Duplicate property.");
                fields.push_back(name);
            }
        }
        offset=file.pos();stride=fields.size()*4;
        if(!ended || !little || count<=0 || stride==0 || count>(file.size()-offset)/stride)fail("Invalid/truncated binary float32 PLY.");
        if(fields.filter("f_rest_").size()!=45)fail("This experiment requires complete SH3 (45 f_rest fields).");
        for(int ch=0;ch<3;ch++) {
            sh[0][ch]=required(QString("f_dc_%1").arg(ch));
            for(int k=1;k<16;k++)sh[k][ch]=required(QString("f_rest_%1").arg(ch*15+k-1));
        }
        for(const char *name:{"x","y","z","opacity"})required(name);
        if(fields.contains("t"))for(const char *name:{"t_scale","motion_0","motion_1","motion_2"})required(name);
    }
    int required(const QString &name) const {
        const int i=fields.indexOf(name);if(i<0)fail("Missing property: "+name);return i;
    }
    float value(const QByteArray &record,int field) const {
        const quint32 v=qFromLittleEndian<quint32>(record.constData()+field*4);
        float result;std::memcpy(&result,&v,4);
        if(!std::isfinite(result))fail("Non-finite SH/trajectory value.");
        return result;
    }
    float value(const QByteArray &record,const QString &field) const {return value(record,required(field));}
    QByteArray read(qint64 i) {
        const auto position=offset+i*stride;
        if(file.pos()!=position && !file.seek(position))fail(file.errorString());
        auto r=file.read(stride);if(r.size()!=stride)fail("Interrupted PLY read.");return r;
    }
    Coefficients coefficients(const QByteArray &r) const {
        Coefficients a{};
        for(int k=0;k<16;k++)for(int ch=0;ch<3;ch++)a[k][ch]=value(r,sh[k][ch]);
        return a;
    }
    Trajectory trajectory(const QByteArray &r) const {
        Trajectory p;p.position={value(r,"x"),value(r,"y"),value(r,"z")};
        p.opacity=1/(1+std::exp(-double(value(r,"opacity"))));p.dynamic=fields.contains("t");
        if(p.dynamic) {
            p.centerTime=value(r,"t");p.sigma=std::exp(value(r,"t_scale"));
            p.velocity={value(r,"motion_0"),value(r,"motion_1"),value(r,"motion_2")};
            if(!std::isfinite(p.sigma) || p.sigma<=0)fail("Invalid temporal sigma.");
        }
        return p;
    }
    void patch(QByteArray &r,const Coefficients &a) const {
        for(int k=0;k<16;k++)for(int ch=0;ch<3;ch++) {
            const float f=float(a[k][ch]);if(!std::isfinite(f))fail("Non-finite baked coefficient.");
            quint32 v;std::memcpy(&v,&f,4);qToLittleEndian(v,r.data()+sh[k][ch]*4);
        }
    }
    QByteArray outputHeader(qint64 selected) const {
        if(selected==count)return header;
        QByteArray out;
        for(auto line:header.split('\n')) {
            // Subsampling invalidates the optimized temporal ordering metadata.
            if(line.startsWith("comment layout") || line.startsWith("comment optimized_from"))continue;
            if(line.startsWith("element vertex "))line="element vertex "+QByteArray::number(selected);
            if(!line.isEmpty())out+=line+'\n';
        }
        return out;
    }
};
void saveJson(const QString &path,const QJsonObject &o) {
    QSaveFile f(path);auto data=QJsonDocument(o).toJson();
    if(!f.open(QIODevice::WriteOnly) || f.write(data)!=data.size() || !f.commit())fail(f.errorString());
}
QJsonObject errorJson(const Error &e) {
    return {{"rmse",e.rmse()},{"max_abs",e.maximum},{"channel_samples",double(e.channels)}};
}
double number(const QCommandLineParser &p,const char *key,double lo,double hi) {
    bool ok=false;const double n=p.value(key).toDouble(&ok);
    if(!ok || !std::isfinite(n) || n<lo || n>hi)fail(QString("Invalid --%1").arg(key));return n;
}
int integer(const QCommandLineParser &p,const char *key,int lo,int hi) {
    double n=number(p,key,lo,hi);if(std::floor(n)!=n)fail(QString("Expected integer --%1").arg(key));return int(n);
}
QVector3D nonnegative(QVector3D c,bool enabled) {
    if(enabled)for(int ch=0;ch<3;ch++)c[ch]=std::max(0.f,c[ch]);return c;
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);QCommandLineParser cli;
    cli.setApplicationDescription("Experimental SH3 coefficient bake/audit. Does not enable desktop SH3 support.");
    cli.addHelpOption();
    for(const auto &option:std::vector<QCommandLineOption>{
        {{"i","input"},"Source SH3 float32 PLY.","path"},
        {{"o","output"},"Optional new PLY; source/other existing files are never overwritten.","path"},
        {"report","Required new JSON report path.","path"},
        {"recipe","Experimental recipe (format splatlight-sh3-experiment, version 1).","path"},
        {"save-recipe","Save a reusable experimental recipe with complete Window keys.","path"},
        {"sample","Seeded record sample; 0 processes every Gaussian.","count","2048"},
        {"seed","Record sample seed.","integer","20261017"},
        {"directions","Fit directions per Gaussian.","count","128"},
        {"validation","Independent held-out directions per Gaussian.","count","257"},
        {"time-samples","Uniform temporal audit samples (also includes keys and Gaussian peak).","count","61"},
        {"start","Clip start in seconds.","seconds","0"},
        {"end","Clip end in seconds; required unless stored in the recipe.","seconds"},
        {"exposure","One-node exposure; cannot be combined with a recipe.","value","0"},
        {"gamma","SplatLight Gamma master; cannot be combined with a recipe.","value","0"},
        {"shadows","SplatLight shadows; cannot be combined with a recipe.","value","0"},
        {"window-policy","strict: sufficient invariance certificate; freeze-peak: explicit temporal approximation.","policy","strict"},
        {"track","Run the existing translation tracker on sampled geometry and the selected recipe Window before baking."},
        {"track-fps","Tracker sampling frequency.","fps","30"},
        {"nonnegative","Clamp RGB below zero before grading and after reconstruction; differs from desktop signed RGB."}
    })cli.addOption(option);
    cli.process(app);
    try {
        if(!cli.isSet("input")||!cli.isSet("report"))fail("--input and --report are required.");
        const int sample=integer(cli,"sample",0,100000000), seed=integer(cli,"seed",0,2147483647);
        const int fitCount=integer(cli,"directions",16,8192), validationCount=integer(cli,"validation",16,8192);
        const int timeCount=integer(cli,"time-samples",2,10001);
        float start=number(cli,"start",0,100000),end=cli.isSet("end")?number(cli,"end",0,100000):0;
        QString policy=cli.value("window-policy");
        bool clamp=cli.isSet("nonnegative");
        // All output paths must be distinct and new, including symlinks.
        std::set<QString> paths;
        for(const char *key:{"output","report","save-recipe"})if(cli.isSet(key)) {
            QFileInfo info(cli.value(key));
            const QString path=info.absoluteFilePath();
            if(info.exists()||info.isSymLink()||!paths.insert(path).second)fail("Output paths must be distinct new files: "+path);
        }
        Document doc;
        if(cli.isSet("recipe")) {
            for(const char *key:{"exposure","gamma","shadows"})if(cli.isSet(key))fail("Recipe cannot be combined with grade flags.");
            QFile f(cli.value("recipe"));if(!f.open(QIODevice::ReadOnly))fail(f.errorString());
            QJsonParseError err;const auto parsed=QJsonDocument::fromJson(f.readAll(),&err);
            const auto o=parsed.object();
            if(err.error!=QJsonParseError::NoError || o["format"]!="splatlight-sh3-experiment" || o["version"]!=1 || !o["document"].isObject() || !o["document"].toObject()["nodes"].isArray())fail("Invalid experimental recipe.");
            doc=Document::fromJson(o["document"].toObject());
            if(!cli.isSet("start") && o["start"].isDouble())start=o["start"].toDouble();
            if(!cli.isSet("end") && o["end"].isDouble())end=o["end"].toDouble();
            if(!cli.isSet("window-policy") && o["windowPolicy"].isString())policy=o["windowPolicy"].toString();
            if(o.contains("colorPolicy")) {
                if(o["colorPolicy"]=="nonnegative-before-grade-and-after-reconstruction")clamp=true;
                else if(o["colorPolicy"]!="signed-source-rgb")fail("Unknown recipe color policy.");
            }
        } else {
            doc.nodes[0].exposure=number(cli,"exposure",-8,8);
            doc.nodes[0].gamma.master=number(cli,"gamma",-4,4);
            doc.nodes[0].shadows=number(cli,"shadows",-100,100);
        }
        if(!std::isfinite(start)||!std::isfinite(end)||start<0||end>100000||end<=start)
            fail("Provide valid --start/--end or a saved recipe interval.");
        if(policy!="strict" && policy!="freeze-peak")fail("Unknown Window policy.");
        Ply ply(cli.value("input"));const qint64 selected=sample?std::min(qint64(sample),ply.count):ply.count;
        std::vector<qint64> indices;
        if(selected<ply.count) {
            // Random sampling avoids bias from time/Morton-sorted PLY records.
            std::mt19937 rng(seed);std::uniform_int_distribution<qint64> pick(0,ply.count-1);
            std::set<qint64> unique;while(qint64(unique.size())<selected)unique.insert(pick(rng));
            indices.assign(unique.begin(),unique.end());
        }
        QJsonObject tracking;
        if(cli.isSet("track")) {
            Scene geometry;geometry.dynamic=ply.fields.contains("t");geometry.duration=end;
            geometry.fps=number(cli,"track-fps",1,120);
            for(qint64 row=0;row<selected;row++) {
                const auto record=ply.read(indices.empty()?row:indices[size_t(row)]);
                const auto p=ply.trajectory(record);Splat s{};
                for(int k=0;k<3;k++){s.posTime[k]=p.position[k];s.motionSigma[k]=p.velocity[k];}
                s.posTime[3]=p.centerTime;s.motionSigma[3]=p.sigma;s.scaleOpacity[3]=p.opacity;
                geometry.splats.push_back(s);
            }
            QElapsedTimer clock;clock.start();
            auto &node=doc.nodes[size_t(doc.selected)];
            const auto tracked=trackWindow(geometry,node,start,end,geometry.fps);
            if(!tracked.completed)fail("Tracking did not complete on the sampled geometry: "+tracked.message);
            node.activeWindowKeys()=tracked.keys;
            tracking={{"completed",true},{"keys",int(tracked.keys.size())},{"seconds",clock.elapsed()/1000.},
                {"geometry_records",double(selected)},{"fps",geometry.fps},{"message",tracked.message},
                {"limitation","Translation-only tracking on the selected geometry subset; not full-asset/object-ground-truth validation."}};
        }
        Fitter fitter(fitCount);const auto heldout=directions(validationCount,.81723);
        std::vector<float> times;
        for(int i=0;i<timeCount;i++)times.push_back(start+(end-start)*i/(timeCount-1));
        for(const auto &n:doc.nodes)for(int slot=0;slot<n.windowCount();slot++) {
            const auto &keys=slot?n.extraWindows[slot-1].keys:n.windowKeys;
            for(const auto &k:keys)if(k.time>=start && k.time<=end)times.push_back(k.time);
        }
        std::sort(times.begin(),times.end());times.erase(std::unique(times.begin(),times.end()),times.end());
        QSaveFile output(cli.value("output"));
        auto write=[&](const QByteArray &data){if(output.write(data)!=data.size())fail(output.errorString());};
        if(cli.isSet("output")) {
            if(!output.open(QIODevice::WriteOnly))fail(output.errorString());
            write(ply.outputHeader(selected));
        }
        Error angular,temporal,combined,viewer,selectedAngular;
        qint64 certified=0, visibleAudited=0, sourceNegative=0,selectedFrozen=0,observedVariable=0;
        double maxWeightRange=0;std::vector<double> perRecord;
        QElapsedTimer timer;timer.start();
        bool hasWindows=false;
        for(const auto &n:doc.nodes)hasWindows|=!doc.bypass && n.enabled && n.mix>0 && n.hasEnabledWindow();
        for(qint64 row=0;row<selected;row++) {
            const qint64 index=indices.empty()?row:indices[size_t(row)];
            auto record=ply.read(index);auto a=ply.coefficients(record);const auto p=ply.trajectory(record);
            const float peak=p.dynamic?std::clamp(p.centerTime,start,end):start;
            const auto frozen=weights(doc,p,peak);
            const bool selectedHere=std::any_of(frozen.begin(),frozen.end(),[](float w){return w>0;});
            selectedFrozen+=selectedHere;
            const bool invariant=constantWindowWeights(doc,p,start,end);certified+=invariant;
            auto baked=fitter.fit(a,doc,frozen,clamp);Error local;
            for(const auto &y:heldout) {
                auto raw=color(a,y);for(int ch=0;ch<3;ch++)sourceNegative+=raw[ch]<0;
                auto target=nonnegative(apply(nonnegative(raw,clamp),doc,frozen),clamp);
                auto got=color(baked,y,clamp);angular.add(got,target);local.add(got,target);
                if(selectedHere)selectedAngular.add(got,target);
                // Standard-viewer comparison is separate even in signed-RGB mode.
                viewer.add(color(baked,y,true),nonnegative(apply(nonnegative(raw,true),doc,frozen),true));
            }
            perRecord.push_back(local.rmse());
            if(hasWindows) {
                auto auditTimes=times;auditTimes.push_back(peak);
                if(p.dynamic)for(int k=-6;k<=6;k++)auditTimes.push_back(std::clamp(p.centerTime+p.sigma*k*.5f,start,end));
                std::vector<float> minimum(frozen.size(),1),maximum(frozen.size(),0);
                bool visible=false;
                for(float t:auditTimes)if(p.alpha(t)>=.01) {
                    visible=true;const auto actualWeights=weights(doc,p,t);
                    for(size_t n=0;n<frozen.size();n++){minimum[n]=std::min(minimum[n],actualWeights[n]);maximum[n]=std::max(maximum[n],actualWeights[n]);}
                    // Temporal diagnostics use 16 independent directions; angular
                    // validation above uses the full requested held-out set.
                    for(int k=0;k<16;k++) {
                        const auto &y=heldout[size_t(k)*heldout.size()/16];
                        const auto c=color(a,y,clamp);
                        const auto exact=nonnegative(apply(c,doc,actualWeights),clamp);
                        temporal.add(nonnegative(apply(c,doc,frozen),clamp),exact);
                        combined.add(color(baked,y,clamp),exact);
                    }
                }
                if(visible) {
                    visibleAudited++;
                    double range=0;
                    for(size_t n=0;n<frozen.size();n++)range=std::max(range,double(maximum[n]-minimum[n]));
                    maxWeightRange=std::max(maxWeightRange,range);observedVariable+=range>1e-4;
                }
            }
            if(cli.isSet("output")){ply.patch(record,baked);write(record);}
            if((row+1)%10000==0)std::fprintf(stderr,"Processed %lld / %lld\n",(long long)(row+1),(long long)selected);
        }
        const bool allowed=policy=="freeze-peak" || certified==selected;
        if(cli.isSet("output") && allowed) {
            // A full bake preserves every non-SH byte, header and opaque trailer.
            if(selected==ply.count) {
                if(!ply.file.seek(ply.offset+ply.count*ply.stride))fail(ply.file.errorString());
                while(!ply.file.atEnd()) {const auto data=ply.file.read(1024*1024);if(data.isEmpty() && ply.file.error()!=QFileDevice::NoError)fail(ply.file.errorString());write(data);}
            }
            if(!output.commit())fail(output.errorString());
        } else if(cli.isSet("output"))output.cancelWriting();
        std::sort(perRecord.begin(),perRecord.end());
        QJsonObject report{{"experiment","sh3-bake-v1"},{"source",QFileInfo(cli.value("input")).absoluteFilePath()},
            {"source_gaussians",double(ply.count)},{"processed_gaussians",double(selected)},
            {"sample_seed",seed},{"full_asset",selected==ply.count},{"fit_directions",fitCount},{"heldout_directions",validationCount},
            {"tracking",tracking},
            {"color_policy",clamp?"nonnegative-before-grade-and-after-reconstruction":"signed-source-rgb"},
            {"window_policy",policy},{"interval",QJsonArray{start,end}},{"certified_constant_weights",double(certified)},
            {"uncertified_weights",double(selected-certified)},{"certificate_weight_tolerance",1e-6},
            {"export_allowed_by_window_policy",allowed},{"output_written",cli.isSet("output")&&allowed},
            {"angular_error",errorJson(angular)},{"standard_viewer_error",errorJson(viewer)},
            {"frozen_selected_records",double(selectedFrozen)},{"frozen_selected_angular_error",errorJson(selectedAngular)},
            {"sampled_variable_weight_records",double(observedVariable)},{"sampled_variation_threshold",1e-4},
            {"temporal_freeze_error",errorJson(temporal)},{"combined_temporal_angular_error",errorJson(combined)},
            {"temporal_visible_records",double(visibleAudited)},{"temporal_alpha_threshold",.01},
            {"max_sampled_node_weight_range",maxWeightRange},{"source_negative_channel_samples",double(sourceNegative)},
            {"per_gaussian_rmse_p50",perRecord[perRecord.size()/2]},
            {"per_gaussian_rmse_p95",perRecord[size_t((perRecord.size()-1)*.95)]},
            {"elapsed_seconds",timer.elapsed()/1000.},
            {"limitations",QJsonArray{"Sampled coefficient RGB errors, not rendered-image errors or a global guarantee.",
                "No angular quality gate: inspect report before using exported approximation.",
                "Freeze-peak bakes each Gaussian's own peak-time weight; it changes temporal selection semantics.",
                "Strict Window certificate is sufficient/conservative over entire interval, including invisible tails.",
                "Export retains the entire source timeline; temporal certification only covers the requested interval.",
                "Temporal validation samples alpha >= 0.01 only; cannot prove between-sample behavior.",
                "Sample PLY is a sparse diagnostic subset, not a full-scene preview.",
                "No desktop SH3 viewer integration; no automatic .4dv.json sidecar copying."}}};
        saveJson(cli.value("report"),report);
        if(cli.isSet("save-recipe"))saveJson(cli.value("save-recipe"),{
            {"format","splatlight-sh3-experiment"},{"version",1},{"asset",QFileInfo(cli.value("input")).absoluteFilePath()},
            {"document",doc.json()},{"start",start},{"end",end},{"colorPolicy",report["color_policy"]},
            {"windowPolicy",policy},
            {"note","Research recipe, not a desktop .splatlight project. CLI source required; explicit range/policy flags override saved values."}});
        std::printf("%s\n",QJsonDocument(report).toJson(QJsonDocument::Compact).constData());
        return allowed?0:2;
    } catch(const std::exception &e) {std::fprintf(stderr,"%s\n",e.what());return 1;}
}
