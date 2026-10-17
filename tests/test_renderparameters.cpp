#include "../src/renderparameters.h"
#include <QCoreApplication>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>

namespace {
int checks=0;
void check(bool ok,const char *message){++checks;if(!ok)throw std::runtime_error(message);}
void near(float actual,float expected){check(std::isfinite(actual)&&std::abs(actual-expected)<1e-5f,"Packed value mismatch");}
sl::RenderParameters pack(const sl::Document &doc){return sl::packRenderParameters(doc,{},{},{},{1920,1080},.06f);}
void rejects(const sl::Document &doc){bool rejected=false;try{pack(doc);}catch(const std::invalid_argument &){rejected=true;}check(rejected,"Invalid document was accepted");}
void matrix(const float *actual,const QMatrix4x4 &expected){for(int i=0;i<16;++i)near(actual[i],expected.constData()[i]);}
}
int main(int argc,char **argv){
 QCoreApplication app(argc,argv);
 try {
  sl::Document doc;
  auto u=pack(doc);near(u.options[0],1);near(u.nodes[0].state[2],1);
  const sl::NodeGpu zero{};check(std::memcmp(&u.nodes[1],&zero,sizeof(zero))==0,"Unused node must remain zero");
  doc.nodes.clear();rejects(doc);
  doc.nodes.resize(16);doc.selected=15;u=pack(doc);near(u.options[0],16);near(u.options[1],15);near(u.nodes[15].basic[1],1);
  doc.nodes.resize(17);rejects(doc);
  doc.nodes.resize(1);doc.selected=-1;rejects(doc);doc.selected=1;rejects(doc);doc.selected=0;
  auto &n=doc.nodes[0];n.extraWindows.resize(7);n.selectedWindow=7;u=pack(doc);near(u.nodes[0].state[2],8);near(u.nodes[0].state[3],7);
  n.extraWindows.resize(8);rejects(doc);n.extraWindows.resize(7);
  n.selectedWindow=-1;rejects(doc);n.selectedWindow=8;rejects(doc);n.selectedWindow=7;
  n.enabled=false;n.mix=.37f;n.exposure=1.25f;n.contrast=1.4f;n.pivot=.25f;n.saturation=.8f;
  n.lift={.1f,-.2f,.3f};n.gamma={-.2f,.3f,-.4f};n.gain={.4f,-.5f,.6f};n.offset={-.6f,.7f,-.8f};
  n.temperature=12;n.tint=-13;n.shadows=14;n.highlights=-15;n.colorBoost=16;n.hue=-17;n.lumMix=18;
  doc.time=2;doc.bypass=true;doc.mask=true;
  n.window.enabled=true;n.window.shape=sl::WindowShape::Box;n.window.feather=.2f;n.window.featherOut=.3f;
  auto &slot=n.extraWindows[6];slot.window.enabled=true;slot.window.inverted=true;slot.window.shape=sl::WindowShape::Cylinder;
  slot.window.feather=.4f;slot.window.featherOut=.5f;
  slot.keys={{0,{1,2,3},{2,3,4},{}},{4,{5,6,7},{4,5,6},{}}};
  QMatrix4x4 view,projection,correction;view.translate(1,2,3);projection.scale(2,3,4);correction.rotate(30,0,1,0);
  u=sl::packRenderParameters(doc,view,projection,correction,{1234,567},.12f);
  matrix(u.view,view);matrix(u.proj,projection);matrix(u.correction,correction);
  near(u.frame[0],2);near(u.frame[1],1234);near(u.frame[2],567);near(u.frame[3],.12f);
  near(u.options[2],1);near(u.options[3],1);
  const auto &g=u.nodes[0];near(g.state[0],0);near(g.state[1],.37f);
  const sl::Wheel *wheels[]={&n.lift,&n.gamma,&n.gain,&n.offset};const float *packed[]={g.lift,g.gamma,g.gain,g.offset};
  for(int i=0;i<4;++i){const auto rgb=wheels[i]->value();for(int k=0;k<3;++k)near(packed[i][k],rgb[k]);near(packed[i][3],wheels[i]->master);}
  const float basic[]={1.25f,1.4f,.25f,.8f},tone[]={12,-13,14,-15},chroma[]={16,-17,18,0};
  for(int i=0;i<4;++i){near(g.basic[i],basic[i]);near(g.balanceTone[i],tone[i]);near(g.chroma[i],chroma[i]);}
  for(int j=0;j<8;++j){const auto w=n.windowAt(doc.time,j);const auto &gpu=g.windows[j];near(gpu.state[0],w.enabled);near(gpu.state[1],w.inverted);near(gpu.state[2],w.feather);near(gpu.state[3],w.featherOut);near(gpu.info[0],float(w.shape));matrix(gpu.inverse,w.worldToLocal());for(int k=1;k<4;++k)near(gpu.info[k],0);}
  check(n.windowAt(2,7).center==QVector3D(3,4,5),"Fixture must exercise interpolated extra Window");
  matrix(g.windows[0].inverse,n.window.worldToLocal());
  sl::Document effects;
  auto transforms=sl::packColorTransforms(effects);
  const sl::ColorTransforms emptyTransforms{};
  check(std::memcmp(&transforms,&emptyTransforms,sizeof(transforms))==0,"Absent effects must pack as zero");
  auto &effect=effects.nodes[0].cst.emplace();effect.inputGamut=sl::ColorGamut::Rec2020;
  effect.outputGamut=sl::ColorGamut::Rec709;effect.inputTransfer=sl::TransferFunction::SRGB;
  effect.outputTransfer=sl::TransferFunction::Linear;
  transforms=sl::packColorTransforms(effects);near(transforms.nodes[0].state[0],1);
  near(transforms.nodes[0].state[1],1);near(transforms.nodes[0].state[2],0);
  const auto gamutMatrix=sl::colorTransformMatrix(effect);
  for(int row=0;row<3;++row)for(int col=0;col<3;++col)near(transforms.nodes[0].matrix[col*4+row],gamutMatrix(row,col));
  effect.inputGamut=effect.outputGamut;effect.inputTransfer=effect.outputTransfer;
  near(sl::packColorTransforms(effects).nodes[0].state[3],1);
  effect.inputGamut=sl::ColorGamut::Rec2020;effect.inputTransfer=sl::TransferFunction::SRGB;
  effect.enabled=false;near(sl::packColorTransforms(effects).nodes[0].state[0],0);
  effect.enabled=true;effects.nodes[0].enabled=false;effects.bypass=true;
  near(sl::packColorTransforms(effects).nodes[0].state[0],1); // Node/global bypass is applied by execution, not effect state.
  const auto roundTrip=sl::Document::fromJson(effects.json());
  check(roundTrip.json()==effects.json(),"CST document must round trip exactly");
  auto copied=effects.nodes[0];check(copied.json()==effects.nodes[0].json(),"CST must survive node copy");
  auto invalid=effects.nodes[0].json();invalid["cst"]=QJsonObject{{"type","unknown-effect"}};
  bool rejectedEffect=false;try{sl::Node::fromJson(invalid);}catch(const std::exception&){rejectedEffect=true;}
  check(rejectedEffect,"Unknown effects must be rejected");
  invalid["cst"]=false;rejectedEffect=false;try{sl::Node::fromJson(invalid);}catch(const std::exception&){rejectedEffect=true;}
  check(rejectedEffect,"Malformed effects must be rejected");
  for(const auto &transfer:sl::transferRegistry()) {
   sl::Node extreme;auto &cst=extreme.cst.emplace();cst.inputTransfer=sl::TransferFunction(transfer.code);
   for(const auto gamut:{sl::ColorGamut::Rec709,sl::ColorGamut::Rec2020}) {
    cst.inputGamut=gamut;
    for(int sign:{-1,1}) {
     const auto color=sl::grade({60000.f*sign,-60000.f*sign,0},extreme);
     for(int channel=0;channel<3;++channel)check(std::isfinite(color[channel]) && std::abs(color[channel])<=60000,"Extreme CST grade must remain finite and bounded");
    }
   }
  }
  std::cout<<"PASS "<<checks<<" render parameter checks (CPU only)\n";return 0;
 }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
