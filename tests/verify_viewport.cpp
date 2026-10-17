#include "viewport.h"
#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <vector>
#include <optional>

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    if(argc<3)return 2;
    const bool gradeOnly=app.arguments().contains("--grade-only");
    sl::Document doc;
    sl::Node n;n.exposure=.4f;n.window.enabled=true;n.window.radius={1,1,1};
    doc.nodes.push_back(n);
    Viewport view;view.document=&doc;view.resize(960,540);view.setFixedColorBufferSize(960,540);
    auto scene=sl::loadPly(QString::fromLocal8Bit(argv[1]));view.setScene(scene);
    n.window.center=view.camera.target;doc.nodes[1]=n;
    QString output=QString::fromLocal8Bit(argv[2]);
    QJsonArray comparisons;
    QJsonArray windowComparisons,gradeComparisons;
    QImage cpu,reference,gradedImage;
    struct GradeCase {sl::Node node;QVector3D input;QString name;bool recover;float time=0;bool bypass=false;float recoveryExposure=-3;};
    std::vector<GradeCase> gradeCases;
    const std::array<QVector3D,3> gradeInputs{{{.2f,.45f,.75f},{.8f,.82f,.85f},{2.f,-.35f,.7f}}};
    auto addGrade=[&](QString name,const sl::Node &node){
        for(size_t i=0;i<gradeInputs.size();++i)gradeCases.push_back({node,gradeInputs[i],name+QString("_rgb%1").arg(i),i==2});
    };
    addGrade("neutral",sl::Node{});
    for(const auto &transfer:sl::transferRegistry()) {
        sl::Node effect;auto &cst=effect.cst.emplace();
        cst.inputGamut=sl::ColorGamut::Rec2020;cst.outputGamut=sl::ColorGamut::Rec709;
        cst.inputTransfer=sl::TransferFunction(transfer.code);cst.outputTransfer=sl::TransferFunction::SRGB;
        addGrade(QString("cst_transfer_%1").arg(transfer.code),effect);
        for(int sign:{-1,1})gradeCases.push_back({effect,{60000.f*sign,-60000.f*sign,0},
            QString("cst_extreme_%1_%2").arg(transfer.code).arg(sign),true,0,false,-18});
        // Exercise every output encoder separately. D60 -> D65 also verifies
        // chromatic adaptation on the real GPU rather than only CPU matrices.
        cst.inputGamut=sl::ColorGamut::ACESAP1;
        cst.inputTransfer=sl::TransferFunction::Linear;
        cst.outputTransfer=sl::TransferFunction(transfer.code);
        addGrade(QString("cst_output_transfer_%1").arg(transfer.code),effect);
    }
    sl::Node identityLog;identityLog.cst.emplace().inputTransfer=sl::TransferFunction::ARRIlogC3;
    identityLog.cst->outputTransfer=sl::TransferFunction::ARRIlogC3;addGrade("cst_exact_log_identity",identityLog);
    sl::Node effect;effect.cst.emplace().outputTransfer=sl::TransferFunction::SRGB;
    effect.exposure=.4f;effect.mix=.37f;addGrade("cst_primary_partial_mix",effect);
    gradeCases.push_back({effect,{.2f,.45f,.75f},"cst_global_bypass",false,0,true});
    effect.cst->enabled=false;addGrade("cst_effect_disabled",effect);
    effect.cst->enabled=true;effect.enabled=false;addGrade("cst_node_disabled",effect);
    effect.enabled=true;effect.window.enabled=true;effect.window.center={100,0,0};addGrade("cst_window_outside",effect);
    effect.window.center={0,0,0};effect.window.radius={100,100,100};addGrade("cst_window_inside",effect);
    for(auto field:std::array<std::pair<const char *,float sl::Node::*>,6>{{
        {"temperature",&sl::Node::temperature},{"tint",&sl::Node::tint},{"colorBoost",&sl::Node::colorBoost},
        {"shadows",&sl::Node::shadows},{"highlights",&sl::Node::highlights},{"hue",&sl::Node::hue}}})
        for(float value:{-60.f,60.f}){sl::Node node;node.*(field.second)=value;addGrade(QString::fromLatin1(field.first)+QString::number(value),node);}
    for(float mix:{0.f,50.f,100.f}){
        sl::Node node;node.lumMix=mix;node.lift.master=.03f;node.gamma.master=.06f;node.gain.master=-.1f;
        node.offset.master=.04f;node.gamma.x=.2f;node.gamma.y=-.13f;node.gain.x=.15f;
        addGrade("lumMix"+QString::number(mix),node);
    }
    sl::Node combined;combined.temperature=35;combined.tint=-20;combined.colorBoost=45;combined.shadows=25;
    combined.highlights=-30;combined.hue=38;combined.lumMix=35;combined.gamma.x=.1f;
    combined.gamma.master=.05f;combined.gain.master=-.1f;combined.exposure=.2f;combined.contrast=1.1f;
    combined.pivot=.25f;combined.saturation=.9f;addGrade("combined",combined);
    for(int count:{2,8}){
        sl::Node node;node.exposure=1;node.window.enabled=true;node.window.center={100,0,0};
        for(int i=1;i<count;++i){sl::WindowSlot slot;slot.window.enabled=true;slot.window.center=i==count-1?QVector3D(0,0,0):QVector3D(100,0,0);node.extraWindows.push_back(slot);}
        addGrade(QString("union_%1_windows").arg(count),node);
        node.extraWindows.back().window.inverted=true;addGrade(QString("union_%1_inverted").arg(count),node);
        node.window.enabled=false;node.extraWindows.back().window.inverted=false;
        addGrade(QString("union_%1_disabled_primary").arg(count),node);
    }
    sl::Node animated;animated.exposure=1;animated.window.enabled=true;animated.window.center={100,0,0};
    sl::WindowSlot slot;slot.window.enabled=true;slot.window.center={100,0,0};
    slot.keys={{0,{100,0,0},{1,1,1},{}},{1,{0,0,0},{1,1,1},{}}};animated.extraWindows.push_back(slot);
    animated.selectedWindow=1;gradeCases.push_back({animated,{.2f,.45f,.75f},"union_animated_extra_only",false,1.f});
    size_t gradeCase=0;QVector3D expectedGrade;
    auto syntheticScene=[](QVector3D color){
        auto result=std::make_shared<sl::Scene>();
        result->camera.eye={0,0,5};result->camera.target={0,0,0};result->camera.up={0,1,0};
        sl::Splat splat{};splat.motionSigma[3]=100;
        splat.scaleOpacity[0]=splat.scaleOpacity[1]=splat.scaleOpacity[2]=.15f;
        splat.scaleOpacity[3]=1;splat.rotation[0]=1;
        splat.color[0]=color.x();splat.color[1]=color.y();splat.color[2]=color.z();
        result->splats.push_back(splat);return result;
    };
    auto prepareGrade=[&]{
        const auto &test=gradeCases[gradeCase];doc={};doc.guides=false;doc.nodes={test.node};doc.time=test.time;doc.bypass=test.bypass;
        // A later neutral chromatic node brings HDR/negative results into display
        // range. This detects accidental clipping before the new primary controls.
        if(test.recover){sl::Node recovery;recovery.exposure=test.recoveryExposure;recovery.offset.master=.4f;doc.nodes.push_back(recovery);}
        expectedGrade=sl::evaluate(test.input,{0,0,0},doc);
        view.setScene(syntheticScene(test.input));view.setSortBackend("gpu");
    };
    struct MaskCase {sl::Window window;QVector3D localPoint;QString name;std::optional<sl::Node> node={};float time=0;};
    std::vector<MaskCase> maskCases;
    const std::array<QVector3D,8> maskPoints{{{0,0,0},{.7f,.7f,.7f},{.875f,0,0},{.525f,.7f,.5f},
                                            {.5f,0,.875f},{.8f,0,.8f},{1.2f,0,0},{-.7f,-.7f,-.7f}}};
    for(const auto shape:{sl::WindowShape::Ellipsoid,sl::WindowShape::Box,sl::WindowShape::Cylinder})
        for(bool inverted:{false,true})for(float feather:{.25f,0.f})for(float outside:{0.f,.25f})for(size_t point=0;point<maskPoints.size();++point) {
            sl::Window window;window.enabled=true;window.shape=shape;window.inverted=inverted;window.feather=feather;window.featherOut=outside;
            window.radius={1.3f,.7f,1.1f};window.rotation={23,36,-41};
            // Keep the Gaussian and its pixel coverage fixed. Move the transformed
            // volume so the origin has the requested normalized local coordinate.
            window.center=-window.localToWorld().map(maskPoints[point]);
            maskCases.push_back({window,maskPoints[point],QString("shape%1_point%2_invert%3_feather%4_out%5")
                .arg(int(shape)).arg(point).arg(inverted).arg(feather).arg(outside)});
        }
    for(int selected:{0,1}){
        sl::Node node;node.window.enabled=true;node.window.center={100,0,0};
        sl::WindowSlot extra;extra.window.enabled=true;node.extraWindows.push_back(extra);node.selectedWindow=selected;
        maskCases.push_back({node.activeWindow(),{},QString("selected_mask_slot%1").arg(selected),node,0});
    }
    sl::Node maximum;maximum.window.enabled=true;maximum.window.center={100,0,0};
    for(int i=1;i<8;++i){sl::WindowSlot extra;extra.window.enabled=true;extra.window.center=i==7?QVector3D():QVector3D(100,0,0);maximum.extraWindows.push_back(extra);}
    maximum.selectedWindow=7;maskCases.push_back({maximum.activeWindow(),{},"selected_mask_slot7",maximum,0});
    for(int selected:{0,1}){auto node=animated;node.selectedWindow=selected;
        maskCases.push_back({node.windowAt(1),{},QString("animated_slot_isolation%1").arg(selected),node,1});}
    auto prepareMask=[&](size_t index){const auto &test=maskCases[index];doc={};doc.mask=true;doc.bypass=true;doc.guides=false;doc.time=test.time;
        if(test.node)doc.nodes[0]=*test.node;else doc.nodes[0].window=test.window;view.invalidate(true);};
    QColor maskZero,maskOne;
    size_t maskCase=0;
    QTimer timer;timer.setInterval(120);
    int stage=0,frame=0;bool passed=true,previewReceived=false;
    auto compare=[](const QImage &a,const QImage &b){
        if(a.isNull() || a.size()!=b.size())return QJsonObject{{"mean",1e9},{"changedFraction",1.0}};
        double sum=0;int changed=0;
        for(int y=0;y<a.height();++y)for(int x=0;x<a.width();++x){auto p=a.pixelColor(x,y),q=b.pixelColor(x,y);int d=std::abs(p.red()-q.red())+std::abs(p.green()-q.green())+std::abs(p.blue()-q.blue());sum+=d;if(d>8)++changed;}
        return QJsonObject{{"mean",sum/(a.width()*a.height()*3.)},{"changedFraction",double(changed)/(a.width()*a.height())}};
    };
    auto sampleCenter=[](const QImage &image){return image.isNull()?QColor():image.pixelColor(image.width()/2,image.height()/2);};
    auto finish=[&]{
        QJsonObject report{{"passed",passed},{"scope",gradeOnly?"primaries-only":"full"},{"comparisons",comparisons},{"windowComparisons",windowComparisons},
                           {"windowComparisonCount",int(windowComparisons.size())},
                           {"gradeComparisons",gradeComparisons},{"gradeComparisonCount",int(gradeComparisons.size())},
                           {"gradeChannelTolerance",.002},{"gradeComparisonMethod","Identical single-Gaussian coverage: GPU node grading versus CPU evaluate() baked into Float32 source with grade bypassed. Same framebuffer conversion on both; HDR/negative input gets a later recovery node so premature clipping remains observable."},
                           {"windowMaskTolerance",.008},{"windowMaskMethod","RGB calibrated with identical Gaussian coverage at mask weights 0 and 1; CPU and GPU are compared after transformed volume sampling."},
                           {"gpuSortAvailable",view.property("gpuSortAvailable").toBool()},
                           {"gpuSortError",view.property("gpuSortError").toString()}};
        QFile f(output);if(!f.open(QIODevice::WriteOnly)){app.exit(2);return;}f.write(QJsonDocument(report).toJson());
        std::cout<<QJsonDocument(report).toJson(QJsonDocument::Compact).toStdString()<<'\n';app.exit(passed?0:1);
    };
    QObject::connect(&view,&Viewport::error,&app,[&](QString message){std::cerr<<message.toStdString()<<'\n';app.exit(1);});
    QObject::connect(&view,&Viewport::previewReady,&app,[&](QImage image){
        previewReceived=true;auto result=compare(reference,image);result["kind"]="asyncPreview";
        // GPU bilinear sampling and Qt's area downsampling differ at fine detail.
        passed &= result["mean"].toDouble()<8;
        comparisons.append(result);image.save(output+".preview.png");reference.save(output+".reference.png");
    },Qt::QueuedConnection);
    QObject::connect(&timer,&QTimer::timeout,&app,[&]{
        if(stage==0){doc.time=frame*1.5f;view.camera=scene->camera;if(frame%2)view.camera.eye+=QVector3D(.1f,.05f,0);doc.mask=frame==3;doc.bypass=frame==4;view.setSortBackend("cpu");stage=1;}
        else if(stage==1){cpu=view.grabFramebuffer();view.setSortBackend("gpu");stage=2;}
        else if(stage==2){auto result=compare(cpu,view.grabFramebuffer());result["time"]=doc.time;result["kind"]="cpuGpu";comparisons.append(result);
            passed &= result["mean"].toDouble()<.15 && result["changedFraction"].toDouble()<.005;
            passed &= view.property("performance").toJsonObject()["sortBackend"]=="gpu";
            if(++frame<7)stage=0;else {reference=view.grabFramebuffer().scaled(420,240,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);view.requestPreview();stage=3;}}
        else if(stage==3 && previewReceived){
            auto synthetic=std::make_shared<sl::Scene>();
            synthetic->camera.eye={0,0,5};synthetic->camera.target={0,0,0};synthetic->camera.up={0,1,0};
            sl::Splat splat{};splat.motionSigma[3]=100;splat.scaleOpacity[0]=.15f;splat.scaleOpacity[1]=.15f;
            splat.scaleOpacity[2]=.15f;splat.scaleOpacity[3]=1;splat.rotation[0]=1;
            splat.color[0]=splat.color[1]=splat.color[2]=.4f;synthetic->splats.push_back(splat);
            doc={};doc.mask=true;doc.bypass=true;doc.guides=false;
            view.setScene(synthetic);view.setSortBackend("gpu");
            // Disabled Window gives the exact full-mask endpoint.
            stage=4;
        }
        else if(stage==3){
            // A native QRhiWidget may be occluded by another app during desktop
            // automation. Force a verification frame so its queued readback can
            // complete; keep the production preview path asynchronous.
            (void)view.grabFramebuffer();
        }
        else if(stage==4){
            const auto image=view.grabFramebuffer();maskOne=sampleCenter(image);image.save(output+".mask-one.png");
            doc.nodes[0].window.enabled=true;doc.nodes[0].window.center={100,100,100};view.invalidate();stage=5;
        }
        else if(stage==5){
            const auto image=view.grabFramebuffer();maskZero=sampleCenter(image);image.save(output+".mask-zero.png");
            const bool calibration=maskOne.isValid() && maskZero.isValid() && maskOne.greenF()-maskZero.greenF()>.5f;
            passed&=calibration;
            if(!calibration){windowComparisons.append(QJsonObject{{"kind","calibration"},{"passed",false}});finish();return;}
            prepareMask(0);stage=6;
        }
        else if(stage==6){
            const auto &test=maskCases[maskCase];const auto image=view.grabFramebuffer();const auto actual=sampleCenter(image);
            const double expected=doc.nodes[0].windowAt(doc.time).weight({0,0,0});
            const double measured=(actual.greenF()-maskZero.greenF())/(maskOne.greenF()-maskZero.greenF());
            const std::array<double,3> low{maskZero.redF(),maskZero.greenF(),maskZero.blueF()},
                high{maskOne.redF(),maskOne.greenF(),maskOne.blueF()},rgb{actual.redF(),actual.greenF(),actual.blueF()};
            double maxError=0;
            for(size_t channel=0;channel<3;++channel)maxError=std::max(maxError,std::abs(rgb[channel]-(low[channel]+expected*(high[channel]-low[channel]))));
            const bool ok=actual.isValid() && std::abs(measured-expected)<.008 && maxError<.008;
            passed&=ok;
            windowComparisons.append(QJsonObject{{"name",test.name},{"shape",int(test.window.shape)},
                {"inverted",test.window.inverted},{"feather",test.window.feather},{"featherOut",test.window.featherOut},
                {"localPoint",QJsonArray{test.localPoint.x(),test.localPoint.y(),test.localPoint.z()}},
                {"expectedWeight",expected},{"gpuWeight",measured},{"maxChannelError",maxError},{"passed",ok}});
            if(!ok)image.save(output+"."+test.name+".png");
            if(++maskCase==maskCases.size()){prepareGrade();stage=7;return;}
            prepareMask(maskCase);
        }
        else if(stage==7){
            gradedImage=view.grabFramebuffer();
            doc={};doc.guides=false;doc.bypass=true;doc.time=gradeCases[gradeCase].time;
            view.setScene(syntheticScene(expectedGrade));view.setSortBackend("gpu");stage=8;
        }
        else if(stage==8){
            const auto bakedImage=view.grabFramebuffer();const auto &test=gradeCases[gradeCase];
            double maxError=0,sumError=0;int channels=0;
            const bool valid=!gradedImage.isNull() && gradedImage.size()==bakedImage.size();
            if(valid)for(int y=-5;y<=5;++y)for(int x=-5;x<=5;++x){
                const auto a=gradedImage.pixelColor(gradedImage.width()/2+x,gradedImage.height()/2+y);
                const auto b=bakedImage.pixelColor(bakedImage.width()/2+x,bakedImage.height()/2+y);
                const std::array<double,3> actual{a.redF(),a.greenF(),a.blueF()},wanted{b.redF(),b.greenF(),b.blueF()};
                for(size_t c=0;c<3;++c){const double error=std::abs(actual[c]-wanted[c]);maxError=std::max(maxError,error);sumError+=error;++channels;}
            }
            const double meanError=channels?sumError/channels:1e9;
            const bool ok=valid && maxError<.002 && meanError<.0005 && std::isfinite(meanError);
            passed&=ok;
            gradeComparisons.append(QJsonObject{{"name",test.name},{"input",QJsonArray{test.input.x(),test.input.y(),test.input.z()}},
                {"expectedCpuGrade",QJsonArray{expectedGrade.x(),expectedGrade.y(),expectedGrade.z()}},{"hdrNegativeRecovery",test.recover},
                {"framebufferFormat",int(gradedImage.format())},{"maxChannelError",maxError},{"meanChannelError",meanError},{"passed",ok}});
            if(!ok){gradedImage.save(output+"."+test.name+".gpu.png");bakedImage.save(output+"."+test.name+".cpu-baked.png");}
            if(++gradeCase==gradeCases.size()){finish();return;}
            prepareGrade();stage=7;
        }
    });
    QTimer::singleShot(120000,&app,[&]{std::cerr<<"verification timeout at stage "<<stage<<", frame "<<frame<<", grade case "<<gradeCase
        <<", preview error: "<<view.property("previewError").toString().toStdString()<<"\n";app.exit(3);});
    if(gradeOnly){prepareGrade();stage=7;}
    view.show();view.raise();view.activateWindow();timer.start();return app.exec();
}
