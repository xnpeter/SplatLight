#include "selection.h"
#include "model.h"
#include <QFile>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQuaternion>
#include <QUuid>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <cstring>
#include <stdexcept>
namespace sl {
namespace { void bad(const QString &s){throw std::runtime_error(s.toStdString());} }
QString newIdentity(){return QUuid::createUuid().toString(QUuid::WithoutBraces);}
QString alphaOperationName(AlphaOperation op){return QStringList{"Intersect","Union","Subtract","Xor","Multiply"}.value(int(op));}
float combineAlpha(float a,float b,AlphaOperation op){switch(op){case AlphaOperation::Union:return std::max(a,b);case AlphaOperation::Subtract:return std::max(0.f,a-b);case AlphaOperation::Xor:return std::abs(a-b);case AlphaOperation::Multiply:return a*b;default:return std::min(a,b);}}
QJsonObject SmartSelection::json()const {
    QJsonArray a;for(auto p:prompts)a.append(QJsonObject{{"gaussian",double(p.gaussian)},{"positive",p.positive},{"time",p.time}});
    return {{"id",id},{"featureId",featureId},{"threshold",threshold},{"softness",softness},{"scale",scale},{"prompts",a},{"strokes",strokes}};
}
SmartSelection SmartSelection::fromJson(const QJsonObject &o){
    SmartSelection s;s.id=o["id"].toString();s.featureId=o["featureId"].toString();
    auto value=[&](const char*k,float d,float lo,float hi){double v=o.value(k).toDouble(d);if(!std::isfinite(v)||v<lo||v>hi)bad("Invalid selection parameter.");return float(v);};
    s.threshold=value("threshold",.7f,-1,1);s.softness=value("softness",.08f,0,1);s.scale=value("scale",.5f,0,1);
    if(o.contains("prompts")&&!o["prompts"].isArray())bad("Invalid selection prompts.");
    const auto a=o["prompts"].toArray();if(a.size()>256)bad("A selection supports at most 256 prompts.");
    for(auto v:a){if(!v.isObject())bad("Invalid selection prompt.");auto p=v.toObject();if(p.contains("positive")&&!p["positive"].isBool())bad("Invalid prompt operation.");double i=p["gaussian"].toDouble(-1),t=p["time"].toDouble(-1);if(i<0||i>=16777216||i!=std::floor(i)||!std::isfinite(t)||t<0)bad("Invalid selection prompt.");s.prompts.push_back({quint32(i),p["positive"].toBool(true),float(t)});}
    if(o.contains("strokes")&&!o["strokes"].isArray())bad("Invalid selection strokes.");
    s.strokes=o["strokes"].toArray();if(s.strokes.size()>256)bad("Too many strokes.");
    for(auto v:s.strokes){auto stroke=v.toObject();auto points=stroke["points"].toArray();
        if(!v.isObject()||!stroke["camera"].isObject()||!stroke["positive"].isBool()||!stroke["time"].isDouble()||stroke["time"].toDouble()<0||points.empty()||points.size()>2048)bad("Invalid stroke.");
        for(auto p:points){auto xy=p.toArray();if(xy.size()!=2)bad("Invalid stroke point.");for(auto x:xy)if(!x.isDouble()||x.toDouble()<0||x.toDouble()>1)bad("Invalid stroke coordinate.");}
    }
    if(s.id.isEmpty()||s.featureId.isEmpty())bad("Selection is missing its analysis identity.");return s;
}
QString selectionQueryKey(const SmartSelection &s){
    auto o=s.json();o.remove("strokes");
    return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(o).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256).toHex());
}
QJsonObject SelectionResult::json()const{
    if(!weights||weights->empty()||weights->size()>16777216||queryKey.size()!=64||assetHash.isEmpty())bad("Invalid saved selection.");
    QByteArray bytes(qsizetype(weights->size()*4),Qt::Uninitialized);
    for(size_t i=0;i<weights->size();i++){float x=(*weights)[i];if(!std::isfinite(x)||x<0||x>1)bad("Invalid saved mask weight.");quint32 bits;std::memcpy(&bits,&x,4);qToLittleEndian(bits,bytes.data()+i*4);}
    return {{"query",queryKey},{"asset_sha256",assetHash},{"count",double(weights->size())},{"encoding","zlib-f32le"},{"data",QString::fromLatin1(qCompress(bytes).toBase64())}};
}
SelectionResult SelectionResult::fromJson(const QJsonObject &o){
    SelectionResult r;r.queryKey=o["query"].toString();r.assetHash=o["asset_sha256"].toString();double count=o["count"].toDouble();
    if(r.queryKey.size()!=64||r.assetHash.isEmpty()||count<1||count>16777216||count!=std::floor(count)||o["encoding"]!="zlib-f32le"||!o["data"].isString())bad("Invalid saved selection header.");
    auto packed=QByteArray::fromBase64(o["data"].toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
    if(packed.size()<4||qFromBigEndian<quint32>(packed.constData())!=quint64(count)*4)bad("Invalid saved selection size.");
    auto bytes=qUncompress(packed);if(bytes.size()!=qsizetype(count)*4)bad("Corrupt saved selection.");
    auto weights=std::make_shared<std::vector<float>>(size_t(count));
    for(size_t i=0;i<weights->size();i++){quint32 bits=qFromLittleEndian<quint32>(bytes.constData()+i*4);float x;std::memcpy(&x,&bits,4);if(!std::isfinite(x)||x<0||x>1)bad("Invalid saved mask weight.");(*weights)[i]=x;}r.weights=weights;return r;
}
bool SelectionResult::matches(const Scene &scene,const SmartSelection &s)const{return assetHash==scene.assetHash&&weights&&weights->size()==scene.splats.size()&&queryKey==selectionQueryKey(s);}
std::vector<float> resolveSelection(const Scene &scene,const SmartSelection &s,const std::function<bool()> &cancel){
    for(auto &r:scene.savedSelections)if(r.matches(scene,s))return *r.weights;
    if(!scene.features||scene.features->id!=s.featureId)bad("需要此素材的分析才能修改选区；已保存的选区仍可恢复。");
    return scene.features->query(s,cancel);
}
std::vector<SelectionResult> captureSelections(const Scene &scene,const Document &doc){
    std::vector<SelectionResult> out;
    for(auto &n:doc.nodes)if(n.selection){auto key=selectionQueryKey(*n.selection);if(std::any_of(out.begin(),out.end(),[&](auto &r){return r.queryKey==key;}))continue;
        out.push_back({key,scene.assetHash,std::make_shared<const std::vector<float>>(resolveSelection(scene,*n.selection,{}))});}
    return out;
}
std::shared_ptr<const FeatureField> FeatureField::load(const QString &path,const Scene &scene){
    QFile f(path);if(!f.open(QIODevice::ReadOnly))bad(f.errorString());
    if(f.read(8)!="SLFEAT01")bad("Not a SplatLight feature field.");
    auto size=f.read(4);if(size.size()!=4)bad("Truncated feature header.");
    quint32 n=qFromLittleEndian<quint32>(size.constData());if(n>1024*1024)bad("Feature header too large.");
    auto raw=f.read(n);QJsonParseError err;auto doc=QJsonDocument::fromJson(raw,&err);if(raw.size()!=n||err.error!=QJsonParseError::NoError||!doc.isObject())bad("Invalid feature header.");
    auto h=doc.object();auto r=std::make_shared<FeatureField>();r->path=QFileInfo(path).absoluteFilePath();r->id=h["id"].toString();r->assetHash=h["asset_sha256"].toString();r->method=h["method"].toString();r->dynamic=h["dynamic"].toBool();r->count=h["count"].toInt();r->dimensions=h["dimensions"].toInt();r->gateCount=h["gate_count"].toInt();r->provenance=h;
    if(r->id.isEmpty()||r->assetHash.isEmpty()||r->assetHash!=scene.assetHash||r->count!=scene.splats.size()||r->dynamic!=scene.dynamic)bad("Analysis does not match this exact PLY (SHA-256 / vertex order / time model).");
    if(r->dimensions<1||r->dimensions>64||r->gateCount<0||r->gateCount>256)bad("Unsupported feature dimensions.");
    quint64 floats=quint64(r->count)*(r->dimensions+1)+quint64(r->gateCount)*r->dimensions;
    if(quint64(f.size()-f.pos())!=floats*4)bad("Truncated or oversized feature payload.");
    auto read=[&](std::vector<float>&v,size_t count,bool unit){v.resize(count);for(size_t base=0;base<count;base+=262144){auto len=std::min(size_t(262144),count-base);auto b=f.read(qint64(len*4));if(b.size()!=qint64(len*4))bad("Feature read interrupted.");for(size_t j=0;j<len;j++){quint32 bits=qFromLittleEndian<quint32>(b.constData()+j*4);float x;std::memcpy(&x,&bits,4);if(!std::isfinite(x)||(unit&&(x<0||x>1)))bad("Invalid feature payload.");v[base+j]=x;}}};
    read(r->features,size_t(r->count)*r->dimensions,false);read(r->support,r->count,true);read(r->scaleGates,size_t(r->gateCount)*r->dimensions,true);return r;
}
std::vector<float> FeatureField::query(const SmartSelection &s,const std::function<bool()> &cancel)const {
    if(dimensions<1||dimensions>64||features.size()!=size_t(count)*dimensions||support.size()!=count||gateCount<0||scaleGates.size()!=size_t(gateCount)*dimensions)bad("Invalid feature field dimensions.");
    if(!std::isfinite(s.scale)||s.scale<0||s.scale>1||!std::isfinite(s.threshold)||!std::isfinite(s.softness)||s.softness<0)bad("Invalid selection query.");
    if(s.featureId!=id)bad("Selection belongs to a different analysis.");
    std::vector<float> out(count,0),g(dimensions,1),seed;
    if(gateCount){float at=s.scale*(gateCount-1);int a=int(at),b=std::min(a+1,gateCount-1);for(unsigned d=0;d<dimensions;d++)g[d]=std::lerp(scaleGates[a*dimensions+d],scaleGates[b*dimensions+d],at-a);}
    for(auto p:s.prompts){if(p.gaussian>=count)bad("Prompt index exceeds feature count.");double norm=0;for(unsigned d=0;d<dimensions;d++){float x=features[size_t(p.gaussian)*dimensions+d]*g[d];seed.push_back(x);norm+=double(x)*x;}norm=std::sqrt(norm);for(unsigned d=0;d<dimensions;d++)seed[seed.size()-dimensions+d]/=std::max(norm,1e-12);}
    auto membership=[&](float cosine){if(s.softness<=0)return cosine>=s.threshold?1.f:0.f;float x=std::clamp((cosine-s.threshold)/s.softness+.5f,0.f,1.f);return x*x*(3-2*x);};
    for(unsigned i=0;i<count;i++){
        if((i%4096)==0&&cancel&&cancel())return {};
        if(support[i]<=0)continue;double norm=0;float v[64];for(unsigned d=0;d<dimensions;d++){v[d]=features[size_t(i)*dimensions+d]*g[d];norm+=double(v[d])*v[d];}norm=std::sqrt(norm);if(norm<1e-12)continue;
        float pos=0,neg=0;for(size_t k=0;k<s.prompts.size();k++){auto p=s.prompts[k];if(support[p.gaussian]<=0)continue;double dot=0;for(unsigned d=0;d<dimensions;d++)dot+=v[d]*seed[k*dimensions+d];float w=membership(float(dot/norm));if(p.positive)pos=std::max(pos,w);else neg=std::max(neg,w);}out[i]=std::max(0.f,pos-neg);
    }return out;
}
std::vector<int> alphaOrder(const Document &d){
    if(d.nodes.size()>16)bad("At most 16 alpha nodes are supported.");
    QHash<QString,int> ids;for(int i=0;i<int(d.nodes.size());i++){auto id=d.nodes[i].id;if(id.isEmpty()||ids.contains(id))bad("Duplicate or missing node identity.");ids[id]=i;}
    std::vector<int> state(d.nodes.size()),order;
    std::function<void(int)> visit=[&](int i){if(state[i]==1)bad("Alpha connections cannot contain a cycle.");if(state[i]==2)return;state[i]=1;QSet<QString> seen;for(auto id:d.nodes[i].alphaInputs){if(!ids.contains(id)||seen.contains(id))bad("Dangling or duplicate alpha input.");seen.insert(id);visit(ids[id]);}state[i]=2;order.push_back(i);};
    for(int i=0;i<int(d.nodes.size());i++)visit(i);return order;
}
bool hasAlphaGraph(const Document&d){for(auto &n:d.nodes)if(n.selection||!n.alphaInputs.empty()||n.alphaInvert||n.maskOnly)return true;return false;}
std::array<float,16> evaluateAlpha(const Document&d,QVector3D p,const std::array<float,16>&weights){
    std::array<float,16> a{};std::array<bool,16> valid{};auto order=alphaOrder(d);
    for(int i:order){auto &n=d.nodes[i];valid[i]=!n.selection||weights[i]>=0;bool local=n.selection.has_value()||n.hasEnabledWindow();float w=n.windowWeight(d.time,p);if(n.selection)w*=weights[i];
        for(auto id:n.alphaInputs){int j=0;while(d.nodes[j].id!=id)j++;valid[i]=valid[i]&&valid[j];if(!local){w=a[j];local=true;}else w=combineAlpha(w,a[j],n.alphaOperation);}a[i]=valid[i]?(n.alphaInvert?1-w:w):0;
    }return a;
}
std::optional<PickResult> pickGaussian(const Scene&s,const Camera&c,QSize viewport,QPointF pixel,float time,float maxSigma){
    if(viewport.isEmpty())return {};auto view=c.view();float fy=viewport.height()*.5f/std::tan(c.fov*std::numbers::pi_v<float>/360),fx=fy;
    struct Hit{quint32 i;float depth,alpha;};std::vector<Hit> hits;
    for(quint32 i=0;i<s.splats.size();i++){const auto &g=s.splats[i];float dt=time-g.posTime[3],u=dt/g.motionSigma[3],alpha=g.scaleOpacity[3]*std::exp(-.5f*u*u);if(alpha<.01f)continue;
        QVector3D p=view.map(QVector3D(g.posTime[0]+dt*g.motionSigma[0],g.posTime[1]+dt*g.motionSigma[1],g.posTime[2]+dt*g.motionSigma[2]));if(p.z()>-.05f)continue;
        auto rot=QQuaternion(g.rotation[0],g.rotation[1],g.rotation[2],g.rotation[3]).toRotationMatrix();QVector3D jx(fx/-p.z(),0,fx*p.x()/(p.z()*p.z())),jy(0,fy/-p.z(),fy*p.y()/(p.z()*p.z()));float a=.3f,b=0,cc=.3f;
        for(int k=0;k<3;k++){auto axis=view.mapVector(QVector3D(rot(0,k),rot(1,k),rot(2,k))*g.scaleOpacity[k]);float x=QVector3D::dotProduct(jx,axis),y=QVector3D::dotProduct(jy,axis);a+=x*x;b+=x*y;cc+=y*y;}
        float l1=.5f*(a+cc)+std::sqrt(.25f*(a-cc)*(a-cc)+b*b);if(maxSigma>0&&l1>std::pow(viewport.height()*maxSigma,2))continue;
        float dx=pixel.x()-(viewport.width()*.5f+fx*p.x()/-p.z()),dy=(viewport.height()*.5f-fy*p.y()/-p.z())-pixel.y();float r=(cc*dx*dx-2*b*dx*dy+a*dy*dy)/(a*cc-b*b);if(r>9)continue;
        alpha*=std::exp(-.5f*r);if(alpha>=.002f)hits.push_back({i,-p.z(),alpha});
    }
    std::stable_sort(hits.begin(),hits.end(),[](auto a,auto b){return a.depth==b.depth?a.i>b.i:a.depth<b.depth;});float transmission=1,best=0;std::optional<PickResult> result;
    for(auto h:hits){float w=transmission*h.alpha;if(w>best){best=w;result=PickResult{h.i,w};}transmission*=1-h.alpha;if(transmission<.0001f)break;}return result;
}
}
