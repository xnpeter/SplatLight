#include "viewport.h"
#include <rhi/qrhi.h>
#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>
#include <QSysInfo>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>
#ifdef Q_OS_MACOS
#include <dlfcn.h>
#endif
// A user-requested benchmark holds a scoped native activity so an inactive
// terminal launch is not silently deprioritized during its comparison phases.
// NSActivityUserInitiatedAllowingIdleSystemSleep does not prevent idle sleep.
// https://developer.apple.com/library/archive/documentation/Performance/Conceptual/power_efficiency_guidelines_osx/PrioritizeWorkAtTheAppLevel.html
class NativeBenchActivity {
public:
#ifdef Q_OS_MACOS
 using Object=void*;using Selector=void*;
 void *message=dlsym(RTLD_DEFAULT,"objc_msgSend");
 Object (*getClass)(const char*)=reinterpret_cast<Object(*)(const char*)>(dlsym(RTLD_DEFAULT,"objc_getClass"));
 Selector (*selector)(const char*)=reinterpret_cast<Selector(*)(const char*)>(dlsym(RTLD_DEFAULT,"sel_registerName"));
 Object process=nullptr,token=nullptr;
 NativeBenchActivity(){
  if(!message||!getClass||!selector)return;
  auto get=reinterpret_cast<Object(*)(Object,Selector)>(message);
  process=get(getClass("NSProcessInfo"),selector("processInfo"));
  auto reason=reinterpret_cast<Object(*)(Object,Selector,const char*)>(message)(getClass("NSString"),selector("stringWithUTF8String:"),"SplatLight native performance measurement");
  // SDK NSProcessInfo.h: NSActivityUserInitiated & ~NSActivityIdleSystemSleepDisabled.
  token=reinterpret_cast<Object(*)(Object,Selector,unsigned long long,Object)>(message)(process,selector("beginActivityWithOptions:reason:"),0x00EFFFFFULL,reason);
  if(token)get(token,selector("retain"));
 }
 ~NativeBenchActivity(){if(token){reinterpret_cast<void(*)(Object,Selector,Object)>(message)(process,selector("endActivity:"),token);reinterpret_cast<void(*)(Object,Selector)>(message)(token,selector("release"));}}
 bool held()const{return token!=nullptr;}
 void activate(){
  if(!message||!getClass||!selector)return;
  auto application=reinterpret_cast<Object(*)(Object,Selector)>(message)(getClass("NSApplication"),selector("sharedApplication"));
  reinterpret_cast<bool(*)(Object,Selector,long)>(message)(application,selector("setActivationPolicy:"),0);
  reinterpret_cast<void(*)(Object,Selector,bool)>(message)(application,selector("activateIgnoringOtherApps:"),true);
 }
#else
 bool held()const{return false;}void activate(){}
#endif
};
// Live event-loop measurement: no finish(), synchronous grab, or readback of
// viewer pixels. Playback and scope requests use the same public API as the UI.
class BenchViewport:public Viewport {public: QString deviceName()const{return rhi()?QString::fromUtf8(rhi()->driverInfo().deviceName):QString();}QSize sourceSize()const{return colorTexture()?colorTexture()->pixelSize():QSize();}};
int main(int argc,char **argv){
 QApplication app(argc,argv);NativeBenchActivity activity;
 if(argc<3){std::cerr<<"bench_scopes_viewport asset.ply report.json [--reverse | --case=N]\n";return 2;}
 sl::Document document;BenchViewport viewport;viewport.document=&document;
 viewport.setScene(sl::loadPly(QString::fromLocal8Bit(argv[1])));
 struct Case{QSize source;bool scopes;};
 std::vector<Case> cases{{{QSize(1440,810),false},{QSize(1440,810),true},{QSize(1920,1080),false},{QSize(1920,1080),true}}};
 const QString option=argc>3?QString::fromLocal8Bit(argv[3]):QString();
 const bool reversed=option=="--reverse";if(reversed)std::reverse(cases.begin(),cases.end());
 int selectedCase=-1;if(option.startsWith("--case=")){bool ok=false;selectedCase=option.mid(7).toInt(&ok);if(!ok||selectedCase<0||selectedCase>=int(cases.size()))return 2;cases={cases[size_t(selectedCase)]};}
 int phase=-1,submitted=0,updates=0,requested=0,ready=0,instances=0,appActive=0,windowActive=0;double cpu=0;
 QElapsedTimer phaseClock,intervalClock;std::vector<double> intervals,cpus,latencies;
 QJsonArray reports,samples;QSize actualSource;bool done=false,phaseReady=false;
 QTimer playback,scopes,advance;playback.setTimerType(Qt::PreciseTimer);playback.setInterval(16);scopes.setTimerType(Qt::PreciseTimer);scopes.setInterval(33);advance.setInterval(10);
 auto summary=[](const std::vector<double>&v){QJsonObject result;if(v.empty())return result;auto sorted=v;std::sort(sorted.begin(),sorted.end());double sum=0;for(double n:v)sum+=n;result["mean"]=sum/v.size();result["median"]=sorted[sorted.size()/2];result["p95"]=sorted[size_t(std::ceil(sorted.size()*.95))-1];result["max"]=sorted.back();return result;};
 auto measured=[&]{return phase>=0&&phaseReady&&phaseClock.elapsed()>=2000&&phaseClock.elapsed()<10000&&!done;};
 auto startPhase=[&]{phase++;phaseReady=false;submitted=updates=requested=ready=appActive=windowActive=0;intervals.clear();cpus.clear();latencies.clear();samples={};actualSource={};viewport.resize(cases[phase].source);viewport.setFixedColorBufferSize(cases[phase].source);phaseClock.restart();intervalClock.restart();viewport.invalidate(true);viewport.raise();viewport.activateWindow();activity.activate();};
 QObject::connect(&viewport,&Viewport::error,&app,[&](QString e){std::cerr<<e.toStdString()<<'\n';app.exit(1);});
 QObject::connect(&viewport,&Viewport::scopesError,&app,[&](QString e){std::cerr<<e.toStdString()<<'\n';app.exit(1);});
 QObject::connect(&viewport,&Viewport::frameStats,&app,[&](int n,double ms){instances=n;cpu=ms;});
 QObject::connect(&viewport,&Viewport::scopesReady,&app,[&](ScopeFrame frame){if(phase>=0&&cases[phase].scopes&&!phaseReady){phaseReady=true;phaseClock.restart();intervalClock.restart();}if(measured()&&cases[phase].scopes){ready++;latencies.push_back(frame.latencyMs);actualSource=frame.sourceSize;}});
 QObject::connect(&viewport,&QRhiWidget::frameSubmitted,&app,[&]{if(phase>=0&&!cases[phase].scopes&&!phaseReady){phaseReady=true;phaseClock.restart();intervalClock.restart();}double interval=intervalClock.nsecsElapsed()/1e6;intervalClock.restart();if(!measured())return;submitted++;appActive+=QApplication::applicationState()==Qt::ApplicationActive;windowActive+=viewport.isActiveWindow();actualSource=viewport.sourceSize();intervals.push_back(interval);cpus.push_back(cpu);QJsonObject sample{{"appActive",QApplication::applicationState()==Qt::ApplicationActive},{"windowActive",viewport.isActiveWindow()},{"time",document.time},{"instances",instances},{"cpuRecordMs",cpu},{"submissionIntervalMs",interval}};auto timing=viewport.property("performance").toJsonObject();for(auto it=timing.begin();it!=timing.end();++it)sample[it.key()]=it.value();samples.append(sample);});
 QObject::connect(&playback,&QTimer::timeout,&app,[&]{if(phase<0||done)return;document.time=float(std::fmod(phaseClock.elapsed()/1000.,double(std::max(.01f,viewport.scene->duration))));if(measured())updates++;viewport.invalidate(true);});
 QObject::connect(&scopes,&QTimer::timeout,&app,[&]{if(phase<0||done||!cases[phase].scopes)return;if(measured())requested++;viewport.requestScopes(QSize(1024,512));});
 QObject::connect(&advance,&QTimer::timeout,&app,[&]{if(phase<0||!phaseReady||phaseClock.elapsed()<10000)return;QJsonObject record{{"sourceWidth",cases[phase].source.width()},{"sourceHeight",cases[phase].source.height()},{"scopesEnabled",cases[phase].scopes},{"warmupSeconds",2},{"warmupStartsAfterReady",true},{"measurementSeconds",8},{"submittedFrames",submitted},{"appActiveFrames",appActive},{"windowActiveFrames",windowActive},{"submissionFPS",submitted/8.},{"playbackUpdateRequests",updates},{"scopeRequests",requested},{"scopeFrames",ready},{"scopeRefreshHz",ready/8.},{"actualScopeSourceWidth",actualSource.width()},{"actualScopeSourceHeight",actualSource.height()},{"cpuRecordMs",summary(cpus)},{"submissionIntervalMs",summary(intervals)},{"scopeLatencyMs",summary(latencies)},{"samples",samples}};reports.append(record);std::cout<<"Measured "<<cases[phase].source.width()<<"x"<<cases[phase].source.height()<<" scopes="<<cases[phase].scopes<<" submissionFPS="<<submitted/8.<<" scopesHz="<<ready/8.<<" latency="<<QJsonDocument(summary(latencies)).toJson(QJsonDocument::Compact).toStdString()<<'\n';if(phase<int(cases.size())-1){startPhase();return;}done=true;playback.stop();scopes.stop();advance.stop();QJsonObject report{{"sceneCount",int(viewport.scene->splats.size())},{"gpuDevice",viewport.deviceName()},{"qtVersion",QT_VERSION_STR},{"os",QSysInfo::prettyProductName()},{"cpuArchitecture",QSysInfo::currentCpuArchitecture()},{"sortBackend",qEnvironmentVariable("SPLATLIGHT_SORT","auto")},{"reversedPhaseOrder",reversed},{"selectedCase",selectedCase},{"scopePlotWidth",1024},{"scopePlotHeight",512},{"scopeTypes",5},{"nativeUserInitiatedActivityHeld",activity.held()},{"playbackRequestIntervalMs",16},{"scopeRequestIntervalMs",33},{"cases",reports},{"note","Live QRhiWidget frames during continuous playback. CPU recording and submission FPS are not GPU execution time or display presentation FPS. Scope latency includes queued GPU work, asynchronous readback, callback and shared image construction. No finish()/framebuffer grab in measured path."}};QFile file(QString::fromLocal8Bit(argv[2]));if(!file.open(QIODevice::WriteOnly)){app.exit(2);return;}file.write(QJsonDocument(report).toJson());app.quit();});
 startPhase();viewport.show();viewport.raise();viewport.activateWindow();activity.activate();playback.start();scopes.start();advance.start();QTimer::singleShot(60000,&app,[&]{std::cerr<<"Live scopes benchmark timeout\n";app.exit(3);});return app.exec();
}
