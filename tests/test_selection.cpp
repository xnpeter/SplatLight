#include "model.h"
#include "project.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QtEndian>
#include <iostream>
#include <cmath>
#include <cstring>
void check(bool b,const char*m){if(!b)throw std::runtime_error(m);}
template<class F>void rejects(F f){bool threw=false;try{f();}catch(const std::exception&){threw=true;}check(threw,"expected rejection");}
int main(int argc,char**argv){QCoreApplication app(argc,argv);try{
    sl::FeatureField f;f.id="fixture";f.count=4;f.dimensions=3;f.features={1,0,0, .99f,.01f,0, 0,1,0, 1,0,0};f.support={1,1,1,0};
    sl::SmartSelection s;s.id="mask";s.featureId=f.id;s.prompts={{0,true,0}};
    auto w=f.query(s);check(w[0]==1&&w[1]==1&&w[2]==0&&w[3]==0,"affinity and unsupported samples");
    s.prompts.push_back({2,true,1});w=f.query(s);check(w[2]==1,"add prompt");s.prompts.push_back({0,false,2});w=f.query(s);check(w[0]==0&&w[1]==0&&w[2]==1,"subtract prompt");
    check(sl::SmartSelection::fromJson(s.json()).json()==s.json(),"prompt persistence");s.prompts.push_back({9,true,0});rejects([&]{f.query(s);});s.prompts.pop_back();s.featureId="other";rejects([&]{f.query(s);});s.featureId=f.id;
    f.gateCount=2;f.scaleGates={1,1,0,0,0,1};s.scale=1;w=f.query(s);check(w[0]==0,"zero-norm scale gate not selected");
    sl::Document d;d.nodes.resize(3);d.nodes[2].selection=s;d.nodes[1].selection=s;d.nodes[0].alphaInputs={d.nodes[2].id,d.nodes[1].id};d.nodes[0].alphaOperation=sl::AlphaOperation::Subtract;
    auto alpha=sl::evaluateAlpha(d,{},{{0,.25f,.8f}});check(std::abs(alpha[0]-.55f)<1e-6,"topological order independent of RGB order");
    d.nodes[0].alphaInvert=true;alpha=sl::evaluateAlpha(d,{},{{0,.25f,.8f}});check(std::abs(alpha[0]-.45f)<1e-6,"invert combined output");
    alpha=sl::evaluateAlpha(d,{},{{0,-1,.8f}});check(alpha[0]==0,"missing analysis remains closed through invert and downstream graph");
    d.nodes[2].alphaInputs={d.nodes[0].id};rejects([&]{sl::alphaOrder(d);});d.nodes[2].alphaInputs.clear();d.nodes[0].alphaInputs.append("missing");rejects([&]{sl::alphaOrder(d);});d.nodes[0].alphaInputs.removeLast();
    check(sl::combineAlpha(.7,.4,sl::AlphaOperation::Intersect)==.4f,"intersection");check(sl::combineAlpha(.7,.4,sl::AlphaOperation::Union)==.7f,"union");check(std::abs(sl::combineAlpha(.7,.4,sl::AlphaOperation::Xor)-.3f)<1e-6,"xor");check(std::abs(sl::combineAlpha(.7,.4,sl::AlphaOperation::Multiply)-.28f)<1e-6,"multiply");
    d.nodes[0].exposure=1;d.nodes[0].alphaInvert=false;auto rgb=sl::evaluateWithSelections({.2f,.3f,.4f},{},d,{{0,.25f,.8f}});check(std::abs(rgb.x()-.31f)<1e-6,"selection drives existing grading");d.nodes[0].maskOnly=true;check(std::abs(sl::evaluateWithSelections({.2f,.3f,.4f},{},d,{{0,.25f,.8f}}).x()-.2f)<1e-6,"mask-only node skips color");check(!sl::canBake(d),"cannot silently discard mask on export");
    auto malformed=d.nodes[0].json();malformed["alphaInputs"]="broken";rejects([&]{sl::Node::fromJson(malformed);});malformed=d.nodes[0].json();malformed["alphaOperation"]="unknown";rejects([&]{sl::Node::fromJson(malformed);});
    QTemporaryDir tmp;sl::Project p;p.assetPath=tmp.path()+"/asset.ply";p.analysisPath=tmp.path()+"/features.slfeatures";p.document=d;auto encoded=sl::ProjectCodec::encode(p,tmp.path()+"/project.splatlight");auto decoded=sl::ProjectCodec::decode(encoded,tmp.path()+"/project.splatlight");check(decoded.analysisPath==p.analysisPath&&decoded.document.json()==d.json(),"v4 graph and relative analysis roundtrip");
    sl::Scene scene;scene.assetHash="known";scene.splats.resize(4);
    QJsonObject h{{"id","field"},{"asset_sha256","known"},{"count",4},{"dimensions",3},{"dynamic",false},{"gate_count",0},{"method","fixture"}};
    auto path=tmp.path()+"/field.slfeatures";QFile out(path);out.open(QIODevice::WriteOnly);auto header=QJsonDocument(h).toJson();out.write("SLFEAT01",8);quint32 size=qToLittleEndian(quint32(header.size()));out.write(reinterpret_cast<const char*>(&size),4);out.write(header);out.write(reinterpret_cast<const char*>(f.features.data()),48);out.write(reinterpret_cast<const char*>(f.support.data()),16);out.close();
    auto loaded=sl::FeatureField::load(path,scene);check(loaded->features==f.features,"binary field import");scene.assetHash="wrong";rejects([&]{sl::FeatureField::load(path,scene);});scene.assetHash="known";out.open(QIODevice::Append);out.write("x");out.close();rejects([&]{sl::FeatureField::load(path,scene);});
    // Embedded float32 masks survive absent features and retain exact soft weights.
    scene.features=std::make_shared<sl::FeatureField>(f);s.scale=0;s.prompts={{0,true,0}};d.nodes[1].selection=s;d.nodes[2].selection=s;
    p.document=d;p.selections=sl::captureSelections(scene,d);check(p.selections.size()==1,"duplicate mask results stored once");
    auto savedBytes=sl::ProjectCodec::encode(p,tmp.path()+"/embedded.splatlight");auto embedded=sl::ProjectCodec::decode(savedBytes,tmp.path()+"/embedded.splatlight");
    auto expected=scene.features->query(s);scene.features.reset();scene.savedSelections=embedded.selections;
    check(sl::resolveSelection(scene,s)==expected,"embedded result works without analysis");
    auto soft=embedded.selections[0];soft.weights=std::make_shared<const std::vector<float>>(std::initializer_list<float>{0,.1234567f,.99999f,1});
    check(*sl::SelectionResult::fromJson(soft.json()).weights==*soft.weights,"soft mask exact float roundtrip");
    auto badMask=soft.json();badMask["count"]=5;rejects([&]{sl::SelectionResult::fromJson(badMask);});badMask=soft.json();badMask["data"]="broken";rejects([&]{sl::SelectionResult::fromJson(badMask);});
    scene.assetHash="other";rejects([&]{sl::resolveSelection(scene,s);});scene.assetHash="known";
    auto changed=s;changed.threshold+=.1;rejects([&]{sl::resolveSelection(scene,changed);});
    auto stroke=QJsonObject{{"camera",scene.camera.json()},{"time",0},{"positive",true},{"points",QJsonArray{QJsonArray{.1,.2},QJsonArray{.3,.4}}}};
    s.strokes.append(stroke);check(sl::SmartSelection::fromJson(s.json()).json()==s.json(),"stroke roundtrip");check(sl::resolveSelection(scene,s)==expected,"stroke display does not invalidate weights");
    scene.splats.resize(2);scene.camera.eye={0,0,5};scene.camera.up={0,1,0};for(auto &g:scene.splats){g={};g.motionSigma[3]=100;g.scaleOpacity[0]=g.scaleOpacity[1]=g.scaleOpacity[2]=.1;g.scaleOpacity[3]=.95;g.rotation[0]=1;}scene.splats[0].posTime[2]=1;
    auto hit=sl::pickGaussian(scene,scene.camera,{640,360},{320,180},0);check(hit&&hit->gaussian==0,"front contribution beats occluded back point");scene.splats[0].posTime[3]=5;scene.splats[0].motionSigma[3]=.1;hit=sl::pickGaussian(scene,scene.camera,{640,360},{320,180},0);check(hit&&hit->gaussian==1,"time-dependent visibility");check(!sl::pickGaussian(scene,scene.camera,{640,360},{10,10},0),"empty pixel");scene.splats[0]=scene.splats[1];hit=sl::pickGaussian(scene,scene.camera,{640,360},{320,180},0);check(hit&&hit->gaussian==1,"equal-depth reverse draw order");
    std::cout<<"selection tests passed\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
