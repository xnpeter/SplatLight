#include "../src/model.h"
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
    Fixture(bool higherSH = false) {
        if (higherSH) fields << "f_rest_0";
        bytes = "ply\nformat binary_little_endian 1.0\ncomment test fixture\nelement vertex 2\n";
        for (const auto &field : fields) bytes += "property float32 " + field.toUtf8() + '\n';
        bytes += "end_header\n";
        offset = bytes.size();
        stride = fields.size() * 4;
        for (int row = 0; row < 2; ++row) {
            for (const auto &field : fields) {
                float v = 0;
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
void documentTests() {
    sl::Document doc;
    doc.nodes.resize(3);
    doc.selected = 2; doc.time = 1.75f; doc.bypass = true; doc.mask = true; doc.guides = false;
    auto &n = doc.nodes[2];
    n.name = QString::fromUtf8("肤色 • Warm"); n.enabled = false;
    n.lift = {.1f,.2f,-.1f}; n.gamma = {-.2f,.3f,.1f};
    n.gain = {.3f,-.4f,.2f}; n.offset = {-.1f,.2f,-.3f};
    n.exposure = 1.25f; n.contrast = 1.3f; n.pivot = .3f; n.saturation = .4f; n.mix = .7f;
    n.window.enabled = true; n.window.inverted = true; n.window.center = {1,2,3};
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
    node.window.enabled=true;node.window.feather=.3f;node.window.inverted=true;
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
    doc.nodes[0].window.enabled = true;
    check(!sl::canBake(doc), "active window cannot bake");
    throws([&] { sl::exportPly(*scene,doc,directory + "/window.ply"); }, "window export rejected");
    check(!QFile::exists(directory + "/window.ply"), "rejection leaves no output");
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
        colorTests(); extremeColorTests(); windowTests(); documentTests(); windowAnimationTests(); trackingTests(); relayRotationTests(); backgroundTests(); fileTests(temp.path());
        std::cout << "PASS: " << assertions << " core assertions\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "FAIL after " << assertions << " assertions: " << error.what() << '\n';
        return 1;
    }
}
