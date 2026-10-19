#include <QCryptographicHash>
#include "model.h"
#include "shbake.h"
#include <future>
#include <thread>
#include <QSet>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QtEndian>
#include <QQuaternion>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace sl {
static QJsonArray arr(QVector3D v) {return {v.x(),v.y(),v.z()};}
static QVector3D vec(QJsonValue v, QVector3D fallback={}) {
    auto a=v.toArray(); if(a.size()!=3) return fallback;
    return {float(a[0].toDouble()),float(a[1].toDouble()),float(a[2].toDouble())};
}
static float number(const QJsonObject &o,const char *k,float d,float lo,float hi) {
    double n=o.value(k).toDouble(d); return std::isfinite(n)?std::clamp(float(n),lo,hi):d;
}
static void fail(QString s) {throw std::runtime_error(s.toStdString());}
QMatrix4x4 Camera::view() const {QMatrix4x4 m;m.lookAt(eye,target,up);return m;}
QJsonObject Camera::json() const {return {{"eye",arr(eye)},{"target",arr(target)},{"up",arr(up)},{"fov",fov}};}
Camera Camera::fromJson(const QJsonObject &o) {
    Camera c;c.eye=vec(o["eye"],c.eye);c.target=vec(o["target"],c.target);c.up=vec(o["up"],c.up);
    c.fov=number(o,"fov",50,10,100);
    if((c.eye-c.target).length()<.001f || QVector3D::crossProduct(c.eye-c.target,c.up).length()<.001f) return Camera{};
    return c;
}
QVector3D Wheel::value() const {
    // Opponent axes, with zero Rec.709-weighted luminance; master is independent.
    QVector3D v(x, -.5f*x+.8660254f*y, -.5f*x-.8660254f*y);
    float y709=QVector3D::dotProduct(v,{.2126f,.7152f,.0722f});
    return v-QVector3D(y709,y709,y709)+QVector3D(master,master,master);
}
QMatrix4x4 Window::localToWorld() const {
    QMatrix4x4 m;m.translate(center);m.rotate(QQuaternion::fromEulerAngles(rotation));
    m.scale(std::max(.001f,radius.x()),std::max(.001f,radius.y()),std::max(.001f,radius.z()));return m;
}
QMatrix4x4 Window::worldToLocal() const {return localToWorld().inverted();}
float Window::normalizedDistance(QVector3D p) const {
    switch(shape) {
    case WindowShape::Box:return std::max({std::abs(p.x()),std::abs(p.y()),std::abs(p.z())});
    case WindowShape::Cylinder:return std::max(std::sqrt(p.x()*p.x()+p.y()*p.y()),std::abs(p.z()));
    case WindowShape::Ellipsoid:default:return p.length();
    }
}
float Window::distance(QVector3D p) const {return normalizedDistance(worldToLocal().map(p));}
float Window::weight(QVector3D p) const {
    if(!enabled) return 1;
    float d=distance(p);
    float x=std::clamp((1+featherOut-d)/std::max(.0001f,feather+featherOut),0.f,1.f);
    float w=x*x*(3-2*x);return inverted?1-w:w;
}
static QJsonArray wheel(const Wheel &w) {return {w.x,w.y,w.master};}
static Wheel fromWheel(QJsonValue v) {
    auto a=v.toArray();if(a.size()!=3)return {};
    auto safe=[](QJsonValue x){return float(std::clamp(x.toDouble(0),-4.,4.));};
    return {safe(a[0]),safe(a[1]),safe(a[2])};
}
int Node::windowCount() const {return 1+int(extraWindows.size());}
Window &Node::activeWindow() {
    const int index=std::clamp(selectedWindow,0,windowCount()-1);return index?extraWindows[index-1].window:window;
}
const Window &Node::activeWindow() const {
    const int index=std::clamp(selectedWindow,0,windowCount()-1);return index?extraWindows[index-1].window:window;
}
std::vector<WindowKey> &Node::activeWindowKeys() {
    const int index=std::clamp(selectedWindow,0,windowCount()-1);return index?extraWindows[index-1].keys:windowKeys;
}
const std::vector<WindowKey> &Node::activeWindowKeys() const {
    const int index=std::clamp(selectedWindow,0,windowCount()-1);return index?extraWindows[index-1].keys:windowKeys;
}
Window Node::windowAt(float time,int index) const {
    index=std::clamp(index<0?selectedWindow:index,0,windowCount()-1);
    Window result=index?extraWindows[index-1].window:window;
    const auto &keys=index?extraWindows[index-1].keys:windowKeys;
    if(keys.empty() || !std::isfinite(time))return result;
    auto upper=std::upper_bound(keys.begin(),keys.end(),time,
        [](float t,const WindowKey &key){return t<key.time;});
    const auto &a=upper==keys.begin()?keys.front():*(upper-1);
    const auto &b=upper==keys.end()?keys.back():*upper;
    float u=b.time>a.time?std::clamp((time-a.time)/(b.time-a.time),0.f,1.f):0;
    result.center=a.center*(1-u)+b.center*u;
    result.radius=a.radius*(1-u)+b.radius*u;
    result.rotation=QQuaternion::slerp(QQuaternion::fromEulerAngles(a.rotation),
        QQuaternion::fromEulerAngles(b.rotation),u).toEulerAngles();
    return result;
}
bool Node::hasEnabledWindow() const {
    if(window.enabled)return true;
    return std::any_of(extraWindows.begin(),extraWindows.end(),[](const WindowSlot &slot){return slot.window.enabled;});
}
float Node::windowWeight(float time,QVector3D position) const {
    float weight=0;bool enabled=false;
    for(int i=0;i<windowCount();++i) {
        const auto w=windowAt(time,i);if(!w.enabled)continue;
        enabled=true;weight=std::max(weight,w.weight(position));
    }
    return enabled?weight:1;
}
void Node::setWindowKey(float time) {
    if(!std::isfinite(time))return;
    removeWindowKey(time,1e-4f);
    const auto &w=activeWindow();auto &keys=activeWindowKeys();
    WindowKey key{time,w.center,w.radius,w.rotation};
    auto it=std::lower_bound(keys.begin(),keys.end(),time,
        [](const WindowKey &k,float t){return k.time<t;});
    keys.insert(it,key);
}
bool Node::removeWindowKey(float time,float tolerance) {
    auto &keys=activeWindowKeys();const auto previous=keys.size();
    std::erase_if(keys,[=](const WindowKey &k){return std::abs(k.time-time)<=std::max(0.f,tolerance);});
    return previous!=keys.size();
}
static QJsonObject windowJson(const Window &window) {
    const QString shape=window.shape==WindowShape::Box?"box":window.shape==WindowShape::Cylinder?"cylinder":"ellipsoid";
    return {{"enabled",window.enabled},{"inverted",window.inverted},{"shape",shape},
        {"center",arr(window.center)},{"radius",arr(window.radius)},{"rotation",arr(window.rotation)},
        {"feather",window.feather},{"featherOut",window.featherOut}};
}
static QJsonArray windowKeysJson(const std::vector<WindowKey> &keys) {
    QJsonArray result;
    for(const auto &key:keys)result.append(QJsonObject{{"time",key.time},{"center",arr(key.center)},
        {"radius",arr(key.radius)},{"rotation",arr(key.rotation)}});
    return result;
}
QJsonObject Node::json() const {
    QJsonArray extras;
    for(const auto &slot:extraWindows)extras.append(QJsonObject{{"window",windowJson(slot.window)},{"windowKeys",windowKeysJson(slot.keys)}});
    QJsonObject result={{"name",name},{"enabled",enabled},{"lift",wheel(lift)},{"gamma",wheel(gamma)},
        {"gain",wheel(gain)},{"offset",wheel(offset)},{"exposure",exposure},{"contrast",contrast},
        {"pivot",pivot},{"saturation",saturation},{"mix",mix},{"windowKeys",windowKeysJson(windowKeys)},
        {"temperature",temperature},{"tint",tint},{"colorBoost",colorBoost},
        {"shadows",shadows},{"highlights",highlights},{"hue",hue},{"lumMix",lumMix},
        {"window",windowJson(window)},{"extraWindows",extras},{"selectedWindow",selectedWindow}};
    if(cst)result.insert("cst",cstToJson(*cst));
    result["id"]=id;result["alphaInputs"]=QJsonArray::fromStringList(alphaInputs);result["alphaOperation"]=int(alphaOperation);result["alphaInvert"]=alphaInvert;result["maskOnly"]=maskOnly;if(selection)result["selection"]=selection->json();
    return result;
}
static WindowSlot windowSlotFromJson(const QJsonObject &o) {
    Node n;
    auto w=o["window"].toObject();n.window.enabled=w["enabled"].toBool();n.window.inverted=w["inverted"].toBool();
    const QString shape=w["shape"].toString();
    n.window.shape=shape=="box"?WindowShape::Box:shape=="cylinder"?WindowShape::Cylinder:WindowShape::Ellipsoid;
    n.window.center=vec(w["center"]);n.window.radius=vec(w["radius"],{1,1,1});n.window.rotation=vec(w["rotation"]);
    for(int i=0;i<3;i++)n.window.radius[i]=std::clamp(n.window.radius[i],.001f,10000.f);
    n.window.feather=number(w,"feather",.25f,0,1);
    n.window.featherOut=number(w,"featherOut",0,0,1);
    const Window base=n.window;
    for(const auto &value:o["windowKeys"].toArray()) {
        auto k=value.toObject();
        if(!k["time"].isDouble() || !std::isfinite(k["time"].toDouble()))continue;
        n.window.center=vec(k["center"],base.center);
        n.window.radius=vec(k["radius"],base.radius);
        n.window.rotation=vec(k["rotation"],base.rotation);
        bool valid=true;
        for(int axis=0;axis<3;axis++) {
            valid=valid && std::isfinite(n.window.center[axis]) && std::isfinite(n.window.radius[axis]) && std::isfinite(n.window.rotation[axis]);
            n.window.radius[axis]=std::clamp(n.window.radius[axis],.001f,10000.f);
        }
        if(valid)n.setWindowKey(float(k["time"].toDouble()));
    }
    n.window=base;
    return {n.window,std::move(n.windowKeys)};
}
Node Node::fromJson(const QJsonObject &o) {
    Node n;n.id=o["id"].toString("legacy");
    if(o.contains("id")&&(!o["id"].isString()||n.id.isEmpty()))fail("Invalid node identity.");
    if(o.contains("alphaInputs")&&!o["alphaInputs"].isArray())fail("Invalid alpha inputs.");
    for(auto v:o["alphaInputs"].toArray()){if(!v.isString()||v.toString().isEmpty())fail("Invalid alpha input identity.");n.alphaInputs.append(v.toString());}
    for(auto key:{"alphaInvert","maskOnly"})if(o.contains(key)&&!o[key].isBool())fail("Invalid alpha state.");
    int op=o["alphaOperation"].toInt();if(op<0||op>4||(o.contains("alphaOperation")&&(!o["alphaOperation"].isDouble()||o["alphaOperation"].toDouble()!=op)))fail("Invalid alpha operation.");n.alphaOperation=AlphaOperation(op);n.alphaInvert=o["alphaInvert"].toBool();n.maskOnly=o["maskOnly"].toBool();
    if(o.contains("selection"))n.selection=SmartSelection::fromJson(o["selection"].toObject());
    n.name=o["name"].toString("Primary");n.enabled=o["enabled"].toBool(true);
    if(o.contains("cst")) {
        ColorSpaceTransform effect;QString error;
        if(!o["cst"].isObject() || !cstFromJson(o["cst"].toObject(),&effect,&error))
            fail(error.isEmpty()?"Invalid CST effect.":error);
        n.cst=effect;
    }
    n.lift=fromWheel(o["lift"]);n.gamma=fromWheel(o["gamma"]);n.gain=fromWheel(o["gain"]);n.offset=fromWheel(o["offset"]);
    n.exposure=number(o,"exposure",0,-8,8);n.contrast=number(o,"contrast",1,0,3);
    n.pivot=number(o,"pivot",.18f,.01f,1);n.saturation=number(o,"saturation",1,0,3);n.mix=number(o,"mix",1,0,1);
    n.temperature=number(o,"temperature",0,-100,100);n.tint=number(o,"tint",0,-100,100);
    n.colorBoost=number(o,"colorBoost",0,-100,100);n.shadows=number(o,"shadows",0,-100,100);
    n.highlights=number(o,"highlights",0,-100,100);n.hue=number(o,"hue",0,-180,180);n.lumMix=number(o,"lumMix",100,0,100);
    auto first=windowSlotFromJson(o);n.window=first.window;n.windowKeys=std::move(first.keys);
    const auto extras=o["extraWindows"].toArray();
    if(extras.size()>=MaxWindows)fail("A node supports at most 8 Windows.");
    for(const auto &value:extras)n.extraWindows.push_back(windowSlotFromJson(value.toObject()));
    n.selectedWindow=std::clamp(o["selectedWindow"].toInt(),0,n.windowCount()-1);
    return n;
}
QJsonObject Document::json() const {
    QJsonArray a;for(auto &n:nodes)a.append(n.json());
    return {{"nodes",a},{"selected",selected},{"bypass",bypass},{"mask",mask},{"guides",guides},{"time",time}};
}
Document Document::fromJson(const QJsonObject &o) {
    Document d;d.nodes.clear();auto a=o["nodes"].toArray();
    if(a.size()>MaxNodes)fail("This prototype supports at most 16 serial nodes.");
    for(auto v:a){auto n=Node::fromJson(v.toObject());if(!v.toObject().contains("id"))n.id=QString("legacy-%1").arg(d.nodes.size());d.nodes.push_back(n);}
    if(d.nodes.empty())d.nodes.push_back(Node{});
    d.selected=std::clamp(o["selected"].toInt(),0,int(d.nodes.size())-1);
    d.bypass=o["bypass"].toBool();d.mask=o["mask"].toBool();d.guides=o["guides"].toBool(true);
    d.time=number(o,"time",0,0,100000);alphaOrder(d);return d;
}
static QVector3D gradeLGG(QVector3D c,QVector3D l,QVector3D g,QVector3D gain,QVector3D off) {
    for(int k=0;k<3;k++) {
        float x=c[k]*std::exp2(gain[k]) + l[k]*(1-c[k]);
        c[k]=(x==0?0:std::copysign(std::exp2(std::min(std::log2(std::max(std::abs(x),1e-30f))*std::exp2(-g[k]),std::log2(60000.f))),x))+off[k];
    }
    return c;
}
QVector3D grade(QVector3D c,const Node &n) {
    const QVector3D luma(.2126f,.7152f,.0722f);
    auto gray=[](float value){return QVector3D(value,value,value);};
    for(int k=0;k<3;k++)c[k]=std::clamp(c[k],-60000.f,60000.f);
    if(n.temperature!=0 || n.tint!=0) {
        QVector3D gains(std::exp2(n.temperature*.0025f+n.tint*.00125f),std::exp2(-n.tint*.0025f),
                        std::exp2(-n.temperature*.0025f+n.tint*.00125f));
        gains/=QVector3D::dotProduct(gains,luma);c*=gains;
    }
    c*=std::exp2(n.exposure);
    const QVector3D input=c;
    c=gradeLGG(input,n.lift.value(),n.gamma.value(),n.gain.value(),n.offset.value());
    if(n.lumMix<100) {
        const QVector3D masters=gradeLGG(input,gray(n.lift.master),gray(n.gamma.master),gray(n.gain.master),gray(n.offset.master));
        c+=gray((QVector3D::dotProduct(masters,luma)-QVector3D::dotProduct(c,luma))*(1-n.lumMix*.01f));
    }
    for(int k=0;k<3;k++)c[k]=(c[k]-n.pivot)*n.contrast+n.pivot;
    float y=QVector3D::dotProduct(c,luma);
    if(n.shadows!=0 || n.highlights!=0) {
        auto smooth=[](float lo,float hi,float value){const float x=std::clamp((value-lo)/(hi-lo),0.f,1.f);return x*x*(3-2*x);};
        const float positiveY=std::max(0.f,y);
        c*=std::exp2(2*(n.shadows*.01f*(1-smooth(0,.5f,positiveY))+n.highlights*.01f*smooth(.5f,1,positiveY)));
        y=QVector3D::dotProduct(c,luma);
    }
    QVector3D chroma=c-gray(y);
    if(n.hue!=0) {
        const float angle=n.hue*.017453292519943295f;
        chroma=chroma*std::cos(angle)+QVector3D::crossProduct(luma.normalized(),chroma)*std::sin(angle);
    }
    float saturation=n.saturation;
    if(n.colorBoost!=0)saturation*=1+n.colorBoost*.01f*(1-std::clamp(chroma.length()/std::max(std::abs(y),.0001f),0.f,1.f));
    c=gray(y)+chroma*saturation;
    for(int k=0;k<3;k++)c[k]=std::clamp(c[k],-60000.f,60000.f);
    if(n.cst && n.cst->enabled)c=transformColor(c,*n.cst);
    return c;
}
QVector3D evaluate(QVector3D c,QVector3D p,const Document &d) {
    if(!hasAlphaGraph(d)){if(d.bypass)return c;for(auto &n:d.nodes)if(n.enabled){float w=n.mix*n.windowWeight(d.time,p);if(w>0)c=c*(1-w)+grade(c,n)*w;}return c;}
    std::array<float,16> missing;missing.fill(-1);return evaluateWithSelections(c,p,d,missing);
}
QVector3D evaluateWithSelections(QVector3D c,QVector3D p,const Document&d,const std::array<float,16>&weights){
    if(d.bypass)return c;auto alpha=evaluateAlpha(d,p,weights);
    for(size_t i=0;i<d.nodes.size();i++){const auto &n=d.nodes[i];if(n.enabled&&!n.maskOnly){float w=n.mix*alpha[i];if(w>0)c=c*(1-w)+grade(c,n)*w;}}return c;
}
namespace {
struct TrackPoint {QVector3D position, velocity; float time, sigma, opacity, halfLife;};
float temporalAlpha(const TrackPoint &p,float t) {const float u=(t-p.time)/p.sigma;return p.opacity*std::exp(-.5f*u*u);}
float kernel(float distance) {if(distance>=1)return 0;const float u=1-distance*distance;return u*u;}
void jacobi(double a[4][4],double v[4][4],double eigen[4]) {
    for(int i=0;i<4;i++)for(int j=0;j<4;j++)v[i][j]=i==j;
    for(int sweep=0;sweep<60;sweep++) {
        double off=0;for(int p=0;p<4;p++)for(int q=p+1;q<4;q++)off+=a[p][q]*a[p][q];
        if(off<1e-24)break;
        for(int p=0;p<4;p++)for(int q=p+1;q<4;q++) {
            if(std::abs(a[p][q])<1e-300)continue;
            const double theta=(a[q][q]-a[p][p])/(2*a[p][q]);
            const double t=(theta>=0?1:-1)/(std::abs(theta)+std::sqrt(theta*theta+1)),c=1/std::sqrt(t*t+1),s=t*c;
            for(int k=0;k<4;k++){const double kp=a[k][p],kq=a[k][q];a[k][p]=c*kp-s*kq;a[k][q]=s*kp+c*kq;}
            for(int k=0;k<4;k++){const double pk=a[p][k],qk=a[q][k];a[p][k]=c*pk-s*qk;a[q][k]=s*pk+c*qk;}
            for(int k=0;k<4;k++){const double kp=v[k][p],kq=v[k][q];v[k][p]=c*kp-s*kq;v[k][q]=s*kp+c*kq;}
        }
    }
    for(int i=0;i<4;i++)eigen[i]=a[i][i];
}
// Horn's closed-form absolute orientation. S[a][b] = sum w * p'_a * q'_b.
bool bestRotation(const double S[3][3],QQuaternion &rotation) {
    const double xx=S[0][0],xy=S[0][1],xz=S[0][2],yx=S[1][0],yy=S[1][1],yz=S[1][2],zx=S[2][0],zy=S[2][1],zz=S[2][2];
    double N[4][4]={{xx+yy+zz,yz-zy,zx-xz,xy-yx},{yz-zy,xx-yy-zz,xy+yx,zx+xz},{zx-xz,xy+yx,-xx+yy-zz,yz+zy},{xy-yx,zx+xz,yz+zy,-xx-yy+zz}};
    double V[4][4],eigen[4];jacobi(N,V,eigen);
    int best=0;for(int i=1;i<4;i++)if(eigen[i]>eigen[best])best=i;
    double second=-1e300;for(int i=0;i<4;i++)if(i!=best)second=std::max(second,eigen[i]);
    if(!(eigen[best]>0) || eigen[best]-second<=.05*eigen[best])return false;
    rotation=QQuaternion(float(V[0][best]),float(V[1][best]),float(V[2][best]),float(V[3][best])).normalized();
    if(rotation.scalar()<0)rotation=-rotation;
    return true;
}
struct Similarity {
    QQuaternion rotation;
    float scale=1;
    QVector3D translation;
    QVector3D apply(QVector3D p) const {return rotation.rotatedVector(p)*scale+translation;}
    Similarity then(const Similarity &next) const { // next ∘ this
        return {(next.rotation*rotation).normalized(),next.scale*scale,next.rotation.rotatedVector(translation)*next.scale+next.translation};
    }
    Similarity inverse() const {
        const auto r=rotation.inverted();return {r,1/scale,-r.rotatedVector(translation)/scale};
    }
};
struct Pair {QVector3D from, to; float weight;};
// Weighted least-squares similarity from `from` to `to`; rotation and scale are optional.
Similarity fitSimilarity(const std::vector<Pair> &pairs,const std::vector<float> &robust,bool rotation,bool scale) {
    double total=0;QVector3D a,b;
    for(size_t i=0;i<pairs.size();i++){const double w=pairs[i].weight*robust[i];total+=w;a+=pairs[i].from*float(w);b+=pairs[i].to*float(w);}
    Similarity result;if(total<=0)return result;a/=float(total);b/=float(total);
    double S[3][3]={},spreadA=0,spreadB=0;
    for(size_t i=0;i<pairs.size();i++){
        const double w=pairs[i].weight*robust[i];const QVector3D p=pairs[i].from-a,q=pairs[i].to-b;
        for(int r=0;r<3;r++)for(int c=0;c<3;c++)S[r][c]+=w*p[r]*q[c];
        spreadA+=w*p.lengthSquared();spreadB+=w*q.lengthSquared();
    }
    QQuaternion q;if(rotation && bestRotation(S,q))result.rotation=q;
    if(scale && spreadA>1e-12)result.scale=float(std::sqrt(spreadB/spreadA));
    result.translation=b-result.rotation.rotatedVector(a)*result.scale;
    return result;
}
float angleDegrees(const QQuaternion &q) {return 2*std::acos(std::clamp(std::abs(q.normalized().scalar()),0.f,1.f))*57.29578f;}
// Dense uniform grid over the search box for fixed-radius nearest-neighbour queries.
struct Grid {
    QVector3D origin; float cell=1; int n[3]{1,1,1};
    std::vector<int> start, items;
    const std::vector<QVector3D> *points=nullptr;
    void build(const std::vector<QVector3D> &p,QVector3D center,float reach,float radius) {
        points=&p;cell=std::max(radius,2*reach/64);origin=center-QVector3D(reach,reach,reach);
        for(int k=0;k<3;k++)n[k]=std::max(1,int(std::ceil(2*reach/cell)));
        const size_t cells=size_t(n[0])*n[1]*n[2];start.assign(cells+1,0);items.assign(p.size(),-1);
        std::vector<int> index(p.size(),-1);
        for(size_t i=0;i<p.size();i++){int c=cellOf(p[i]);index[i]=c;if(c>=0)start[c+1]++;}
        for(size_t c=0;c<cells;c++)start[c+1]+=start[c];
        std::vector<int> fill(start.begin(),start.end()-1);
        for(size_t i=0;i<p.size();i++)if(index[i]>=0)items[fill[index[i]]++]=int(i);
    }
    int cellOf(QVector3D p) const {
        int c[3];for(int k=0;k<3;k++){c[k]=int(std::floor((p[k]-origin[k])/cell));if(c[k]<0||c[k]>=n[k])return -1;}
        return (c[2]*n[1]+c[1])*n[0]+c[0];
    }
    int nearest(QVector3D p,float radius,float &distance) const {
        int best=-1;float best2=radius*radius;int c[3];
        for(int k=0;k<3;k++)c[k]=int(std::floor((p[k]-origin[k])/cell));
        for(int z=c[2]-1;z<=c[2]+1;z++)for(int y=c[1]-1;y<=c[1]+1;y++)for(int x=c[0]-1;x<=c[0]+1;x++){
            if(x<0||y<0||z<0||x>=n[0]||y>=n[1]||z>=n[2])continue;const int cellIndex=(z*n[1]+y)*n[0]+x;
            for(int j=start[cellIndex];j<start[cellIndex+1];j++){const float d2=((*points)[items[j]]-p).lengthSquared();if(d2<best2){best2=d2;best=items[j];}}
        }
        distance=std::sqrt(best2);return best;
    }
};
}
TrackResult trackWindow(const Scene &scene,const Node &node,float start,float end,float fps,
                        const std::function<bool()> &cancel,TrackOptions options,
                        const std::function<void(const TrackProgress &)> &progress) {
    TrackResult result;
    auto finish=[&]() {
        std::sort(result.keys.begin(),result.keys.end(),[](const WindowKey &a,const WindowKey &b){return a.time<b.time;});
        return std::move(result);
    };
    auto cancelled=[&]{return cancel && cancel();};
    auto stopped=[&](QString why){result.message=why;return finish();};
    if(!scene.dynamic)return stopped("Motion tracking requires a dynamic Gaussian asset.");
    if(!std::isfinite(start) || !std::isfinite(end) || !std::isfinite(fps) || fps<1 || fps>240
        || std::abs(end-start)*fps>100000 || start<0 || end<0)
        return stopped("Invalid tracking range or frame rate (1–240 fps, at most 100,000 frames).");
    const Window initial=node.windowAt(start);
    if(!initial.enabled || scene.splats.empty())return stopped("Enable a 3D Window over the subject first.");
    const QString cancelMessage="Tracking cancelled; partial keys retained.";
    // Each Gaussian is visible only near its own time; precompute that support once so every
    // frame rejects most of the scene with a single comparison.
    std::vector<TrackPoint> points;points.reserve(scene.splats.size());
    for(size_t i=0;i<scene.splats.size();i++) {
        if((i&65535)==0 && cancelled())return stopped(cancelMessage);
        const auto &s=scene.splats[i];const float sigma=s.motionSigma[3],opacity=s.scaleOpacity[3];
        if(!(sigma>0) || !(opacity>.02f))continue;
        const QVector3D position(s.posTime[0],s.posTime[1],s.posTime[2]),velocity(s.motionSigma[0],s.motionSigma[1],s.motionSigma[2]);
        if(!std::isfinite(position.lengthSquared()) || !std::isfinite(velocity.lengthSquared()) || !std::isfinite(s.posTime[3]))continue;
        points.push_back({position,velocity,s.posTime[3],sigma,opacity,sigma*std::sqrt(2*std::log(opacity/.02f))});
    }
    const float radius=std::min({initial.radius.x(),initial.radius.y(),initial.radius.z()});
    auto enclosingRadius=[&](QVector3D r) {
        switch(initial.shape) {
        case WindowShape::Box:return r.length();
        case WindowShape::Cylinder:{const float xy=std::max(r.x(),r.y());return std::sqrt(xy*xy+r.z()*r.z());}
        case WindowShape::Ellipsoid:default:return std::max({r.x(),r.y(),r.z()});
        }
    };
    float maxRadius=enclosingRadius(initial.radius);
    for(const auto &key:node.activeWindowKeys())maxRadius=std::max(maxRadius,enclosingRadius(key.radius));
    if(!std::isfinite(radius) || radius<.001f)return stopped("The Window radius is invalid.");
    // Matching radius for template registration, and velocity tolerance (1.2 radii per second).
    float match=.15f*radius;const float reach=1.25f*maxRadius+.5f*radius;
    // FreeTimeGS represents even static surfaces with short-lived Gaussians that slide while they
    // fade, so integrating per-Gaussian velocity drifts. Velocity only predicts; the pose is then
    // registered to a fixed template of the subject (drift-free), re-anchored only when it decays.
    struct Template {std::vector<QVector3D> position;std::vector<float> weight;QVector3D center;QQuaternion rotation;QVector3D radius;};
    Template reference;
    Similarity pose, lastDelta; // pose: template frame -> current world
    std::vector<QVector3D> current;std::vector<float> currentAlpha;std::vector<Pair> identity;
    auto capture=[&](const Window &w)->bool {
        Template t;t.center=w.center;t.rotation=QQuaternion::fromEulerAngles(w.rotation);t.radius=w.radius;
        const QMatrix4x4 local=w.worldToLocal();
        for(size_t i=0;i<current.size();i++){const float k=kernel(w.normalizedDistance(local.map(current[i])));if(k>0){t.position.push_back(current[i]);t.weight.push_back(currentAlpha[i]*k);}}
        // Bounded template size keeps registration cost independent of scene density.
        if(t.position.size()>4000){const size_t stride=(t.position.size()+3999)/4000;size_t j=0;for(size_t i=0;i<t.position.size();i+=stride,j++){t.position[j]=t.position[i];t.weight[j]=t.weight[i];}t.position.resize(j);t.weight.resize(j);}
        double total=0;for(float x:t.weight)total+=x;
        if(t.position.size()<8 || total<.5)return false;
        // Sparse subjects (a few hundred large Gaussians) need a matching radius tied to their
        // spacing rather than to the Window size.
        std::vector<float> spacing;const size_t probe=std::max<size_t>(1,t.position.size()/300);
        for(size_t i=0;i<t.position.size();i+=probe){float best=1e30f;for(size_t j=0;j<current.size();j++){const float d=(current[j]-t.position[i]).lengthSquared();if(d>1e-12f&&d<best)best=d;}if(best<1e30f)spacing.push_back(std::sqrt(best));}
        if(!spacing.empty()){std::nth_element(spacing.begin(),spacing.begin()+spacing.size()/2,spacing.end());match=std::clamp(2*spacing[spacing.size()/2],.15f*radius,.5f*radius);}
        reference=std::move(t);pose={};return true;
    };
    auto windowAt=[&](float t){
        Window w=initial;const Window authored=node.windowAt(t);w.inverted=false;
        w.center=pose.apply(reference.center);
        w.rotation=options.rotation?(pose.rotation*reference.rotation).normalized().toEulerAngles():authored.rotation;
        w.radius=options.scale?reference.radius*pose.scale:authored.radius;
        return w;
    };
    auto gather=[&](float now,float next,QVector3D center)->bool {
        current.clear();currentAlpha.clear();identity.clear();const float reach2=(reach+.25f*radius)*(reach+.25f*radius);
        for(size_t i=0;i<points.size();i++) {
            if((i&65535)==0 && cancelled())return false;
            const auto &p=points[i];const float a=now-p.time,b=next-p.time;
            const bool aliveNow=std::abs(a)<=p.halfLife,aliveNext=std::abs(b)<=p.halfLife;
            if(!aliveNext)continue;
            const QVector3D later=p.position+p.velocity*b;
            if((later-center).lengthSquared()>reach2)continue;
            const float alphaNext=temporalAlpha(p,next);current.push_back(later);currentAlpha.push_back(alphaNext);
            if(aliveNow && next!=now)identity.push_back({p.position+p.velocity*a,later,std::sqrt(temporalAlpha(p,now)*alphaNext)});
        }
        return true;
    };
    // Robust ICP of the template against the current frame, starting from `guess`.
    auto registerFrame=[&](Similarity guess,double &inliers,double &residual)->Similarity {
        Grid grid;grid.build(current,guess.apply(reference.center),reach+.5f*radius,match);
        std::vector<Pair> pairs;std::vector<float> robust;residual=1e30;
        for(int iteration=0;iteration<8;iteration++) {
            pairs.clear();double total=0,in=0;
            for(size_t j=0;j<reference.position.size();j++){
                total+=reference.weight[j];float distance;const int hit=grid.nearest(guess.apply(reference.position[j]),match,distance);
                if(hit<0)continue;const float r=distance/(.5f*match);pairs.push_back({reference.position[j],current[hit],reference.weight[j]*currentAlpha[hit]/(1+r*r)});if(r<1)in+=reference.weight[j];
            }
            inliers=total>0?in/total:0;
            if(pairs.size()<12)break;
            robust.assign(pairs.size(),1);
            const auto step=fitSimilarity(pairs,robust,options.rotation,options.scale);
            double error=0,weight=0;for(auto &p:pairs){error+=p.weight*(p.to-step.apply(p.from)).lengthSquared();weight+=p.weight;}
            residual=weight>0?error/weight:1e30;
            const bool converged=(step.translation-guess.translation).length()<1e-4f*radius && angleDegrees(step.rotation*guess.rotation.inverted())<.01f;
            guess=step;if(converged)break;
        }
        return guess;
    };
    if(!gather(start,start,initial.center))return stopped(cancelMessage);
    if(!capture(initial))return stopped("Tracking stopped: the Window covers too few visible Gaussians.");
    float time=start;
    const int steps=int(std::ceil(std::abs(end-start)*fps));
    const float direction=end>=start?1.f:-1.f;
    int coasting=0;bool haveDelta=false;
    auto publish=[&]{if(progress)progress({result.keys.back(),start,end,int(result.keys.size()),steps+1});};
    result.keys.push_back({time,initial.center,windowAt(time).radius,windowAt(time).rotation});
    publish();
    if(cancelled())return stopped(cancelMessage);
    for(int frame=1;frame<=steps;frame++) {
        if(cancelled())return stopped(cancelMessage);
        const float next=frame==steps?end:start+direction*frame/fps, dt=next-time;
        const Window before=windowAt(time);
        if(!gather(time,next,before.center))return stopped(cancelMessage);
        // 1. Predict from the same Gaussians in both frames (relayed every frame), robustly.
        Similarity delta;bool predicted=false;
        if(identity.size()>=8) {
            const float tolerance=std::max(1.2f*radius*std::abs(dt),1e-6f);
            const QMatrix4x4 local=before.worldToLocal();std::vector<Pair> pairs;
            for(auto &p:identity){const float k=kernel(before.normalizedDistance(local.map(p.from)));if(k>0)pairs.push_back({p.from,p.to,p.weight*k});}
            if(pairs.size()>=8) {
                std::vector<float> robust(pairs.size(),1);double inliers=0;
                for(int iteration=0;iteration<4;iteration++){
                    delta=fitSimilarity(pairs,robust,options.rotation,options.scale);double total=0,in=0;
                    for(size_t i=0;i<pairs.size();i++){const float r=(pairs[i].to-delta.apply(pairs[i].from)).length()/tolerance;robust[i]=1/(1+r*r);total+=pairs[i].weight;if(r<1)in+=pairs[i].weight;}
                    inliers=total>0?in/total:0;
                }
                predicted=inliers>=.55;
            }
        }
        if(!predicted)delta=haveDelta?lastDelta:Similarity{};
        const Similarity guess=pose.then(delta);
        // 2. Correct: register the subject template, which does not accumulate drift.
        // Two hypotheses, the velocity prediction and holding still; keep the lower residual.
        double inliers=0,residual=0,holdInliers=0,holdResidual=0;Similarity refined=registerFrame(guess,inliers,residual);
        {const Similarity hold=registerFrame(pose,holdInliers,holdResidual);if(holdInliers>=.3 && (inliers<.3 || holdResidual<residual)){refined=hold;inliers=holdInliers;}}
        const Similarity previousPose=pose;
        if(inliers>=.3) {
            coasting=0;pose=refined;
        }else {
            if(++coasting>5)return stopped(QString("Tracking stopped at %1 s: subject lost (%2% of the template matched).").arg(next,0,'f',3).arg(int(inliers*100)));
            pose=guess;
        }
        // Per-frame rotation/scale limits reject spurious jumps from a few mismatched Gaussians.
        const float frames=std::max(1.f,std::abs(dt)*fps);
        const QQuaternion turn=pose.rotation*previousPose.rotation.inverted();const float angle=angleDegrees(turn);
        if(angle>4*frames){const auto limited=QQuaternion::slerp(QQuaternion(),turn,4*frames/angle);const QVector3D pivot=pose.apply(reference.center);pose.rotation=(limited*previousPose.rotation).normalized();pose.translation+=pivot-pose.apply(reference.center);}
        pose.scale=std::clamp(pose.scale,previousPose.scale*(1-.03f*frames),previousPose.scale*(1+.03f*frames));
        time=next;
        const Window after=windowAt(time);
        const float moved=(after.center-before.center).length();
        if(!std::isfinite(moved) || moved>.25f*radius*frames)
            return stopped(QString("Tracking stopped at %1 s: excessive local motion.").arg(time,0,'f',3));
        lastDelta=previousPose.inverse().then(pose);haveDelta=true;
        result.keys.push_back({time,after.center,after.radius,after.rotation});
        publish();
        // Gradual appearance change: re-anchor the template on the current, still-matched pose.
        if(inliers>=.3 && inliers<.5)capture(after);
        if(cancelled())return stopped(cancelMessage);
    }
    result.completed=true;
    result.message=QString("3D Gaussian tracking completed: %1 keys. Verify the trajectory; no AI or optical flow was used.").arg(result.keys.size());
    return finish();
}
std::shared_ptr<Scene> loadPly(const QString &path) {
    QFile f(path);if(!f.open(QIODevice::ReadOnly))fail(f.errorString());
    if(f.readLine().trimmed()!="ply")fail("Not a PLY file.");
    QCryptographicHash hash(QCryptographicHash::Sha256);auto headerStart=f.pos();f.seek(0);hash.addData(&f);f.seek(headerStart);
    auto s=std::make_shared<Scene>();s->path=QFileInfo(path).absoluteFilePath();s->assetHash=QString::fromLatin1(hash.result().toHex());
    qint64 count=0;bool vertex=false,ended=false,little=false;int lines=0;QJsonObject headerMetadata;
    while(!f.atEnd() && ++lines<10000) {
        auto line=f.readLine().trimmed();auto parts=line.simplified().split(' ');
        if(line=="end_header"){ended=true;break;}
        if(parts.value(0)=="comment" && (parts.value(1)=="source_fps" || parts.value(1)=="clip_seconds"))headerMetadata[QString::fromLatin1(parts[1])]=parts.value(2).toDouble();
        if(parts.value(0)=="format")little=parts.value(1)=="binary_little_endian";
        if(parts.value(0)=="element") {
            if(parts.value(1)!="vertex" && parts.value(2).toLongLong()>0)fail("Only vertex-only PLY is supported.");
            vertex=parts.value(1)=="vertex";if(vertex)count=parts.value(2).toLongLong();
        }
        if(vertex && parts.value(0)=="property") {
            if(parts.size()!=3 || (parts[1]!="float" && parts[1]!="float32"))fail("PLY vertex attributes must be float32.");
            s->properties<<QString::fromLatin1(parts[2]);
        }
    }
    if(!ended || !little || count<=0 || count>16777216)fail("Supported: binary little-endian float32 PLY, 1–16,777,216 Gaussians.");
    const int restCount=s->properties.filter("f_rest_").size();
    if(restCount!=0 && restCount!=45)fail("Supported SH degrees: 0 or complete degree 3 (45 higher coefficients).");
    s->shDegree=restCount?3:0;
    if(QSet<QString>(s->properties.begin(),s->properties.end()).size()!=s->properties.size())fail("Duplicate PLY properties.");
    auto prop=[&](const QString &k){int i=s->properties.indexOf(k);if(i<0)fail("Missing PLY property: "+k);return i;};
    int px=prop("x"),py=prop("y"),pz=prop("z"),dc[3],sc[3],rot[4],op=prop("opacity");
    for(int k=0;k<3;k++){dc[k]=prop(QString("f_dc_%1").arg(k));sc[k]=prop(QString("scale_%1").arg(k));}
    for(int k=0;k<4;k++)rot[k]=prop(QString("rot_%1").arg(k));
    s->dynamic=s->properties.contains("t");int t=-1,ts=-1,motion[3]={};
    if(s->dynamic){t=prop("t");ts=prop("t_scale");for(int k=0;k<3;k++)motion[k]=prop(QString("motion_%1").arg(k));}
    s->dataOffset=f.pos();s->stride=s->properties.size()*4;
    if(s->stride<=0 || s->stride>4096 || f.size()-s->dataOffset<count*s->stride)fail("Truncated or invalid PLY payload.");
    int rest[45];if(restCount)for(int k=0;k<45;k++)rest[k]=prop(QString("f_rest_%1").arg(k));
    s->splats.resize(size_t(count));if(restCount)s->shRest.resize(size_t(count));
    for(qint64 base=0;base<count;base+=16384) {
        qint64 n=std::min(qint64(16384),count-base);auto data=f.read(n*s->stride);
        if(data.size()!=n*s->stride)fail("PLY read interrupted.");
        for(int j=0;j<n;j++) {
            const char *p=data.constData()+j*s->stride;
            auto get=[&](int k){quint32 u=qFromLittleEndian<quint32>(p+k*4);float x;std::memcpy(&x,&u,4);return x;};
            auto &a=s->splats[base+j];bool valid=true;
            a.posTime[0]=get(px);a.posTime[1]=get(py);a.posTime[2]=get(pz);a.posTime[3]=s->dynamic?get(t):0;
            a.motionSigma[3]=s->dynamic?std::exp(std::clamp(get(ts),-20.f,20.f)):1e10f;
            a.scaleOpacity[3]=1/(1+std::exp(-get(op)));
            for(int k=0;k<3;k++){a.motionSigma[k]=s->dynamic?get(motion[k]):0;a.scaleOpacity[k]=std::exp(std::clamp(get(sc[k]),-20.f,12.f));a.color[k]=.5f+ShC0*get(dc[k]);}
            a.color[3]=1;float norm=0;
            for(int k=0;k<4;k++){a.rotation[k]=get(rot[k]);norm+=a.rotation[k]*a.rotation[k];}
            if(norm<1e-12f) {a.rotation[0]=1;for(int k=1;k<4;k++)a.rotation[k]=0;}
            else {for(auto &v:a.rotation)v/=std::sqrt(norm);}
            for(int k=0;k<20;k++)if(!std::isfinite(reinterpret_cast<const float*>(&a)[k]))valid=false;
            if(restCount){auto &sh=s->shRest[base+j];for(int c=0;c<3;c++)for(int k=0;k<15;k++){float v=get(rest[c*15+k]);sh[c*16+k]=v;if(!std::isfinite(v))valid=false;}if(!valid)sh={};}
            if(!valid){a={};a.rotation[0]=1;a.motionSigma[3]=1;++s->rejected;}
        }
    }
    QFile side(QFileInfo(path).absolutePath()+"/"+QFileInfo(path).completeBaseName()+".4dv.json");
    QJsonObject metadata=headerMetadata;if(side.open(QIODevice::ReadOnly))metadata=QJsonDocument::fromJson(side.readAll()).object();
    s->fps=number(metadata,"source_fps",30,1,240);s->duration=number(metadata,"clip_seconds",s->dynamic?number(headerMetadata,"clip_seconds",10,0,86400):0,0,86400);
    if(metadata.contains("view"))s->camera=Camera::fromJson(metadata["view"].toObject());
    else {
        QVector3D mean;double total=0;for(size_t i=0;i<s->splats.size();i+=97){auto &a=s->splats[i];float w=a.scaleOpacity[3];mean+=QVector3D(a.posTime[0],a.posTime[1],a.posTime[2])*w;total+=w;}
        if(total>0)mean/=total;s->camera.target=mean;s->camera.eye=mean+QVector3D(5,0,1);
    }
    return s;
}
std::shared_ptr<Scene> demoScene() {
    auto s=std::make_shared<Scene>();s->dynamic=true;s->duration=8;s->camera.eye={5,-7,3};s->camera.target={0,0,0};
    for(int i=0;i<130;i++)for(int j=0;j<80;j++) {
        float u=i/129.f,v=j/79.f;Splat a{};
        a.posTime[0]=(u-.5f)*4;a.posTime[1]=.15f*std::sin(u*15);a.posTime[2]=(v-.5f)*2.5f;
        a.posTime[3]=4;a.motionSigma[0]=.035f*std::sin(v*6);a.motionSigma[3]=100;
        a.scaleOpacity[0]=a.scaleOpacity[1]=a.scaleOpacity[2]=.024f;a.scaleOpacity[3]=.95f;a.rotation[0]=1;
        a.color[0]=.05f+.9f*u;a.color[1]=.05f+.85f*v;a.color[2]=.2f+.5f*(1-u);a.color[3]=1;s->splats.push_back(a);
    }return s;
}
bool canBake(const Document &d) {
    if(d.bypass)return true;if(hasAlphaGraph(d))return false;for(auto &n:d.nodes)if(n.enabled && n.mix>0 && n.hasEnabledWindow())return false;return true;
}
double ExportReport::rmse() const {return channels?std::sqrt(squaredError/channels):0;}
QJsonObject ExportReport::json() const {
    return {{"analytic_gaussians",double(analytic)},{"fitted_gaussians",double(fitted)},
        {"validated_gaussians",double(validated)},{"rgb_rmse",rmse()},{"rgb_max_error",maxError},
        {"fit_directions",128},{"validation_directions",257},
        {"metric","sampled Gaussian signed RGB, not rendered pixels; no maximum-error guarantee"}};
}
ExportReport exportPly(const Scene &s,const Document &d,const QString &path,const std::function<void(float)> &progress) {
    if(s.rejected>0)fail("This scene contains invalid source records. Repair them before baking.");
    if(!canBake(d))fail("Window effects depend on time. Save the project instead; PLY bake supports global nodes only.");
    if(s.path.isEmpty())fail("Demo scene cannot be exported.");
    if(QFileInfo(s.path).canonicalFilePath()==QFileInfo(path).canonicalFilePath())fail("Choose a new PLY filename; the source is preserved.");
    QFile in(s.path);if(!in.open(QIODevice::ReadOnly))fail(in.errorString());
    QSaveFile out(path);if(!out.open(QIODevice::WriteOnly))fail(out.errorString());
    auto write=[&](const QByteArray &b){if(out.write(b)!=b.size())fail(out.errorString());};
    write(in.read(s.dataOffset));int dc[3];for(int k=0;k<3;k++)dc[k]=s.properties.indexOf(QString("f_dc_%1").arg(k));
    ExportReport report;
    std::optional<sh::Baker> baker;
    std::vector<sh::Basis> validation;
    int offsets[16][3]{};
    if(s.shDegree==3) {
        baker.emplace(d);validation=sh::directions(257,.731);
        for(int c=0;c<3;c++) {
            offsets[0][c]=dc[c]*4;
            for(int k=1;k<16;k++)offsets[k][c]=s.properties.indexOf(QString("f_rest_%1").arg(c*15+k-1))*4;
        }
    }
    const size_t auditStep=std::max(size_t(1),(s.splats.size()+1023)/1024);
    for(size_t base=0;base<s.splats.size();base+=16384) {
        auto n=std::min(size_t(16384),s.splats.size()-base);auto bytes=in.read(qint64(n)*s.stride);
        if(bytes.size()!=qint64(n)*s.stride)fail("Source changed or was truncated.");
        if(baker) {
            // Disjoint raw byte ranges; all futures complete before the buffer is written.
            char *raw=bytes.data();
            const size_t workers=std::min(size_t(8),size_t(std::max(1u,std::thread::hardware_concurrency())));
            std::vector<std::future<ExportReport>> jobs;
            for(size_t worker=0;worker<workers;worker++)jobs.push_back(std::async(std::launch::async,[&,worker] {
                ExportReport part;
                for(size_t j=n*worker/workers;j<n*(worker+1)/workers;j++) {
                    char *record=raw+j*s.stride;sh::Coefficients source{};
                    for(int k=0;k<16;k++)for(int c=0;c<3;c++) {
                        quint32 u=qFromLittleEndian<quint32>(record+offsets[k][c]);float v;std::memcpy(&v,&u,4);
                        if(!std::isfinite(v))fail("Source contains non-finite SH coefficients.");
                        source[k][c]=v;
                    }
                    bool analytic=false;auto result=baker->bake(source,analytic);
                    if(analytic)++part.analytic;else ++part.fitted;
                    if((base+j)%auditStep==0) {
                        ++part.validated;
                        for(const auto &direction:validation) {
                            const auto actual=sh::color(result,direction),target=baker->target(sh::color(source,direction));
                            for(int c=0;c<3;c++) {
                                const double error=std::abs(double(actual[c])-target[c]);
                                part.squaredError+=error*error;part.maxError=std::max(part.maxError,error);++part.channels;
                            }
                        }
                    }
                    for(int k=0;k<16;k++)for(int c=0;c<3;c++) {
                        float v=float(result[k][c]);if(!std::isfinite(v))fail("Grade produced non-finite SH coefficients.");
                        quint32 u;std::memcpy(&u,&v,4);qToLittleEndian(u,record+offsets[k][c]);
                    }
                }
                return part;
            }));
            for(auto &job:jobs) {
                const auto part=job.get();report.analytic+=part.analytic;report.fitted+=part.fitted;
                report.validated+=part.validated;report.channels+=part.channels;
                report.squaredError+=part.squaredError;report.maxError=std::max(report.maxError,part.maxError);
            }
        } else for(size_t j=0;j<n;j++) {
            const auto &a=s.splats[base+j];auto c=evaluate({a.color[0],a.color[1],a.color[2]}, {},d);
            for(int k=0;k<3;k++){float x=(c[k]-.5f)/ShC0;if(!std::isfinite(x))fail("Grade produced non-finite color.");quint32 u;std::memcpy(&u,&x,4);qToLittleEndian(u,bytes.data()+j*s.stride+dc[k]*4);}
        }
        write(bytes);
        if(progress)progress(float(base+n)/s.splats.size());
    }
    // Preserve any trailing metadata bytes.
    while(!in.atEnd())write(in.read(1024*1024));if(!out.commit())fail(out.errorString());
    return report;
}
}
