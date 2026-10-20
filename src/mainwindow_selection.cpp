#include "mainwindow.h"
#include "viewport.h"
#include "widgets.h"
#include <QBoxLayout>
#include <QButtonGroup>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QStackedWidget>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <QMessageBox>
#include <QFileInfo>
#include <QProcess>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QDir>
#include <QPointer>
#include <QProcessEnvironment>
#ifdef Q_OS_UNIX
#include <signal.h>
#endif
void MainWindow::buildSelectionUi(){
    auto panel=new QWidget;auto layout=new QVBoxLayout(panel);auto row=new QHBoxLayout;
    auto load=new QPushButton("导入素材分析…");load->setObjectName("loadSelectionFeatures");row->addWidget(load);
    analyzeButton=new QPushButton("重试本机分析");analyzeButton->setVisible(false);connect(analyzeButton,&QPushButton::clicked,this,&MainWindow::analyzeSelection);
    cancelAnalysisButton=new QPushButton("取消分析");cancelAnalysisButton->setVisible(false);connect(cancelAnalysisButton,&QPushButton::clicked,this,&MainWindow::cancelAnalysis);
    auto tools=new QHBoxLayout;
    auto group=new QButtonGroup(this);group->setExclusive(true);
    for(int mode:{1,2}){auto button=new QPushButton;if(mode==1)selectionAdd=button;else selectionSubtract=button;button->setText(mode==1?"＋ 加选笔":"− 减选笔");button->setObjectName(mode==1?"selectionAdd":"selectionSubtract");button->setCheckable(true);button->setChecked(mode==1);button->setMinimumHeight(32);button->setStyleSheet(mode==1?"QPushButton {border:1px solid #50535b;padding:4px 12px;} QPushButton:checked {color:#95ffd0;background:#244739;border-color:#71efaf;}":"QPushButton {border:1px solid #50535b;padding:4px 12px;} QPushButton:checked {color:#ffb6c0;background:#512d36;border-color:#ff6378;}");button->setToolTip(mode==1?"在主体上单击或画一笔，创建／补充选区":"在误选区域上单击或画一笔，移出选区");group->addButton(button,mode);tools->addWidget(button);}
    connect(group,&QButtonGroup::idClicked,this,[this](int mode){selectionMode=mode;view->selectionTool=paletteStack->currentIndex()==3?mode:-1;});
    auto overlayButton=new QCheckBox("显示笔画");overlayButton->setChecked(true);tools->addWidget(overlayButton);connect(overlayButton,&QCheckBox::toggled,this,[this](bool on){view->showSelectionStrokes=on;view->invalidate();});
    selectionHighlight=new QPushButton("选区叠加  ⇧H");selectionHighlight->setCheckable(true);tools->addWidget(selectionHighlight);connect(selectionHighlight,&QPushButton::toggled,this,[this](bool on){if(!updating)mask->setChecked(on);});
    tools->addWidget(analyzeButton);tools->addWidget(cancelAnalysisButton);tools->addStretch();layout->addLayout(tools);
    auto clear=new QPushButton("清除选区");tools->insertWidget(4,clear);row->addStretch();
    auto preparation=new QWidget;preparation->setLayout(row);preparation->setVisible(false);
    auto setup=new QPushButton("素材分析 ▸");setup->setCheckable(true);tools->insertWidget(5,setup);connect(setup,&QPushButton::toggled,this,[preparation,setup](bool on){preparation->setVisible(on);setup->setText(on?"素材分析 ▾":"素材分析 ▸");});layout->addWidget(preparation);
    connect(load,&QPushButton::clicked,this,[this]{if(analysisProcess){statusLabel->setText("请先取消正在运行的分析。");return;}auto path=QFileDialog::getOpenFileName(this,"载入高斯特征分析",analysisPath,"SplatLight Features (*.slfeatures)");if(!path.isEmpty())loadFeatures(path);});
    connect(clear,&QPushButton::clicked,this,[this]{if(tracking)return;view->cancelSelectionStroke();if(!pendingSelections.empty())cancelAnalysis();if(!node().selection)return;flushHistory();node().selection.reset();edited();flushHistory();refresh();});
    view->selectionStrokeStarted=[this]{setPlaying(false);};
    view->selectionStrokeFinished=[this](const std::vector<quint32> &ids,int mode,const QJsonObject &stroke){strokeSelection(ids,mode,stroke);};
    connect(view,&Viewport::selectionStatus,this,[this](const QString &s){statusLabel->setText(s);});
    auto controls=new QHBoxLayout;
    auto field=[&](const QString &name,double lo,double hi,QDoubleSpinBox *&out){controls->addWidget(new QLabel(name));out=new QDoubleSpinBox;out->setRange(lo,hi);out->setDecimals(3);out->setSingleStep(.025);controls->addWidget(out);};
    field("相似度",-1,1,selectionThreshold);field("过渡",0,1,selectionSoftness);field("语义尺度",0,1,selectionScale);controls->addStretch();layout->addLayout(controls);
    auto change=[this]{if(updating||tracking||!node().selection)return;auto &s=*node().selection;s.threshold=selectionThreshold->value();s.softness=selectionSoftness->value();s.scale=selectionScale->value();edited();};
    for(auto spin:{selectionThreshold,selectionSoftness,selectionScale})connect(spin,qOverload<double>(&QDoubleSpinBox::valueChanged),this,change);
    auto alpha=new QHBoxLayout;alpha->addWidget(new QLabel("Alpha"));alphaOperation=new QComboBox;alphaOperation->setObjectName("alphaOperation");alphaOperation->addItems({"交集 ∩","并集 ∪","相减 −","异或 △","相乘 ×"});alpha->addWidget(alphaOperation);
    alphaInvert=new QCheckBox("反选");maskOnly=new QCheckBox("仅输出选区");alpha->addWidget(alphaInvert);alpha->addWidget(maskOnly);alphaInputList=new QComboBox;alpha->addWidget(alphaInputList,1);auto disconnect=new QPushButton("断开");alpha->addWidget(disconnect);layout->addLayout(alpha);
    auto alphaChange=[this]{if(updating||tracking)return;flushHistory();node().alphaOperation=sl::AlphaOperation(alphaOperation->currentIndex());node().alphaInvert=alphaInvert->isChecked();node().maskOnly=maskOnly->isChecked();edited();flushHistory();refresh();};
    connect(alphaOperation,qOverload<int>(&QComboBox::currentIndexChanged),this,alphaChange);connect(alphaInvert,&QCheckBox::toggled,this,alphaChange);connect(maskOnly,&QCheckBox::toggled,this,alphaChange);
    connect(disconnect,&QPushButton::clicked,this,[this]{int i=alphaInputList->currentIndex();if(tracking||i<0||i>=node().alphaInputs.size())return;flushHistory();node().alphaInputs.removeAt(i);edited();flushHistory();refresh();});
    connect(graph,&NodeGraph::alphaConnected,this,[this](int source,int target){if(tracking||source==target)return;auto candidate=doc;auto &inputs=candidate.nodes[target].alphaInputs;auto id=doc.nodes[source].id;if(inputs.contains(id))return;inputs.append(id);try{sl::alphaOrder(candidate);}catch(const std::exception &e){statusLabel->setText(QString::fromUtf8(e.what()));return;}flushHistory();doc.nodes[target].alphaInputs=inputs;doc.selected=target;edited();flushHistory();setPalette(3);refresh();});
    connect(graph,&NodeGraph::alphaDisconnected,this,[this](int target){if(tracking||doc.nodes[target].alphaInputs.empty())return;flushHistory();doc.nodes[target].alphaInputs.clear();edited();flushHistory();refresh();});
    selectionLabel=new QLabel;selectionLabel->setWordWrap(true);layout->addWidget(selectionLabel);
    auto help=new QLabel("在主体上单击或画一笔即可建立选区；加选笔补选，减选笔排除误选。Ctrl / ⌘ 临时减选，Shift 临时加选。\n右键旋转视角，中键平移，滚轮缩放。选区和笔画随工程保存。\n从节点右侧蓝色端口拖到另一节点左侧蓝色端口；输入按连接顺序运算。局部选区与 Window 相乘。");help->setWordWrap(true);layout->addWidget(help);layout->addStretch();paletteStack->addWidget(panel);
}
void MainWindow::refreshSelection(){
    if(!selectionLabel)return;auto &n=node();alphaOperation->setCurrentIndex(int(n.alphaOperation));alphaInvert->setChecked(n.alphaInvert);maskOnly->setChecked(n.maskOnly);alphaInputList->clear();
    for(auto id:n.alphaInputs)for(size_t i=0;i<doc.nodes.size();i++)if(doc.nodes[i].id==id)alphaInputList->addItem(QString("%1 · %2").arg(i+1).arg(doc.nodes[i].name));
    auto s=n.selection.value_or(sl::SmartSelection{});selectionThreshold->setValue(s.threshold);selectionSoftness->setValue(s.softness);selectionScale->setValue(s.scale);
    for(auto spin:{selectionThreshold,selectionSoftness,selectionScale})spin->setEnabled(n.selection.has_value()&&view->scene&&view->scene->features&&view->scene->features->id==s.featureId);
    auto field=view->scene?view->scene->features:nullptr;bool available=view->scene&&!view->scene->path.isEmpty();selectionAdd->setEnabled(available);selectionSubtract->setEnabled(available);
    analyzeButton->setVisible(!analysisError.isEmpty()&&!analysisProcess&&!analysisLoading);cancelAnalysisButton->setVisible(analysisProcess||!pendingSelections.empty());
    {QSignalBlocker block(selectionHighlight);selectionHighlight->setChecked(doc.mask);}
    selectionLabel->setStyleSheet(field?"":"color:#efb45e;font-weight:600;");
    selectionScale->setEnabled(n.selection.has_value()&&field&&field->id==s.featureId&&field->gateCount>0);
    selectionLabel->setText(analysisProcess?analysisProgress+QString("\n已保留 %1 笔，完成后自动应用。").arg(pendingSelections.size()):analysisLoading?QString("正在载入本机选区缓存；可以继续画笔…"):!analysisError.isEmpty()?QString("本机分析未完成：%1\n笔画已保留，可重试或取消。").arg(analysisError):field?QString("%1 · %2 个高斯 · %3 维 · 当前节点 %4 个提示").arg(field->method).arg(field->count).arg(field->dimensions).arg(s.prompts.size()):"直接在主体上单击或画一笔。首次自动进行本机 Metal 分析，完成后显示选区；结果随工程保存。");
}
void MainWindow::loadFeatures(QString path,bool authored){
    if(!view->scene)return;auto scene=view->scene;scene->features.reset();auto generation=++analysisGeneration;analysisLoading=true;analysisError.clear();view->invalidate();analysisPath=QFileInfo(path).absoluteFilePath();auto requested=analysisPath;if(authored)dirty=true;refresh();
    auto watcher=new QFutureWatcher<std::pair<std::shared_ptr<const sl::FeatureField>,QString>>(this);statusLabel->setText("正在校验分析文件…");
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,scene,requested,authored,generation]{auto [field,error]=watcher->result();watcher->deleteLater();if(view->scene!=scene||analysisPath!=requested||generation!=analysisGeneration)return;analysisLoading=false;analysisError=error;if(!error.isEmpty()){refresh();statusLabel->setText("分析载入失败："+error);return;}scene->features=field;if(authored)dirty=true;refresh();statusLabel->setText("分析已就绪，可以点选物体。");applyPendingSelections();});
    watcher->setFuture(QtConcurrent::run([scene,path]{try{return std::make_pair(sl::FeatureField::load(path,*scene),QString());}catch(const std::exception&e){return std::make_pair(std::shared_ptr<const sl::FeatureField>(),QString::fromUtf8(e.what()));}}));
}
void MainWindow::pickSelection(quint32 gaussian,int mode){
    strokeSelection({gaussian},mode,{});
}
void MainWindow::strokeSelection(const std::vector<quint32> &ids,int mode,const QJsonObject &stroke){
    if(tracking||loading||!view->scene||ids.empty())return;setPlaying(false);auto field=view->scene->features;
    if(!field){
        if(mode==2&&!node().selection&&std::none_of(pendingSelections.begin(),pendingSelections.end(),[this](const auto &p){return p.nodeId==node().id&&p.mode!=2;})){statusLabel->setText("先点选或加选一个对象，再减选。");return;}
        if(pendingSelections.size()>=32){statusLabel->setText("已保留 32 笔，请等分析完成再继续。");return;}
        auto recorded=stroke;if(!recorded.contains("camera"))recorded["camera"]=view->camera.json();if(!recorded.contains("time"))recorded["time"]=doc.time;
        pendingSelections.push_back({ids,mode,node().id,node().selection?node().selection->json():QJsonObject{},recorded});recorded["node"]=node().id;view->pendingSelectionStrokes.append(recorded);dirty=true;view->invalidate();
        if(!analysisProcess&&!analysisLoading)analyzeSelection();refreshSelection();return;
    }std::vector<quint32> valid;for(auto id:ids)if(id<field->count&&field->support[id]>0&&std::find(valid.begin(),valid.end(),id)==valid.end())valid.push_back(id);
    if(valid.empty()){statusLabel->setText("此处尚无可靠特征，请补充分析视角或时段。");return;}
    if(mode==2&&!node().selection){statusLabel->setText("先点选或加选一个对象，再减选。");return;}
    if(node().selection&&(node().selection->prompts.size()+valid.size()>256||node().selection->strokes.size()>=256)&&mode!=0){statusLabel->setText("最多 256 个提示，请清除后重选。");return;}
    flushHistory();if(mode==0||!node().selection){sl::SmartSelection s;s.id=sl::newIdentity();s.featureId=field->id;node().selection=s;}
    node().selection->featureId=field->id;
    auto &prompts=node().selection->prompts;for(auto gaussian:valid){prompts.erase(std::remove_if(prompts.begin(),prompts.end(),[&](auto p){return p.gaussian==gaussian;}),prompts.end());prompts.push_back({gaussian,mode!=2,float(stroke.value("time").toDouble(doc.time))});}
    if(!stroke.empty())node().selection->strokes.append(stroke);
    doc.mask=true;edited();flushHistory();refresh();statusLabel->setText("正在计算选区…");
}
QString MainWindow::analysisCachePath() const {
    if(!view->scene)return {};
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/magic-mask/analysis/metal-v1/"+view->scene->assetHash+"/features.slfeatures";
}
void MainWindow::cancelAnalysis(){
    ++analysisGeneration;analysisLoading=false;analysisProgress.clear();analysisError.clear();pendingSelections.clear();view->pendingSelectionStrokes={};view->cancelSelectionStroke();
    if(auto process=analysisProcess){analysisProcess=nullptr;
#ifdef Q_OS_UNIX
        if(process->processId()>0)::kill(-pid_t(process->processId()),SIGTERM);
#else
        process->terminate();
#endif
        QPointer<QProcess> guard(process);QTimer::singleShot(6000,this,[guard]{if(guard&&guard->state()!=QProcess::NotRunning){
#ifdef Q_OS_UNIX
            if(guard->processId()>0)::kill(-pid_t(guard->processId()),SIGKILL);
#else
            guard->kill();
#endif
        }});}
    refresh();statusLabel->setText("已取消本机分析。");
}
void MainWindow::applyPendingSelections(){
    if(!view->scene||!view->scene->features||pendingSelections.empty())return;
    if(tracking||loading){QTimer::singleShot(250,this,&MainWindow::applyPendingSelections);return;}
    auto pending=std::move(pendingSelections);pendingSelections.clear();view->pendingSelectionStrokes={};
    const auto selected=node().id;QHash<QString,QJsonObject> originals;for(const auto &n:doc.nodes)originals[n.id]=n.selection?n.selection->json():QJsonObject{};
    for(const auto &p:pending){
        auto it=std::find_if(doc.nodes.begin(),doc.nodes.end(),[&](const auto &n){return n.id==p.nodeId;});
        if(it==doc.nodes.end()||originals.value(p.nodeId)!=p.selection)continue;
        doc.selected=int(it-doc.nodes.begin());strokeSelection(p.ids,p.mode,p.stroke);
    }
    for(size_t i=0;i<doc.nodes.size();++i)if(doc.nodes[i].id==selected)doc.selected=int(i);
    refresh();
}
void MainWindow::analyzeSelection(){
    if(!view->scene||view->scene->path.isEmpty()||loading||tracking||analysisProcess||analysisLoading)return;
    const auto output=analysisCachePath();
    if(QFileInfo::exists(output)&&analysisError.isEmpty()){loadFeatures(output);return;}
    QString script=QCoreApplication::applicationDirPath()+"/../Resources/magic_mask/automatic_local.py";
    if(!QFileInfo::exists(script))script=QStringLiteral(SPLATLIGHT_SOURCE_DIR "/tools/magic_mask/automatic_local.py");
    auto uv=QFileInfo(script).absolutePath()+"/uv";
    if(!QFileInfo::exists(uv))uv=QStandardPaths::findExecutable("uv");
    if(uv.isEmpty()&&QFileInfo::exists(QDir::homePath()+"/.local/bin/uv"))uv=QDir::homePath()+"/.local/bin/uv";
    if(uv.isEmpty()){analysisError="安装包缺少本机分析运行器，请使用完整的 macOS 安装包。";refreshSelection();return;}
    auto scene=view->scene;auto generation=++analysisGeneration;
    QDir().mkpath(QFileInfo(output).absolutePath());
    auto first=pendingSelections.empty()?QJsonObject{}:pendingSelections.front().stroke;
    QJsonObject request{{"source_path",scene->path},{"asset_sha256",scene->assetHash},{"dynamic",scene->dynamic},{"duration",scene->duration},{"time",first.value("time").toDouble(doc.time)},{"camera",first.contains("camera")?first["camera"].toObject():view->camera.json()}};
    request["points"]=first["points"].toArray();
    QString requestPath=output+"."+sl::newIdentity()+".request.json";QSaveFile requestFile(requestPath);
    if(!requestFile.open(QIODevice::WriteOnly)){analysisError=requestFile.errorString();refreshSelection();return;}requestFile.write(QJsonDocument(request).toJson());if(!requestFile.commit()){analysisError=requestFile.errorString();refreshSelection();return;}
    auto log=std::make_shared<QFile>(output+".log");if(!log->open(QIODevice::WriteOnly)){analysisError=log->errorString();refreshSelection();return;}
    auto process=new QProcess(this);process->setProgram(uv);
#ifdef Q_OS_UNIX
    process->setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession);
