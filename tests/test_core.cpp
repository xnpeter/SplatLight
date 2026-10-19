#include "../src/model.h"
#include "../src/shbake.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQuaternion>
#include <QTemporaryDir>
#include <QtEndian>
#include <cmath>
#include <cstring>
#include <functional>
#include <iostream>
#include <stdexcept>

namespace {
int assertions = 0;
void check(bool ok, const char *message) {
    ++assertions;
    if (!ok) throw std::runtime_error(message);
}
void near(float actual, float expected, const char *message, float tolerance = 2e-5f) {
    check(std::isfinite(actual) && std::abs(actual - expected) <= tolerance, message);
}
void near(QVector3D actual, QVector3D expected, const char *message) {
    for (int k = 0; k < 3; ++k) near(actual[k], expected[k], message);
}
void throws(const std::function<void()> &fn, const char *message) {
    bool failed = false;
    try { fn(); } catch (const std::exception &) { failed = true; }
    check(failed, message);
}
QByteArray read(const QString &path) {
    QFile file(path);
    check(file.open(QIODevice::ReadOnly), "open fixture for reading");
    return file.readAll();
}
void write(const QString &path, const QByteArray &bytes) {
    QFile file(path);
    check(file.open(QIODevice::WriteOnly), "open fixture for writing");
    check(file.write(bytes) == bytes.size(), "write complete fixture");
}
float getFloat(const QByteArray &bytes, qsizetype offset) {
    quint32 u = qFromLittleEndian<quint32>(bytes.constData() + offset);
    float value;
    std::memcpy(&value, &u, sizeof(value));
    return value;
}
struct Fixture {
    // Deliberately reordered properties, an unknown attribute, and preserved trailing bytes.
    QStringList fields{"t", "x", "f_dc_2", "y", "motion_1", "scale_0", "opacity", "rot_0",
                       "z", "f_dc_0", "rot_1", "t_scale", "scale_1", "motion_0", "rot_2",
                       "f_dc_1", "scale_2", "rot_3", "motion_2", "custom_tag"};
    QByteArray bytes;
    qsizetype offset = 0;
    int stride = 0;
    Fixture(int restCount = 0) {
        for(int k=restCount-1;k>=0;k--)fields << QString("f_rest_%1").arg(k);
        bytes = "ply\nformat binary_little_endian 1.0\ncomment test fixture\nelement vertex 2\n";
        for (const auto &field : fields) bytes += "property float32 " + field.toUtf8() + '\n';
        bytes += "end_header\n";
        offset = bytes.size();
        stride = fields.size() * 4;
        for (int row = 0; row < 2; ++row) {
            for (const auto &field : fields) {
                float v = 0;
                if(field.startsWith("f_rest_"))v=(field.mid(7).toInt()+1)*.0125f*(row?-1:1);
                if (field == "x") v = row ? -2.f : 1.f;
                if (field == "y") v = 2;
                if (field == "z") v = 3;
                if (field == "t") v = .25f + row;
                if (field == "t_scale") v = std::log(.2f);
                if (field == "motion_0") v = .1f;
                if (field == "motion_1") v = -.2f;
                if (field == "motion_2") v = .3f;
                if (field == "scale_0") v = std::log(.1f);
                if (field == "scale_1") v = std::log(.2f);
                if (field == "scale_2") v = std::log(.3f);
                if (field == "opacity") v = std::log(3.f);
                if (field == "rot_0") v = 2;
                if (field == "rot_1" && row == 1) v = 2;
                if (field == "f_dc_0") v = (-.2f + .1f * row - .5f) / sl::ShC0;
                if (field == "f_dc_1") v = (.6f + .1f * row - .5f) / sl::ShC0;
                if (field == "f_dc_2") v = (1.7f + .1f * row - .5f) / sl::ShC0;
                if (field == "custom_tag") v = 1234.5f + row;
                quint32 u;
                std::memcpy(&u, &v, sizeof(u));
                char encoded[4];
                qToLittleEndian(u, encoded);
                bytes.append(encoded, 4);
            }
        }
        bytes.append("\0TRAILER\xff", 9);
    }
};
void colorTests() {
    sl::Node neutral;
    for (QVector3D color : {QVector3D(-.3f,.5f,2.3f), QVector3D(0,0,0), QVector3D(1,1,1)}) {
        near(sl::grade(color, neutral), color, "neutral node preserves extended RGB");
        near(sl::evaluate(color, {}, sl::Document{}), color, "neutral document preserves RGB");
    }
    sl::Node exposure, offset;
    exposure.exposure = 1;
    offset.offset.master = .1f;
    sl::Document doc;
    doc.nodes = {exposure, offset};
    near(sl::evaluate({.2f,.2f,.2f}, {}, doc), {.5f,.5f,.5f}, "exposure then offset");
    doc.nodes = {offset, exposure};
    near(sl::evaluate({.2f,.2f,.2f}, {}, doc), {.6f,.6f,.6f}, "offset then exposure");
    doc.nodes[0].enabled = false;
    near(sl::evaluate({.2f,.2f,.2f}, {}, doc), {.4f,.4f,.4f}, "disabled node skipped");
    doc.nodes[1].mix = .25f;
    near(sl::evaluate({.2f,.2f,.2f}, {}, doc), {.25f,.25f,.25f}, "node mix interpolates");
    doc.bypass = true;
    near(sl::evaluate({-.2f,.3f,1.7f}, {}, doc), {-.2f,.3f,1.7f}, "global bypass");
    sl::Wheel wheel{.3f,-.2f,.4f};
    near(QVector3D::dotProduct(wheel.value(), {.2126f,.7152f,.0722f}), .4f, "wheel master independent from chroma");
    neutral.gamma.master = .5f;
    const auto signedGamma = sl::grade({-.2f,0,1.7f}, neutral);
    check(signedGamma.x() < 0 && signedGamma.z() > 1, "signed gamma preserves range and sign");
    near(signedGamma.y(), 0, "gamma black remains zero");
}
void primariesTests() {
    const QVector3D weights(.2126f,.7152f,.0722f);
    auto luminance=[&](QVector3D c){return QVector3D::dotProduct(c,weights);};
    auto chroma=[&](QVector3D c){const float y=luminance(c);return c-QVector3D(y,y,y);};
    sl::Node node;
    auto legacy=node.json();
    for(const auto *key:{"temperature","tint","colorBoost","shadows","highlights","hue","lumMix"})legacy.remove(key);
    const auto restored=sl::Node::fromJson(legacy);
    check(restored.temperature==0 && restored.tint==0 && restored.colorBoost==0 && restored.shadows==0
          && restored.highlights==0 && restored.hue==0 && restored.lumMix==100,"legacy primaries fields default to identity");
    for(QVector3D color:{QVector3D(-.2f,.5f,1.7f),QVector3D(0,0,0),QVector3D(1,1,1)}) {
        near(sl::grade(color,restored),color,"legacy JSON keeps neutral extended RGB");
        near(sl::grade(color,node),sl::grade(color,restored),"new defaults match legacy primary behavior");
    }
    node.temperature=100;const auto warm=sl::grade({1,1,1},node);
    check(warm.x()>warm.z(),"positive temperature warms neutral RGB");near(luminance(warm),1,"temperature retains neutral white luminance");
    node.temperature=-100;const auto cool=sl::grade({1,1,1},node);
    check(cool.z()>cool.x(),"negative temperature cools neutral RGB");near(luminance(cool),1,"cool temperature retains white luminance");
    node={};node.tint=100;const auto magenta=sl::grade({1,1,1},node);
    check(magenta.x()>magenta.y() && magenta.z()>magenta.y(),"positive tint adds magenta relative to green");
    near(luminance(magenta),1,"tint retains neutral white luminance");
    node.tint=-100;const auto green=sl::grade({1,1,1},node);check(green.y()>green.x() && green.y()>green.z(),"negative tint adds green");
    node={};node.shadows=50;
    check(luminance(sl::grade({.1f,.1f,.1f},node))>.1f,"shadows brighten dark values");
    near(sl::grade({.75f,.75f,.75f},node),{.75f,.75f,.75f},"shadows leave bright values unchanged");
    node.shadows=-50;check(luminance(sl::grade({.1f,.1f,.1f},node))<.1f,"negative shadows darken dark values");
    node={};node.highlights=50;
    check(luminance(sl::grade({.9f,.9f,.9f},node))>.9f,"highlights brighten bright values");
    near(sl::grade({.25f,.25f,.25f},node),{.25f,.25f,.25f},"highlights leave shadows unchanged");
    node.highlights=-50;check(luminance(sl::grade({.9f,.9f,.9f},node))<.9f,"negative highlights darken bright values");
    const QVector3D color(.3f,.5f,.2f);
    for(float hue:{-180.f,-90.f,45.f,90.f,180.f}) {
        node={};node.hue=hue;
        const auto rotated=sl::grade(color,node);
        near(luminance(rotated),luminance(color),"hue rotation preserves Rec709 luminance");
        near(chroma(rotated).length(),chroma(color).length(),"hue rotation preserves chroma length");
        near(sl::grade({.4f,.4f,.4f},node),{.4f,.4f,.4f},"hue leaves neutral gray unchanged");
        node.hue=-hue;near(sl::grade(rotated,node),color,"inverse hue restores source color");
    }
    node={};node.colorBoost=100;
    const QVector3D muted(.4f,.45f,.5f);const auto boosted=sl::grade(muted,node);
    check(chroma(boosted).length()>chroma(muted).length(),"color boost increases muted chroma");
    near(luminance(boosted),luminance(muted),"color boost preserves luminance");
    near(sl::grade({1,0,0},node),{1,0,0},"color boost protects already strong chroma");
    near(sl::grade({.4f,.4f,.4f},node),{.4f,.4f,.4f},"color boost leaves neutral gray unchanged");
    node.colorBoost=-100;check(chroma(sl::grade(muted,node)).length()<chroma(muted).length(),"negative color boost reduces muted chroma");
    node={};node.temperature=25;node.tint=-10;node.exposure=.5f;
    node.lift={.15f,.2f,.1f};node.gamma={.4f,-.1f,.3f};node.gain={.5f,.3f,.2f};node.offset={.1f,-.15f,.05f};
    const auto full=sl::grade(color,node);
    sl::Node masters=node;
    for(sl::Wheel *wheel:{&masters.lift,&masters.gamma,&masters.gain,&masters.offset}){wheel->x=0;wheel->y=0;}
    const auto masterColor=sl::grade(color,masters);
    check(std::abs(luminance(full)-luminance(masterColor))>1e-4f,"fixture has a measurable chromatic-wheel luminance shift");
    node.lumMix=0;const auto isolated=sl::grade(color,node);
    near(luminance(isolated),luminance(masterColor),"zero Lum Mix retains master-only LGG luminance with WB and exposure");
    near(chroma(isolated),chroma(full),"zero Lum Mix preserves chromatic wheel corrections");
    node.lumMix=50;near(luminance(sl::grade(color,node)),.5f*(luminance(full)+luminance(masterColor)),"half Lum Mix interpolates wheel luminance");
    node={};node.exposure=1;node.lumMix=0;
    near(sl::grade({.1f,.2f,.3f},node),{.2f,.4f,.6f},"zero Lum Mix does not cancel exposure");
    near(sl::grade({0,0,0},node),{0,0,0},"zero Lum Mix preserves exact black");
    QJsonObject limits{{"temperature",1000},{"tint",-1000},{"colorBoost",1000},{"shadows",-1000},
                       {"highlights",1000},{"hue",-1000},{"lumMix",-1000}};
    auto bounded=sl::Node::fromJson(limits);
    check(bounded.temperature==100 && bounded.tint==-100 && bounded.colorBoost==100 && bounded.shadows==-100
          && bounded.highlights==100 && bounded.hue==-180 && bounded.lumMix==0,"JSON bounds primary controls");
    limits["lumMix"]=1000;check(sl::Node::fromJson(limits).lumMix==100,"Lum Mix upper bound");
    limits["temperature"]=QJsonValue();limits["lumMix"]=QJsonValue();
    check(sl::Node::fromJson(limits).temperature==0 && sl::Node::fromJson(limits).lumMix==100,"invalid primary JSON values use neutral defaults");
}
void extremeColorTests() {
    auto finiteWorkingRange=[](QVector3D color,const char *message) {
        for(int k=0;k<3;k++)check(std::isfinite(color[k]) && std::abs(color[k])<=60000.f,message);
    };
    sl::Node extreme;
    extreme.exposure=8;
    extreme.gamma.master=-4;
    // Previously this computed pow(512,16), beyond the float32 range.
    const auto result=sl::grade({-2,0,2},extreme);
    finiteWorkingRange(result,"legal extreme exposure/gamma produces finite working RGB");
    check(result.x()<0 && result.z()>0,"bounded signed gamma retains sign");
    near(result.y(),0,"extreme gamma preserves exact black");
    extreme.lift={4,-4,4};extreme.gamma={-4,4,-4};
    extreme.gain={4,4,4};extreme.offset={-4,4,-4};
    extreme.contrast=3;extreme.saturation=3;extreme.pivot=.01f;
    extreme.temperature=100;extreme.tint=-100;extreme.colorBoost=100;extreme.shadows=100;
    extreme.highlights=100;extreme.hue=180;extreme.lumMix=0;
    for(QVector3D color : {QVector3D(-2,.5f,2),QVector3D(-60000,0,60000),QVector3D(-1e20f,1e-20f,1e20f)})
        finiteWorkingRange(sl::grade(color,extreme),"combined legal control limits remain finite");
    sl::Document doc;
    doc.nodes.assign(sl::MaxNodes,extreme);
    for(int i=0;i<sl::MaxNodes;i++) {
        doc.nodes[i].exposure=i%2?8:-8;
        doc.nodes[i].gamma.master=i%2?-4:4;
        doc.nodes[i].mix=i%2?.75f:1.f;
    }
    finiteWorkingRange(sl::evaluate({-2,.5f,2},{},doc),"sixteen extreme serial grades remain finite");
    doc.nodes={extreme};
    const QVector3D original(-.2f,.3f,1.7f);
    doc.nodes[0].mix=0;
    near(sl::evaluate(original,{},doc),original,"zero mix skips an extreme grade");
    doc.nodes[0].mix=1;doc.nodes[0].window.enabled=true;
    near(sl::evaluate(original,{2,0,0},doc),original,"zero window weight skips an extreme grade");
    // An inactive node must not even evaluate invalid arithmetic. This deliberate
    // poison is not user input; it proves the zero-weight branch short-circuits.
    doc.nodes[0].offset.master=std::nanf("");
    near(sl::evaluate(original,{2,0,0},doc),original,"excluded window avoids non-finite grade arithmetic");
    doc.nodes[0].window.enabled=false;doc.nodes[0].mix=0;
    near(sl::evaluate(original,{},doc),original,"zero mix avoids non-finite grade arithmetic");
    const QVector3D extended(-1e20f,0,1e20f);
    near(sl::evaluate(extended,{},doc),extended,"zero mix does not clamp untouched input");
}
void windowTests() {
    sl::Window window;
    near(window.weight({100,100,100}), 1, "disabled window full weight");
    window.enabled = true;
    window.feather = .25f;
    near(window.weight({0,0,0}), 1, "window center full weight");
    near(window.weight({.75f,0,0}), 1, "window inner feather edge");
    near(window.weight({.875f,0,0}), .5f, "window feather midpoint");
    near(window.weight({1,0,0}), 0, "window outer edge");
    near(window.weight({1.2f,0,0}), 0, "outside window");
    window.center = {3,4,5};
    window.radius = {2,1,.5f};
    window.rotation = {0,0,90};
    near(window.weight({3,5.5f,5}), 1, "rotated major axis inside");
    near(window.weight({4.5f,4,5}), 0, "rotated minor axis outside");
    near(window.weight({3,5.75f,5}), .5f, "rotated scaled feather midpoint");
    window.inverted = true;
    near(window.weight(window.center), 0, "inverted window center");
    near(window.weight({100,100,100}), 1, "inverted outside window");
    window.feather = 0;
    near(window.weight(window.center), 0, "zero feather finite center");
    sl::Document doc;
    doc.nodes[0].window = window;
    doc.nodes[0].exposure = 1;
    near(sl::evaluate({.2f,.2f,.2f}, window.center, doc), {.2f,.2f,.2f}, "mask excludes grade");
    near(sl::evaluate({.2f,.2f,.2f}, {100,100,100}, doc), {.4f,.4f,.4f}, "mask includes grade");
}
void windowShapeTests() {
    sl::Window window;
    check(window.shape==sl::WindowShape::Ellipsoid,"new windows retain ellipsoid default");
    window.enabled=true;
    near(window.weight({.7f,.7f,.7f}),0,"ellipsoid excludes cube corner");
    near(window.weight({.8f,0,.8f}),0,"ellipsoid excludes cylinder rim near cap");
    window.shape=sl::WindowShape::Box;
    near(window.normalizedDistance({-.7f,.7f,-.7f}),.7f,"box metric includes signs and corners");
    near(window.weight({.7f,.7f,.7f}),1,"box includes cube corner inside inner boundary");
    near(window.weight({.875f,.875f,.875f}),.5f,"box corner feather uses maximum axis distance");
    window.shape=sl::WindowShape::Cylinder;
    near(window.normalizedDistance({-.3f,.4f,-.7f}),.7f,"cylinder uses radial XY and signed cap Z");
    near(window.normalizedDistance({-.6f,.8f,.5f}),1,"cylinder curved boundary");
    near(window.weight({.8f,.8f,0}),0,"cylinder excludes square corner");
    near(window.weight({.5f,0,.875f}),.5f,"cylinder cap feather");
    near(window.weight({.525f,.7f,.5f}),.5f,"cylinder curved surface feather");
    check(window.weight({.8f,0,.8f})>0,"cylinder includes rim near cap excluded by ellipsoid");
    for(const auto shape:{sl::WindowShape::Ellipsoid,sl::WindowShape::Box,sl::WindowShape::Cylinder}) {
        window.shape=shape;window.center={3,-2,5};window.radius={2,.5f,3};window.rotation={25,40,70};
        window.inverted=false;window.feather=.25f;
        const auto transform=window.localToWorld();
        const auto inside=transform.map({0,0,0}),mid=transform.map({.875f,0,0}),outside=transform.map({1.2f,0,0});
        near(window.distance(mid),.875f,"shape distance accounts for rotation translation and unequal radii");
        near(window.weight(inside),1,"transformed shape center");
        near(window.weight(mid),.5f,"transformed shape feather midpoint");
        near(window.weight(outside),0,"transformed shape exterior");
        const auto partial=transform.map({.82f,0,0});const float original=window.weight(partial);
        window.inverted=true;
        near(window.weight(partial),1-original,"shape inversion complements feather weight");
        near(window.weight(inside),0,"inverted shape center");near(window.weight(outside),1,"inverted shape exterior");
        window.inverted=false;window.feather=0;
        near(window.weight(inside),1,"zero feather shape center remains finite");
        near(window.weight(outside),0,"zero feather shape exterior remains finite");
        window.enabled=false;near(window.weight(outside),1,"disabled shape ignores its volume");window.enabled=true;
        sl::Node node;node.window=window;
        const QString expected=shape==sl::WindowShape::Box?"box":shape==sl::WindowShape::Cylinder?"cylinder":"ellipsoid";
        check(node.json()["window"].toObject()["shape"].toString()==expected,"shape JSON uses explicit stable string");
        check(sl::Node::fromJson(node.json()).window.shape==shape,"shape JSON roundtrip");
        auto legacy=node.json();auto w=legacy["window"].toObject();w.remove("shape");legacy["window"]=w;
        check(sl::Node::fromJson(legacy).window.shape==sl::WindowShape::Ellipsoid,"legacy window defaults to ellipsoid");
        w["shape"]="unknown future shape";legacy["window"]=w;
        check(sl::Node::fromJson(legacy).window.shape==sl::WindowShape::Ellipsoid,"unknown window shape falls back to ellipsoid");
    }
}
void outwardFeatherTests() {
    for(const auto shape:{sl::WindowShape::Ellipsoid,sl::WindowShape::Box,sl::WindowShape::Cylinder}) {
        sl::Window window;window.enabled=true;window.shape=shape;window.feather=.2f;window.featherOut=.2f;
        window.center={3,-2,5};window.radius={2,.5f,3};window.rotation={25,40,70};
        const auto transform=window.localToWorld();
        near(window.weight(transform.map({.8f,0,0})),1,"outward feather retains inner solid boundary");
        near(window.weight(transform.map({1,0,0})),.5f,"symmetric inward/outward feather puts contour at half weight");
        near(window.weight(transform.map({1.2f,0,0})),0,"outward feather reaches zero at outer boundary");
        near(window.weight(transform.map({1.1f,0,0})),.15625f,"outward transition follows smoothstep");
        window.inverted=true;near(window.weight(transform.map({1.1f,0,0})),.84375f,"outward feather inversion complements weight");
        window.inverted=false;window.feather=0;
        near(window.weight(transform.map({1.1f,0,0})),.5f,"outward-only feather leaves original contour solid");
        near(window.weight(window.center),1,"outward-only feather keeps center solid");
        window.featherOut=0;
        near(window.weight(transform.map({1.1f,0,0})),0,"zero inward and outward feather gives hard exterior");
        sl::Node node;node.window=window;node.window.featherOut=.37f;
        near(sl::Node::fromJson(node.json()).window.featherOut,.37f,"outward feather JSON roundtrip");
        auto legacy=node.json();auto w=legacy["window"].toObject();w.remove("featherOut");legacy["window"]=w;
        near(sl::Node::fromJson(legacy).window.featherOut,0,"legacy project has no outward feather");
        w["featherOut"]=9;legacy["window"]=w;near(sl::Node::fromJson(legacy).window.featherOut,1,"outward feather upper bound");
        w["featherOut"]=-9;legacy["window"]=w;near(sl::Node::fromJson(legacy).window.featherOut,0,"outward feather lower bound");
    }
}
void multiWindowTests() {
    sl::Node node;node.exposure=1;
    check(node.windowCount()==1 && !node.hasEnabledWindow(),"new node has one disabled legacy slot");
    near(node.windowWeight(0,{100,100,100}),1,"no enabled windows gives global correction");
    node.window.enabled=true;node.window.shape=sl::WindowShape::Box;
    sl::WindowSlot second;second.window.enabled=true;second.window.center={3,0,0};second.window.shape=sl::WindowShape::Cylinder;
    second.window.featherOut=.2f;node.extraWindows.push_back(second);
    check(node.windowCount()==2 && node.hasEnabledWindow(),"enabled additional window is registered");
    near(node.windowWeight(0,{0,0,0}),1,"union includes first volume");
    near(node.windowWeight(0,{3,0,0}),1,"union includes second volume");
    near(node.windowWeight(0,{6,0,0}),0,"union excludes exterior of all enabled volumes");
    node.extraWindows[0].window=node.window;
    near(node.windowWeight(0,{.875f,0,0}),.5f,"overlap uses maximum weight rather than adding opacity");
    sl::Document doc;doc.nodes={node};
    near(sl::evaluate({.2f,.2f,.2f},{.875f,0,0},doc),{.3f,.3f,.3f},"overlapping windows apply node grade once");
    node.extraWindows[0].window.enabled=false;
    near(node.windowWeight(0,{6,0,0}),0,"disabled window does not turn union global");
    node.window.enabled=false;
    near(node.windowWeight(0,{6,0,0}),1,"all disabled windows restore global grade");
    node.extraWindows[0]=second;node.selectedWindow=1;
    near(node.activeWindow().center,{3,0,0},"active accessor follows selected slot");
    node.setWindowKey(0);node.activeWindow().center={5,0,0};node.setWindowKey(2);
    check(node.windowKeys.empty() && node.activeWindowKeys().size()==2,"key insertion changes only selected slot");
    near(node.windowAt(1).center,{4,0,0},"default windowAt interpolates selected slot");
    near(node.windowAt(1,0).center,{0,0,0},"indexed windowAt preserves legacy slot");
    check(node.windowAt(1).shape==sl::WindowShape::Cylinder,"active animated shape retained");
    near(node.windowWeight(1,{4,0,0}),1,"union evaluates each slot's animation at current time");
    const sl::Node &constant=node;
    check(constant.activeWindowKeys().size()==2 && constant.activeWindow().shape==sl::WindowShape::Cylinder,"const active accessors");
    check(node.removeWindowKey(2) && node.windowKeys.empty() && node.activeWindowKeys().size()==1,"key deletion affects only selected slot");
    node.setWindowKey(2);
    auto restored=sl::Node::fromJson(node.json());
    check(restored.json()==node.json(),"multiple windows and independent keys roundtrip through JSON");
    check(restored.selectedWindow==1,"selected window survives roundtrip");
    auto selection=node.json();selection["selectedWindow"]=999;check(sl::Node::fromJson(selection).selectedWindow==1,"selected window clamps to last slot");
    selection["selectedWindow"]=-5;check(sl::Node::fromJson(selection).selectedWindow==0,"selected window clamps to first slot");
    auto legacy=node.json();legacy.remove("extraWindows");legacy.remove("selectedWindow");
    const auto old=sl::Node::fromJson(legacy);check(old.windowCount()==1 && old.selectedWindow==0,"legacy project stays a single-window node");
    QJsonArray extras;
    for(int i=0;i<sl::MaxWindows;++i)extras.append(QJsonObject{{"window",node.json()["window"]}});
    throws([&]{sl::Node::fromJson({{"extraWindows",extras}});},"reject more windows than GPU slots");
    extras.removeLast();check(sl::Node::fromJson({{"extraWindows",extras}}).windowCount()==sl::MaxWindows,"accept maximum window count");
    doc.nodes={node};check(!sl::canBake(doc),"enabled additional window prevents spatially invalid global bake");
    doc.nodes[0].extraWindows[0].window.enabled=false;check(sl::canBake(doc),"all disabled additional windows permit global bake");
    doc.nodes[0].extraWindows[0].window.enabled=true;doc.nodes[0].mix=0;check(sl::canBake(doc),"zero mix ignores every window during bake validation");
    doc.nodes[0].mix=1;doc.nodes[0].enabled=false;check(sl::canBake(doc),"disabled node ignores every window during bake validation");
}
void documentTests() {
    sl::Document doc;
    doc.nodes.resize(3);
    doc.selected = 2; doc.time = 1.75f; doc.bypass = true; doc.mask = true; doc.guides = false;
    auto &n = doc.nodes[2];
    n.name = QString::fromUtf8("肤色 • Warm"); n.enabled = false;
    n.lift = {.1f,.2f,-.1f}; n.gamma = {-.2f,.3f,.1f};
    n.gain = {.3f,-.4f,.2f}; n.offset = {-.1f,.2f,-.3f};
    n.exposure = 1.25f; n.contrast = 1.3f; n.pivot = .3f; n.saturation = .4f; n.mix = .7f;
    n.temperature=42;n.tint=-31;n.colorBoost=29;n.shadows=18;n.highlights=-27;n.hue=63;n.lumMix=37;
    n.window.enabled = true; n.window.inverted = true; n.window.shape=sl::WindowShape::Box; n.window.center = {1,2,3};
    n.window.radius = {.2f,.4f,.6f}; n.window.rotation = {20,40,60}; n.window.feather = .4f;
    const auto serialized = QJsonDocument(doc.json()).toJson();
    auto restored = sl::Document::fromJson(QJsonDocument::fromJson(serialized).object());
    check(restored.json() == doc.json(), "document JSON roundtrip retains all state");
    auto invalidSelection = doc.json(); invalidSelection["selected"] = 999;
    check(sl::Document::fromJson(invalidSelection).selected == 2, "selection clamped");
    check(sl::Document::fromJson({}).nodes.size() == 1, "empty document gets neutral node");
    QJsonArray excess;
    for (int i = 0; i <= sl::MaxNodes; ++i) excess.append(sl::Node{}.json());
    throws([&] { sl::Document::fromJson({{"nodes",excess}}); }, "reject node count beyond GPU capacity");
}
void windowAnimationTests() {
    sl::Node node;
    node.window.enabled=true;node.window.feather=.3f;node.window.inverted=true;node.window.shape=sl::WindowShape::Cylinder;
    node.window.center={0,0,0};node.window.radius={1,2,3};node.window.rotation={0,0,170};
    node.setWindowKey(0);
    node.window.center={4,2,0};node.window.radius={3,4,5};node.window.rotation={0,0,-170};
    node.setWindowKey(2);
    auto middle=node.windowAt(1);
    near(middle.center,{2,1,0},"key center interpolates");
    near(middle.radius,{2,3,4},"key radius interpolates");
    auto direction=QQuaternion::fromEulerAngles(middle.rotation).rotatedVector({1,0,0});
    near(direction,{-1,0,0},"rotation slerp follows short arc through 180 degrees");
    check(middle.enabled && middle.inverted,"animation preserves non-keyed flags");
    check(middle.shape==sl::WindowShape::Cylinder,"animation preserves volume shape");
    near(middle.feather,.3f,"animation preserves feather");
    near(node.windowAt(-1).center,{0,0,0},"hold first key before range");
    near(node.windowAt(3).center,{4,2,0},"hold last key after range");
    node.window.center={5,2,0};node.setWindowKey(2.00001f);
    check(node.windowKeys.size()==2,"key insertion replaces nearby time");
    near(node.windowAt(3).center,{5,2,0},"replacement stores current transform");
    check(sl::Node::fromJson(node.json()).json()==node.json(),"animated node JSON roundtrip");
    auto legacy=node.json();legacy.remove("windowKeys");
    check(sl::Node::fromJson(legacy).windowKeys.empty(),"legacy node has no keys");
    check(node.removeWindowKey(2.0002f),"remove nearby key within tolerance");
    check(!node.removeWindowKey(2),"missing key removal returns false");
    node.window.center={4,0,0};node.setWindowKey(2);
    node.window.inverted=false;node.exposure=1;
    sl::Document doc;doc.nodes={node};doc.time=0;
    near(sl::evaluate({.2f,.2f,.2f},{},doc),{.4f,.4f,.4f},"evaluate uses first key");
    doc.time=2;
    near(sl::evaluate({.2f,.2f,.2f},{},doc),{.2f,.2f,.2f},"evaluate uses current document time");
    check(!sl::canBake(doc),"active animated window cannot bake");
    doc.nodes[0].mix=0;check(sl::canBake(doc),"zero mix animated window bakeable");
    doc.nodes[0].mix=1;doc.nodes[0].enabled=false;check(sl::canBake(doc),"disabled animated node bakeable");
    doc.nodes[0].enabled=true;doc.nodes[0].window.enabled=false;
    check(sl::canBake(doc),"disabled window keys have no color effect");
}
void trackingTests() {
    sl::Scene scene;scene.dynamic=true;scene.duration=2;
    for(int i=0;i<125;i++) {
        sl::Splat splat{};
        splat.posTime[0]=(i%5-2)*.04f;
        splat.posTime[1]=((i/5)%5-2)*.04f;
        splat.posTime[2]=(i/25-2)*.04f;
        splat.motionSigma[0]=.2f;splat.motionSigma[1]=-.1f;splat.motionSigma[2]=.05f;
        splat.motionSigma[3]=100;splat.scaleOpacity[3]=.8f;
        scene.splats.push_back(splat);
    }
    sl::Node node;node.window.enabled=true;node.window.radius={.5f,.5f,.5f};
    auto tracked=sl::trackWindow(scene,node,0,2,30);
    check(tracked.completed && tracked.keys.size()==61,"uniform motion tracks every frame including endpoints");
    near(tracked.keys.back().center,{.4f,-.2f,.1f},"uniform Gaussian velocity translates window");
    near(tracked.keys.back().radius,node.window.radius,"translation preserves radius");
    check(node.windowKeys.empty(),"tracker never mutates input node");
    sl::Node animated=node;
    animated.setWindowKey(0);
    animated.window.radius={.8f,.7f,.6f};animated.window.rotation={20,40,60};
    animated.window.center={30,30,30}; // Center animation must be replaced by motion integration.
    animated.setWindowKey(2);
    const auto animatedTrack=sl::trackWindow(scene,animated,0,2,30);
    check(animatedTrack.completed && animatedTrack.keys.size()==61,"translation tracks animated window shape");
    for(const auto &key:animatedTrack.keys) {
        const auto expected=animated.windowAt(key.time);
        near(key.radius,expected.radius,"tracking retains animated radius on every frame");
        near(key.rotation,expected.rotation,"tracking retains animated orientation on every frame");
    }
    near(animatedTrack.keys.back().center,{.4f,-.2f,.1f},"tracking replaces only authored center animation");
    node.window.inverted=true;
    check(sl::trackWindow(scene,node,0,2,30).completed,"tracker ignores inverted grading selection");
    node.window.center={.4f,-.2f,.1f};
    auto reversed=sl::trackWindow(scene,node,2,0,30);
    check(reversed.completed && reversed.keys.front().time==0,"reverse tracking returns chronological keys");
    near(reversed.keys.front().center,{},"reverse uniform motion returns to origin");
    node.window.center={};
    auto cancelled=sl::trackWindow(scene,node,0,2,30,[]{return true;});
    check(!cancelled.completed && cancelled.keys.empty() && cancelled.message.contains("cancelled"),"immediate cancellation");
    int polls=0;
    auto partial=sl::trackWindow(scene,node,0,2,30,[&]{return ++polls>5;});
    check(!partial.completed && !partial.keys.empty() && partial.keys.size()<61,"cancellation retains completed frame keys");
    scene.dynamic=false;check(!sl::trackWindow(scene,node,0,2,30).completed,"static asset cannot motion track");
    scene.dynamic=true;node.window.enabled=false;
    check(!sl::trackWindow(scene,node,0,2,30).completed,"disabled window rejected");
    node.window.enabled=true;node.window.center={100,0,0};
    auto empty=sl::trackWindow(scene,node,0,2,30);
    check(!empty.completed && empty.keys.empty(),"empty selection rejected");
    node.window.center={};
    for(size_t i=0;i<scene.splats.size();i++)scene.splats[i].motionSigma[0]=i%2?5:-5;
    check(!sl::trackWindow(scene,node,0,2,30).completed,"conflicting local motion stops instead of drifting");
    check(!sl::trackWindow(scene,node,0,2,0).completed,"invalid fps rejected");
}
void shapeTrackingTests() {
    for(const auto shape:{sl::WindowShape::Box,sl::WindowShape::Cylinder}) {
        sl::Scene scene;scene.dynamic=true;
        sl::Node node;node.window.enabled=true;node.window.shape=shape;
        // These clouds lie inside the requested volumes but outside the legacy
        // ellipsoid. The thin box also exercises conservative tracking bounds.
        node.window.radius=shape==sl::WindowShape::Box?QVector3D(1,1,.01f):QVector3D(1,1,1);
        const QVector3D base=shape==sl::WindowShape::Box?QVector3D(.92f,.92f,.0075f):QVector3D(.8f,0,.8f);
        const QVector3D velocity(.001f,-.0005f,.0001f);
        for(int i=0;i<125;++i) {
            sl::Splat splat{};
            QVector3D position=base+QVector3D((i%5-2)*.0002f,((i/5)%5-2)*.0002f,(i/25-2)*.00002f);
            for(int axis=0;axis<3;++axis){splat.posTime[axis]=position[axis];splat.motionSigma[axis]=velocity[axis];}
            splat.motionSigma[3]=100;splat.scaleOpacity[3]=.8f;scene.splats.push_back(splat);
        }
        sl::Node ellipsoid=node;ellipsoid.window.shape=sl::WindowShape::Ellipsoid;
        check(!sl::trackWindow(scene,ellipsoid,0,.1f,30).completed,"ellipsoid excludes shape-specific tracking cloud");
        auto tracked=sl::trackWindow(scene,node,0,.1f,30);
        check(tracked.completed && tracked.keys.size()==4,"box and cylinder capture and track their actual volume");
        near(tracked.keys.back().center,velocity*.1f,"shape tracking follows local Gaussian velocity");
        check(node.window.shape==shape,"tracking preserves source shape");
        node.windowKeys=tracked.keys;
        check(node.windowAt(.05f).shape==shape,"tracked transforms retain requested shape between keys");
        check(sl::Node::fromJson(node.json()).windowAt(.05f).shape==shape,"tracked shape survives project roundtrip");
    }
}
void trackingProgressTests() {
    sl::Scene scene;scene.dynamic=true;
    for(int i=0;i<125;++i) {
        sl::Splat splat{};
        splat.posTime[0]=(i%5-2)*.04f;splat.posTime[1]=((i/5)%5-2)*.04f;splat.posTime[2]=(i/25-2)*.04f;
        splat.motionSigma[0]=.2f;splat.motionSigma[3]=100;splat.scaleOpacity[3]=.8f;scene.splats.push_back(splat);
    }
    sl::Node node;node.window.enabled=true;node.window.center={100,100,100};node.setWindowKey(0);
    sl::WindowSlot active;active.window.enabled=true;active.window.shape=sl::WindowShape::Box;active.window.radius={.5f,.5f,.5f};
    node.extraWindows.push_back(active);node.selectedWindow=1;
    const auto original=node.json();std::vector<sl::TrackProgress> snapshots;
    auto tracked=sl::trackWindow(scene,node,0,.2f,10,{}, {},[&](const sl::TrackProgress &p){snapshots.push_back(p);});
    check(tracked.completed && tracked.keys.size()==3,"tracking operates on selected additional window");
    check(node.json()==original,"streaming tracker never mutates input node or either slot");
    check(snapshots.size()==tracked.keys.size(),"stream emits initial and every completed key");
    for(size_t i=0;i<snapshots.size();++i) {
        const auto &p=snapshots[i];check(p.completedFrames==int(i)+1 && p.totalFrames==3,"stream counts include initial sample and advance monotonically");
        near(p.start,0,"stream start range");near(p.end,.2f,"stream end range");
        near(p.key.time,tracked.keys[i].time,"streamed key matches final result time");
        near(p.key.center,tracked.keys[i].center,"streamed key matches final result transform");
        if(i)check(p.key.time>snapshots[i-1].key.time,"forward streamed key times increase");
    }
    near(tracked.keys.back().center,{.04f,0,0},"selected slot follows its own subject instead of slot zero");
    snapshots.clear();bool stop=false;
    const auto cancelled=sl::trackWindow(scene,node,0,1,10,[&]{return stop;},{},[&](const sl::TrackProgress &p){snapshots.push_back(p);stop=p.completedFrames==2;});
    check(!cancelled.completed && cancelled.message.contains("cancelled") && cancelled.keys.size()==2,"stream callback can request cancellation retaining completed keys");
    check(snapshots.size()==2 && snapshots.back().completedFrames==2 && snapshots.back().totalFrames==11,"cancelled stream emits no unfinished frame");
    snapshots.clear();node.activeWindow().center={.04f,0,0};
    const auto reverse=sl::trackWindow(scene,node,.2f,0,10,{}, {},[&](const sl::TrackProgress &p){snapshots.push_back(p);});
    check(reverse.completed && snapshots.size()==3,"reverse tracking publishes every sample");
    for(size_t i=1;i<snapshots.size();++i)check(snapshots[i].key.time<snapshots[i-1].key.time && snapshots[i].completedFrames==int(i)+1,"reverse stream follows execution order with increasing progress");
    check(reverse.keys.front().time==0,"reverse final result retains chronological order");
}
sl::Splat trackSplat(QVector3D position,QVector3D velocity,float time,float sigma) {
    sl::Splat s{};
    for(int k=0;k<3;k++){s.posTime[k]=position[k];s.motionSigma[k]=velocity[k];}
    s.posTime[3]=time;s.motionSigma[3]=sigma;s.scaleOpacity[3]=.8f;return s;
}
void relayRotationTests() {
    // FreeTimeGS-like: every Gaussian lives ~0.3 s, so the subject is only trackable by relay.
    sl::Scene scene;scene.dynamic=true;scene.duration=2;
    const float omega=.5f; // rad/s about +Z
    for(int slot=0;slot<=20;slot++) {
        const float t=slot*.1f;const auto spin=QQuaternion::fromAxisAndAngle({0,0,1},omega*t*57.29578f);
        for(int i=0;i<125;i++) {
            const QVector3D p0((i%5-2)*.07f,((i/5)%5-2)*.07f,(i/25-2)*.07f),p=spin.rotatedVector(p0);
            scene.splats.push_back(trackSplat(p,QVector3D(-omega*p.y(),omega*p.x(),0),t,.05f));
        }
    }
    sl::Node node;node.window.enabled=true;node.window.radius={.5f,.5f,.5f};
    const auto translationOnly=sl::trackWindow(scene,node,0,2,30);
    check(translationOnly.completed && translationOnly.keys.size()==61,"relay across short-lived Gaussians tracks every frame");
    near(translationOnly.keys.back().rotation,{0,0,0},"rotation untouched unless requested");
    const auto rotating=sl::trackWindow(scene,node,0,2,30,{},{true,false});
    check(rotating.completed,"rotation tracking completes");
    const auto turned=QQuaternion::fromEulerAngles(rotating.keys.back().rotation).rotatedVector({1,0,0});
    const float angle=std::atan2(turned.y(),turned.x())*57.29578f;
    near(angle,omega*2*57.29578f,"rigid fit recovers rotation through relayed Gaussians",4);
    check(rotating.keys.back().center.length()<.03f,"pure rotation keeps the window centered");
}
void backgroundTests() {
    sl::Scene scene;scene.dynamic=true;scene.duration=2;
    for(int i=0;i<125;i++)
        scene.splats.push_back(trackSplat({(i%5-2)*.04f,((i/5)%5-2)*.04f,(i/25-2)*.04f},{.3f,0,0},1,100));
    for(int i=0;i<400;i++) // Static floor inside the ellipsoid, outnumbering the subject.
        scene.splats.push_back(trackSplat({(i%20-10)*.08f,(i/20-10)*.08f,-.3f},{0,0,0},1,100));
    sl::Node node;node.window.enabled=true;node.window.radius={.5f,.5f,.5f};
    const auto tracked=sl::trackWindow(scene,node,0,2,30);
    check(tracked.completed,"subject over static background tracks");
    near(tracked.keys.back().center.x(),.6f,"static background does not drag the window",.05f);
}
void fileTests(const QString &directory) {
    Fixture fixture;
    const QString source = directory + "/source.ply", output = directory + "/graded.ply";
    write(source, fixture.bytes);
    auto scene = sl::loadPly(source);
    check(scene->splats.size() == 2 && scene->dynamic && scene->rejected == 0, "parse dynamic SH0 PLY");
    check(scene->shDegree==0 && scene->shRest.empty(),"SH0 avoids higher coefficient storage");
    Fixture sh3(45);const QString sh3Path=directory+"/sh3.ply";write(sh3Path,sh3.bytes);
    auto higher=sl::loadPly(sh3Path);check(higher->shDegree==3&&higher->shRest.size()==2,"load complete SH3");
    for(int row=0;row<2;row++)for(int channel=0;channel<3;channel++){
        for(int k=0;k<15;k++)near(higher->shRest[row][channel*16+k],(channel*15+k+1)*.0125f*(row?-1:1),"reordered SH coefficient channel layout");
        near(higher->shRest[row][channel*16+15],0,"SH padding is zero");
    }
    auto neutralReport=sl::exportPly(*higher,sl::Document{},directory+"/neutral-sh3.ply");
    check(neutralReport.analytic==2&&neutralReport.fitted==0,"SH3 neutral export uses analytic path");
    check(read(directory+"/neutral-sh3.ply")==sh3.bytes,"SH3 neutral export preserves all coefficients and metadata");

    auto coefficients=[&](const QByteArray &bytes,int row) {
        sl::sh::Coefficients result{};
        for(int c=0;c<3;c++)for(int k=0;k<16;k++) {
            auto name=k?QString("f_rest_%1").arg(c*15+k-1):QString("f_dc_%1").arg(c);
            result[k][c]=getFloat(bytes,sh3.offset+row*sh3.stride+sh3.fields.indexOf(name)*4);
        }
        return result;
    };
    sl::Document linear;
    sl::ColorSpaceTransform effect;effect.inputGamut=sl::ColorGamut::Rec2020;effect.outputGamut=sl::ColorGamut::ACESAP1;
    linear.nodes[0].cst=effect;linear.nodes[0].mix=.65f;
    auto secondNode=linear.nodes[0];secondNode.cst->inputGamut=sl::ColorGamut::ACESAP1;
    secondNode.cst->outputGamut=sl::ColorGamut::Rec709;secondNode.mix=.4f;
    linear.nodes.push_back(secondNode);
    auto report=sl::exportPly(*higher,linear,directory+"/linear-sh3.ply");
    check(report.analytic==2&&report.fitted==0,"linear CST stack is analytic including node mixes");
    const auto linearBytes=read(directory+"/linear-sh3.ply");
    for(qsizetype i=0;i<linearBytes.size();i++) {
        const auto property=i>=sh3.offset&&i<sh3.offset+2*sh3.stride?sh3.fields[(i-sh3.offset)%sh3.stride/4]:QString();
        if(!property.startsWith("f_dc_")&&!property.startsWith("f_rest_"))check(linearBytes[i]==sh3.bytes[i],"SH3 export preserves every non-SH byte");
    }
    const auto validation=sl::sh::directions(513,.93);
    for(int row=0;row<2;row++)for(const auto &direction:validation)
        near(sl::sh::color(coefficients(linearBytes,row),direction),sl::evaluate(sl::sh::color(coefficients(sh3.bytes,row),direction),{},linear),"analytic CST agrees with live grade at independent directions");
    bool higherChanged=false;
    for(int k=1;k<16;k++)higherChanged|=coefficients(linearBytes,0)[k]!=coefficients(sh3.bytes,0)[k];
    check(higherChanged,"CST updates high SH bands, not just DC");
    auto nonlinear=linear;nonlinear.nodes.resize(1);nonlinear.nodes[0].cst->outputTransfer=sl::TransferFunction::SRGB;
    auto fitted=sl::exportPly(*higher,nonlinear,directory+"/nonlinear-sh3.ply");
    check(fitted.fitted==2&&fitted.analytic==0&&fitted.validated==2,"nonlinear CST is fitted and audited");
    check(std::isfinite(fitted.rmse())&&fitted.rmse()>0,"nonlinear fitting exposes nonzero error");
    const auto fittedBytes=read(directory+"/nonlinear-sh3.ply");double rawSquared=0,fitSquared=0;
    for(int row=0;row<2;row++)for(const auto &direction:validation) {
        auto original=sl::sh::color(coefficients(sh3.bytes,row),direction);
        auto target=sl::evaluate(original,{},nonlinear),actual=sl::sh::color(coefficients(fittedBytes,row),direction);
        rawSquared+=(original-target).lengthSquared();fitSquared+=(actual-target).lengthSquared();
    }
    check(fitSquared<rawSquared*.25,"nonlinear exported SH improves substantially over unconverted SH on held-out directions");
    for(const auto &transfer:sl::transferRegistry()) {
        auto pipeline=nonlinear;pipeline.nodes[0].cst->inputTransfer=sl::TransferFunction(transfer.code);
        pipeline.nodes[0].cst->outputTransfer=sl::TransferFunction::Gamma24;
        pipeline.nodes[0].exposure=.2f;pipeline.nodes.push_back(secondNode);
        sl::sh::Baker prepared(pipeline);
        for(const QVector3D rgb:{QVector3D(-.1f,.2f,.6f),QVector3D(.01f,.03f,.05f)})
            near(prepared.target(rgb),sl::evaluate(rgb,{},pipeline),"prepared CST pipeline matches CPU grading with curves, primary controls, serial nodes and mix");
    }
    auto identity=nonlinear;identity.nodes[0].cst->inputGamut=identity.nodes[0].cst->outputGamut;
    identity.nodes[0].cst->inputTransfer=identity.nodes[0].cst->outputTransfer;
    auto identityReport=sl::exportPly(*higher,identity,directory+"/identity-sh3.ply");
    check(identityReport.fitted==0&&read(directory+"/identity-sh3.ply")==sh3.bytes,"same-space nonlinear CST remains exact identity");
    nonlinear.bypass=true;
    sl::exportPly(*higher,nonlinear,directory+"/bypass-sh3.ply");
    check(read(directory+"/bypass-sh3.ply")==sh3.bytes,"bypass preserves exact source SH bytes");
    nonlinear.bypass=false;nonlinear.nodes[0].enabled=false;
    sl::exportPly(*higher,nonlinear,directory+"/disabled-sh3.ply");
    check(read(directory+"/disabled-sh3.ply")==sh3.bytes,"disabled CST node preserves source bytes");
    linear.nodes[0].window.enabled=true;
    throws([&]{sl::exportPly(*higher,linear,directory+"/window-sh3.ply");},"SH3 Window cannot silently become global");
    check(!QFile::exists(directory+"/window-sh3.ply"),"rejected SH3 Window leaves no output");
    linear.nodes[0].window.enabled=false;
    auto extreme=coefficients(sh3.bytes,0);extreme[0][0]=1e7;
    bool analytic=true;auto bounded=sl::sh::Baker(linear).bake(extreme,analytic);
    check(!analytic&&std::isfinite(bounded[0][0]),"working-range clamp forces projection instead of falsely exact matrix path");
    check(read(sh3Path)==sh3.bytes,"all SH3 exports preserve source file");

    check(scene->properties == fixture.fields && scene->stride == fixture.stride && scene->dataOffset == fixture.offset, "property layout retained");
    const auto &s = scene->splats[0];
    near(QVector3D(s.color[0],s.color[1],s.color[2]), {-.2f,.6f,1.7f}, "SH0 decode is float and unclamped");
    near(s.posTime[3], .25f, "time parsed"); near(s.motionSigma[3], .2f, "time sigma exponentiated");
    near(s.motionSigma[1], -.2f, "motion parsed"); near(s.scaleOpacity[2], .3f, "scale exponentiated");
    near(s.scaleOpacity[3], .75f, "opacity sigmoid"); near(s.rotation[0], 1, "identity quaternion normalized");
    const auto &second = scene->splats[1];
    near(second.rotation[0], std::sqrt(.5f), "nonidentity quaternion scalar normalized");
    near(second.rotation[1], std::sqrt(.5f), "nonidentity quaternion vector normalized");
    near(second.rotation[2], 0, "nonidentity quaternion zero component retained");
    sl::Document doc; doc.nodes[0].exposure = .5f; doc.nodes[0].offset.master = .07f;
    doc.nodes[0].temperature=35;doc.nodes[0].tint=-20;doc.nodes[0].colorBoost=40;
    doc.nodes[0].shadows=15;doc.nodes[0].highlights=-25;doc.nodes[0].hue=30;doc.nodes[0].lumMix=25;
    doc.nodes[0].gain.x=.1f;
    sl::exportPly(*scene, doc, output);
    const auto baked = read(output);
    check(baked.size() == fixture.bytes.size(), "export exact byte length");
    bool colorChanged = false;
    for (qsizetype i = 0; i < baked.size(); ++i) {
        bool colorByte = false;
        if (i >= fixture.offset && i < fixture.offset + 2 * fixture.stride) {
            const auto attribute = (i - fixture.offset) % fixture.stride / 4;
            colorByte = fixture.fields[attribute].startsWith("f_dc_");
        }
        if (!colorByte) check(baked[i] == fixture.bytes[i], "export changes only f_dc bytes, including header and temporal data");
        else colorChanged |= baked[i] != fixture.bytes[i];
    }
    check(colorChanged, "nonneutral export changes color");
    for (int row = 0; row < 2; ++row) {
        const auto &a = scene->splats[row];
        const auto expected = sl::evaluate({a.color[0],a.color[1],a.color[2]}, {}, doc);
        for (int k = 0; k < 3; ++k) {
            const auto offset = fixture.offset + row * fixture.stride + fixture.fields.indexOf(QString("f_dc_%1").arg(k)) * 4;
            near(.5f + sl::ShC0 * getFloat(baked, offset), expected[k], "baked SH0 matches CPU grade");
        }
    }
    check(sl::loadPly(output)->dynamic, "exported temporal asset reloads");
    throws([&] { sl::exportPly(*scene,doc,source); }, "reject source overwrite");
    check(read(source) == fixture.bytes, "source bytes preserved");
    auto cstDocument=doc;
    sl::ColorSpaceTransform cst;
    cst.inputGamut=sl::ColorGamut::Rec2020;
    cst.outputTransfer=sl::TransferFunction::SRGB;
    cstDocument.nodes[0].cst=cst;
    const auto cstPath=directory+"/cst-baked.ply";
    check(sl::canBake(cstDocument),"global Gaussian CST is bakeable");
    sl::exportPly(*scene,cstDocument,cstPath);
    const auto cstScene=sl::loadPly(cstPath);
    for(size_t row=0;row<scene->splats.size();++row) {
        const auto &before=scene->splats[row];const auto &after=cstScene->splats[row];
        const auto expected=sl::evaluate({before.color[0],before.color[1],before.color[2]}, {}, cstDocument);
        near({after.color[0],after.color[1],after.color[2]},expected,"CST baked PLY retains transform");
        check(std::memcmp(before.posTime,after.posTime,sizeof(float)*16)==0,"CST bake preserves geometry motion and opacity");
    }
    doc.nodes[0].window.enabled = true;
    check(!sl::canBake(doc), "active window cannot bake");
    throws([&] { sl::exportPly(*scene,doc,directory + "/window.ply"); }, "window export rejected");
    check(!QFile::exists(directory + "/window.ply"), "rejection leaves no output");
    doc.nodes[0].window.enabled=false;sl::WindowSlot extra;extra.window.enabled=true;doc.nodes[0].extraWindows.push_back(extra);
    throws([&]{sl::exportPly(*scene,doc,directory+"/extra-window.ply");},"additional active window export rejected");
    check(!QFile::exists(directory+"/extra-window.ply"),"additional window export leaves no misleading output");
    doc.nodes[0].extraWindows.clear();doc.nodes[0].window.enabled=true;
    doc.nodes[0].mix = 0; check(sl::canBake(doc), "zero mix window has no bake effect");
    doc.nodes[0].mix = 1; doc.nodes[0].enabled = false; check(sl::canBake(doc), "disabled window node bakeable");
    doc.nodes[0].enabled = true; doc.bypass = true; check(sl::canBake(doc), "bypassed document bakeable");
    Fixture higherSH(true); const QString unsupported = directory + "/higher.ply";
    write(unsupported, higherSH.bytes);
    throws([&] { sl::loadPly(unsupported); }, "reject higher SH explicitly");
    write(directory + "/short.ply", fixture.bytes.left(fixture.offset + fixture.stride));
    throws([&] { sl::loadPly(directory + "/short.ply"); }, "reject truncated payload");
    auto ascii = fixture.bytes; ascii.replace("binary_little_endian", "ascii");
    write(directory + "/ascii.ply", ascii);
    throws([&] { sl::loadPly(directory + "/ascii.ply"); }, "reject unsupported format");
}
}
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        QTemporaryDir temp;
        check(temp.isValid(), "temporary fixture directory");
        colorTests(); primariesTests(); extremeColorTests(); windowTests(); windowShapeTests(); outwardFeatherTests(); multiWindowTests(); documentTests(); windowAnimationTests(); trackingTests(); shapeTrackingTests(); trackingProgressTests(); relayRotationTests(); backgroundTests(); fileTests(temp.path());
        std::cout << "PASS: " << assertions << " core assertions\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "FAIL after " << assertions << " assertions: " << error.what() << '\n';
        return 1;
    }
}
