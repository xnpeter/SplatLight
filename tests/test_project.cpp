#include "../src/project.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

namespace {
int checks=0;
void check(bool value,const char *message) { ++checks;if(!value)throw std::runtime_error(message); }
template<class F> void rejected(F function,const char *message) {
    bool failed=false;try{function();}catch(const std::exception &){failed=true;}check(failed,message);
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir temporary;check(temporary.isValid(),"temporary directory");
        const QString path=temporary.path()+"/grade.splatlight";
        QFile legacy(QStringLiteral(PROJECT_FIXTURE_DIR)+"/project-v1-legacy.splatlight");
        check(legacy.open(QIODevice::ReadOnly),"legacy fixture");
        const auto bytes=legacy.readAll();
        auto project=sl::ProjectCodec::decode(bytes,path);
        const auto root=QJsonDocument::fromJson(bytes).object();
        const auto oldDocument=sl::Document::fromJson(root["document"].toObject());
        check(project.document.json()==oldDocument.json(),"legacy document matches previous decoder");
        check(project.document.nodes.size()==2&&project.document.selected==1,"legacy selection");
        check(project.document.nodes[1].window.shape==sl::WindowShape::Ellipsoid,"legacy shape");
        check(project.document.nodes[1].window.featherOut==0,"legacy outward softness");
        for(const auto color:{QVector3D(.1f,.3f,.8f),QVector3D(-.2f,.5f,2.f)})
            for(const auto point:{QVector3D(0,0,0),project.document.nodes[1].window.center})
                check(sl::evaluate(color,point,project.document)==sl::evaluate(color,point,oldDocument),"legacy color output");
        auto noTag=root;noTag.remove("colorModel");
        check(sl::ProjectCodec::decode(QJsonDocument(noTag).toJson(),path).document.json()==oldDocument.json(),"missing color tag is legacy");
        const auto moved=sl::ProjectCodec::decode(bytes,temporary.path()+"/relocated/grade.splatlight");
        check(moved.assetPath==QDir::cleanPath(QDir(temporary.path()+"/relocated").absoluteFilePath(root["asset"].toString())),"resolve relative to project file");
        check(project.maxSigma==.06f,"legacy project defaults to web-compatible 6 percent screen limit");
        project.maxSigma=.025f;
        project.assetPath=temporary.path()+"/素材 asset.ply";
        auto &node=project.document.nodes[1];sl::WindowSlot slot;slot.window.shape=sl::WindowShape::Box;
        slot.window.enabled=true;slot.window.featherOut=.4f;node.extraWindows.push_back(slot);node.selectedWindow=1;
        node.activeWindow().center={1,2,3};node.setWindowKey(0);node.activeWindow().center={3,2,1};node.setWindowKey(2);
        sl::ProjectCodec::save(path,project);
        const auto restored=sl::ProjectCodec::load(path);
        check(restored.document.json()==project.document.json(),"multi-window and animation roundtrip");
        check(restored.maxSigma==project.maxSigma,"screen limit roundtrip");
        check(restored.camera.json()==project.camera.json(),"camera roundtrip");
        check(restored.assetPath==project.assetPath,"unicode asset roundtrip");
        const auto encoded=QJsonDocument::fromJson(sl::ProjectCodec::encode(project,path)).object();
        check(encoded["asset"].toString()=="素材 asset.ply","save relative asset");
        check(encoded["version"].toInt()==5&&encoded["colorModel"]=="training-rgb-sh","migrate file version without changing source color interpretation");
        // Future/invalid semantics must fail rather than be reinterpreted as a legacy grade.
        for(const auto value:{QJsonValue("linear-rec709"),QJsonValue(""),QJsonValue(QJsonValue::Null)}) {
            auto invalid=root;invalid["colorModel"]=value;
            rejected([&]{sl::ProjectCodec::decode(QJsonDocument(invalid).toJson(),path);},"unknown color model rejected");
        }
        for(const auto value:{QJsonValue(6),QJsonValue(1.5),QJsonValue("1")}) {
            auto invalid=root;invalid["version"]=value;
            rejected([&]{sl::ProjectCodec::decode(QJsonDocument(invalid).toJson(),path);},"invalid version rejected");
        }
        for(const auto bad:{QByteArray("{"),QByteArray("[]"),QByteArray("{}")})
            rejected([&]{sl::ProjectCodec::decode(bad,path);},"invalid project rejected");
        for(const auto key:{"asset","document"}) {
            auto invalid=root;invalid.remove(key);
            rejected([&]{sl::ProjectCodec::decode(QJsonDocument(invalid).toJson(),path);},"missing project content rejected");
        }
        auto invalid=root;auto document=root["document"].toObject();document["nodes"]=QJsonArray{4};invalid["document"]=document;
        rejected([&]{sl::ProjectCodec::decode(QJsonDocument(invalid).toJson(),path);},"invalid node shape rejected");
        document["nodes"]=QJsonArray{};invalid["document"]=document;
        check(sl::ProjectCodec::decode(QJsonDocument(invalid).toJson(),path).document.nodes.size()==1,"legacy empty nodes normalize to one");
        QFile existing(path);check(existing.open(QIODevice::ReadOnly),"saved file exists");const auto saved=existing.readAll();existing.close();
        auto unsafe=project;unsafe.document.nodes.resize(sl::MaxNodes+1);
        rejected([&]{sl::ProjectCodec::save(path,unsafe);},"invalid save rejected");
        check(existing.open(QIODevice::ReadOnly)&&existing.readAll()==saved,"failed save preserves file");existing.close();
        unsafe=project;unsafe.document.nodes[0].extraWindows.resize(sl::MaxWindows);
        rejected([&]{sl::ProjectCodec::encode(unsafe,path);},"too many windows rejected");
        unsafe=project;unsafe.assetPath="relative.ply";
        rejected([&]{sl::ProjectCodec::encode(unsafe,path);},"ambiguous in-memory asset path rejected");
        // A saved effect must remain executable after reopening, including its
        // enabled state. A v1 envelope must never hide a v2 color operation.
        project.document.nodes[0].cst=sl::ColorSpaceTransform{};
        auto &effect=*project.document.nodes[0].cst;
        effect.inputGamut=sl::ColorGamut::ARRIWideGamut3;
        effect.inputTransfer=sl::TransferFunction::ARRIlogC3;
        effect.outputGamut=sl::ColorGamut::Rec709;
        effect.outputTransfer=sl::TransferFunction::SRGB;
        sl::ProjectCodec::save(path,project);
        const auto withEffect=sl::ProjectCodec::load(path);
        check(withEffect.document.json()==project.document.json(),"CST effect roundtrip");
        check(sl::evaluate({.39f,.43f,.51f},{},withEffect.document)==sl::evaluate({.39f,.43f,.51f},{},project.document),"CST roundtrip color output");
        auto effectRoot=QJsonDocument::fromJson(sl::ProjectCodec::encode(project,path)).object();
        auto legacyEffect=effectRoot;legacyEffect["version"]=1;
        rejected([&]{sl::ProjectCodec::decode(QJsonDocument(legacyEffect).toJson(),path);},"legacy envelope cannot contain a CST");
        for(const auto badEffect:{QJsonValue("cst"),QJsonValue(QJsonValue::Null),QJsonValue(QJsonObject{{"type","future-effect"}})}) {
            auto badRoot=effectRoot;auto badDoc=badRoot["document"].toObject();auto nodes=badDoc["nodes"].toArray();
            auto first=nodes[0].toObject();first["cst"]=badEffect;nodes[0]=first;badDoc["nodes"]=nodes;badRoot["document"]=badDoc;
            rejected([&]{sl::ProjectCodec::decode(QJsonDocument(badRoot).toJson(),path);},"unknown or malformed effect rejected");
        }
        project.document.nodes[0].cst->enabled=false;
        const auto disabled=sl::ProjectCodec::decode(sl::ProjectCodec::encode(project,path),path);
        check(disabled.document.nodes[0].cst&&!disabled.document.nodes[0].cst->enabled,"disabled CST retained");
        std::cout<<"PASS "<<checks<<" project codec checks\n";return 0;
    }catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
}