#endif
    process->setArguments({"--no-config","run","--no-project","--python","3.13",script,"--request",requestPath,"--output",output,"--root",QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/magic-mask","--uv",uv});
    auto env=QProcessEnvironment::systemEnvironment();env.insert("PYTHONUNBUFFERED","1");env.insert("PYTORCH_ENABLE_MPS_FALLBACK","1");process->setProcessEnvironment(env);process->setProcessChannelMode(QProcess::MergedChannels);
    analysisProcess=process;analysisError.clear();analysisProgress="正在启动本机 Metal 分析…";refreshSelection();
    connect(process,&QProcess::started,this,[this,process,generation]{if(generation!=analysisGeneration){
#ifdef Q_OS_UNIX
        if(process->processId()>0)::kill(-pid_t(process->processId()),SIGTERM);
#else
        process->terminate();
#endif
    }});
    auto cleanup=[this,process,requestPath]{if(analysisProcess==process)analysisProcess=nullptr;QFile::remove(requestPath);process->deleteLater();};
    auto buffer=std::make_shared<QByteArray>();
    connect(process,&QProcess::readyReadStandardOutput,this,[this,process,log,buffer,generation]{auto bytes=process->readAllStandardOutput();log->write(bytes);log->flush();buffer->append(bytes);if(generation!=analysisGeneration)return;
        while(buffer->contains('\n')){int end=buffer->indexOf('\n');auto line=buffer->left(end).trimmed();buffer->remove(0,end+1);auto row=QJsonDocument::fromJson(line).object();
            if(row.contains("message"))analysisProgress=row["message"].toString();
            else if(row.contains("step"))analysisProgress=QString("正在本机学习选区特征：%1 / %2").arg(row["step"].toInt()+1).arg(view->scene->dynamic?450:350);
            else if(line.startsWith("Masks "))analysisProgress="正在本机分割画面："+QString::fromUtf8(line.mid(6));
        }refreshSelection();statusLabel->setText(analysisProgress);
    });
    connect(process,&QProcess::errorOccurred,this,[this,process,cleanup,log,generation](auto error){if(generation==analysisGeneration)analysisError=process->errorString();if(error==QProcess::FailedToStart){log->close();cleanup();refreshSelection();}});
    connect(process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this,scene,output,log,cleanup,generation](int code,QProcess::ExitStatus exit){log->close();cleanup();if(generation!=analysisGeneration||view->scene!=scene)return;
        if(code==0&&exit==QProcess::NormalExit)loadFeatures(output);
        else {analysisError="本机计算失败。可重试；日志："+output+".log";refreshSelection();statusLabel->setText(analysisError);}
    });process->start();statusLabel->setText(analysisProgress);
}
#include <QApplication>
#include <QMouseEvent>
#include <QKeyEvent>
void MainWindow::runSelectionSmokeTest(QString directory,bool automatic){
    QDir().mkpath(directory);auto timer=new QTimer(this);timer->setInterval(500);
    struct State{int stage=0,wait=0;quint32 seed=0;QPointF pixel;QJsonObject report,expected;};auto state=std::make_shared<State>();
    connect(timer,&QTimer::timeout,this,[this,timer,state,directory,automatic]{
        if(automatic&&!analysisError.isEmpty()){qCritical().noquote()<<analysisError;qApp->exit(2);return;}
        if(loading||!view->scene||(state->stage==0&&!automatic&&!view->scene->features)||view->selectionInputPending||(automatic&&state->stage==1&&(analysisProcess||analysisLoading||!pendingSelections.empty()))){if(++state->wait>1200){qCritical("Selection analysis not ready");qApp->exit(2);}return;}
        auto &r=state->report;
        switch(state->stage++){
        case 0:{
            if(automatic)r["uncachedFirstClick"]=!view->scene->features;
            setPlaying(false);setPalette(3);selectionMode=1;view->selectionTool=1;doc.guides=false;
            for(auto &n:doc.nodes)if(n.selection&&!n.selection->prompts.empty()){state->seed=n.selection->prompts.front().gaussian;break;}
            if(state->seed>=view->scene->splats.size()){qApp->exit(2);return;}
            doc.nodes={sl::Node{}};doc.selected=0;history={doc.json()};historyIndex=0;doc.time=0;
            auto &g=view->scene->splats[state->seed];float dt=doc.time-g.posTime[3];auto pixel=view->project({g.posTime[0]+dt*g.motionSigma[0],g.posTime[1]+dt*g.motionSigma[1],g.posTime[2]+dt*g.motionSigma[2]});
            state->pixel=pixel;QMouseEvent event(QEvent::MouseButtonPress,pixel,pixel,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(view,&event);
            QMouseEvent up(QEvent::MouseButtonRelease,pixel,pixel,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&up);
            break;
        }
        case 1:{
            if(automatic)r["automaticMetalAnalysis"]=view->scene->features&&view->scene->features->method.contains("Metal")&&pendingSelections.empty();
            r["physicalClick"]=node().selection.has_value();if(!node().selection){pickSelection(state->seed,0);}else state->seed=node().selection->prompts.front().gaussian;
            if(automatic&&view->scene->features){
                // Exercise asynchronous replay independently of the selected node
                // and playhead, and ensure clear/cancel cannot resurrect a stroke.
                auto savedDoc=doc;auto savedHistory=history;auto savedHistoryIndex=historyIndex;auto field=view->scene->features;
                auto queue=[&]{view->scene->features.reset();analysisLoading=true;strokeSelection({state->seed},1,QJsonObject{{"time",.125},{"camera",view->camera.json()}});};
                doc.nodes={sl::Node{},sl::Node{}};doc.selected=0;queue();doc.selected=1;doc.time=.75;view->scene->features=field;analysisLoading=false;
                tracking=true;applyPendingSelections();r["trackingDefersReplay"]=pendingSelections.size()==1&&!doc.nodes[0].selection;tracking=false;applyPendingSelections();
                r["replayKeepsNodeAndTime"]=doc.selected==1&&doc.nodes[0].selection&&std::abs(doc.nodes[0].selection->prompts.front().time-.125)<.001&&!doc.nodes[1].selection;
                doc.selected=0;queue();doc.nodes[0].selection.reset();view->scene->features=field;analysisLoading=false;applyPendingSelections();r["staleSelectionDiscarded"]=!doc.nodes[0].selection&&pendingSelections.empty();
                queue();cancelAnalysis();view->scene->features=field;applyPendingSelections();r["cancelDiscardsPending"]=pendingSelections.empty()&&view->pendingSelectionStrokes.empty()&&!doc.nodes[0].selection;
                doc=savedDoc;history=savedHistory;historyIndex=savedHistoryIndex;refresh();
            }
            r["highlightSynced"]=doc.mask&&selectionHighlight->isChecked();
            view->setFocus();QKeyEvent key(QEvent::KeyPress,Qt::Key_H,Qt::ShiftModifier);QApplication::sendEvent(view,&key);QKeyEvent releaseKey(QEvent::KeyRelease,Qt::Key_H,Qt::ShiftModifier);QApplication::sendEvent(view,&releaseKey);
            r["shiftHToggles"]=!doc.mask&&!selectionHighlight->isChecked();selectionHighlight->click();r["highlightButtonToggles"]=doc.mask&&selectionHighlight->isChecked();
            r["replace"]=node().selection.has_value()&&node().selection->prompts.size()==1;
            auto original=node().json();pickSelection(state->seed,2);r["subtract"]=node().selection&&!node().selection->prompts.front().positive;undo(-1);r["subtractUndo"]=node().json()==original;
            pickSelection(state->seed,1);r["add"]=node().selection&&node().selection->prompts.front().positive;
            state->expected=node().json();
            auto pixel=state->pixel;
            QMouseEvent press(QEvent::MouseButtonPress,pixel,pixel,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(view,&press);
            for(int i=1;i<=5;i++){auto at=pixel+QPointF(i*3,0);QMouseEvent move(QEvent::MouseMove,at,at,Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(view,&move);}
            auto end=pixel+QPointF(15,0);QMouseEvent release(QEvent::MouseButtonRelease,end,end,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(view,&release);break;
        }
        case 2:{
            r["positiveStroke"]=node().selection&&node().selection->strokes.size()==2&&node().selection->strokes.last().toObject()["points"].toArray().size()>2;
            auto after=node().json();undo(-1);r["strokeSingleUndo"]=node().json()==state->expected;undo(1);r["strokeRedo"]=node().json()==after;
            grab().save(directory+"/00-positive-stroke.png");state->expected=node().json();
            auto pixel=state->pixel;QMouseEvent press(QEvent::MouseButtonPress,pixel,pixel,Qt::LeftButton,Qt::LeftButton,Qt::ControlModifier);QApplication::sendEvent(view,&press);
            auto end=pixel+QPointF(0,15);QMouseEvent move(QEvent::MouseMove,end,end,Qt::NoButton,Qt::LeftButton,Qt::ControlModifier);QApplication::sendEvent(view,&move);QMouseEvent release(QEvent::MouseButtonRelease,end,end,Qt::LeftButton,Qt::NoButton,Qt::ControlModifier);QApplication::sendEvent(view,&release);break;
        }
        case 3:{
            r["negativeStroke"]=node().selection&&node().selection->strokes.size()==3&&!node().selection->strokes.last().toObject()["positive"].toBool();
            grab().save(directory+"/00-negative-stroke.png");undo(-1);r["negativeStrokeUndo"]=node().json()==state->expected;
            node().name="主体选区";node().maskOnly=true;edited();flushHistory();addNode();node().name="局部调色";node().exposure=.7;edited();flushHistory();
            auto a=graph->alphaPort(0,true),b=graph->alphaPort(1,false);
            QMouseEvent press(QEvent::MouseButtonPress,a,a,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(graph,&press);
            QMouseEvent move(QEvent::MouseMove,b,b,Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(graph,&move);
            QMouseEvent release(QEvent::MouseButtonRelease,b,b,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);QApplication::sendEvent(graph,&release);
            r["physicalAlphaDrag"]=doc.nodes[1].alphaInputs.contains(doc.nodes[0].id);
            auto before=doc.json();emit graph->alphaConnected(1,0);r["cycleRejected"]=doc.json()==before;
            undo(-1);r["connectionUndo"]=doc.nodes[1].alphaInputs.empty();undo(1);r["connectionRedo"]=doc.nodes[1].alphaInputs.contains(doc.nodes[0].id);
            doc.mask=false;refresh();break;
        }
        case 4:grab().save(directory+"/01-connected-grade.png");doc.mask=true;refresh();break;
        case 5:{
            grab().save(directory+"/02-selection.png");duplicateNode();r["duplicateIdentity"]=doc.nodes[1].id!=doc.nodes[2].id&&doc.nodes[2].alphaInputs==doc.nodes[1].alphaInputs;deleteNode();selectNode(0);auto saved=node().json();resetGrade();r["resetPreservesSelection"]=node().selection.has_value()&&node().id==saved["id"].toString();
            selectNode(1);node().window.enabled=true;node().window.center=view->camera.target;node().window.radius={.4,.4,.4};node().alphaOperation=sl::AlphaOperation::Subtract;edited();flushHistory();refresh();break;
        }
        case 6:{
            grab().save(directory+"/03-boolean-subtract.png");node().window.enabled=false;node().alphaOperation=sl::AlphaOperation::Intersect;edited();flushHistory();
            sl::Project p{doc,view->camera,view->scene->path,view->maxSigma,analysisPath};p.selections=sl::captureSelections(*view->scene,doc);auto path=directory+"/selection.splatlight";sl::ProjectCodec::save(path,p);auto restored=sl::ProjectCodec::load(path);r["projectRoundtrip"]=restored.document.json()==doc.json()&&restored.analysisPath==analysisPath;
            view->scene->savedSelections=restored.selections;view->scene->features.reset();view->invalidate();
            r["embeddedWithoutAnalysis"]=!restored.selections.empty()&&sl::resolveSelection(*view->scene,*doc.nodes[0].selection)==*restored.selections[0].weights;
            auto before=doc.json();selectNode(0);deleteNode();r["deleteDisconnects"]=node().alphaInputs.empty();undo(-1);r["deleteUndo"]=doc.nodes.size()==2&&doc.nodes[1].alphaInputs.contains(doc.nodes[0].id);
            doc.mask=false;if(view->scene->dynamic)setTime(view->scene->duration);selectNode(1);refresh();break;
        }
        case 7:{
            grab().save(directory+"/04-end-frame.png");bool ok=true;for(auto it=r.begin();it!=r.end();++it)ok&=it.value().toBool();r["passed"]=ok;r["dynamic"]=view->scene->dynamic;r["query_ms"]=view->property("selectionQueryMs").toDouble();r["pick_ms"]=view->property("selectionPickMs").toDouble();r["scene_count"]=double(view->scene->splats.size());QFile file(directory+"/selection-ui.json");if(file.open(QIODevice::WriteOnly))file.write(QJsonDocument(r).toJson());qInfo().noquote()<<QJsonDocument(r).toJson();timer->stop();dirty=false;qApp->exit(ok?0:1);break;
        }
        }
    });timer->start();
}
