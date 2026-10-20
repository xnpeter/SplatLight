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
void MainWindow::buildSelectionUi(){
    auto panel=new QWidget;auto layout=new QVBoxLayout(panel);auto row=new QHBoxLayout;
    auto load=new QPushButton("导入素材分析…");load->setObjectName("loadSelectionFeatures");row->addWidget(load);
    analyzeButton=new QPushButton("准备素材分析…");analyzeButton->setToolTip("需要带 CUDA、gsplat 和 SAM 的 Python 环境。也可在 GPU 服务器运行分析脚本后载入结果。");row->addWidget(analyzeButton);connect(analyzeButton,&QPushButton::clicked,this,&MainWindow::analyzeSelection);
    cancelAnalysisButton=new QPushButton("停止分析");cancelAnalysisButton->setVisible(false);row->addWidget(cancelAnalysisButton);connect(cancelAnalysisButton,&QPushButton::clicked,this,[this]{if(analysisProcess)analysisProcess->kill();});
    auto tools=new QHBoxLayout;
    auto group=new QButtonGroup(this);group->setExclusive(true);
    for(int mode:{1,2}){auto button=new QPushButton;if(mode==1)selectionAdd=button;else selectionSubtract=button;button->setText(mode==1?"＋ 加选笔":"− 减选笔");button->setObjectName(mode==1?"selectionAdd":"selectionSubtract");button->setCheckable(true);button->setChecked(mode==1);button->setMinimumHeight(32);button->setStyleSheet(mode==1?"QPushButton {border:1px solid #50535b;padding:4px 12px;} QPushButton:checked {color:#95ffd0;background:#244739;border-color:#71efaf;}":"QPushButton {border:1px solid #50535b;padding:4px 12px;} QPushButton:checked {color:#ffb6c0;background:#512d36;border-color:#ff6378;}");button->setToolTip(mode==1?"在主体上单击或画一笔，创建／补充选区":"在误选区域上单击或画一笔，移出选区");group->addButton(button,mode);tools->addWidget(button);}
    connect(group,&QButtonGroup::idClicked,this,[this](int mode){selectionMode=mode;view->selectionTool=paletteStack->currentIndex()==3?mode:-1;});
    auto overlayButton=new QCheckBox("显示笔画");overlayButton->setChecked(true);tools->addWidget(overlayButton);connect(overlayButton,&QCheckBox::toggled,this,[this](bool on){view->showSelectionStrokes=on;view->invalidate();});
    selectionHighlight=new QPushButton("选区叠加  ⇧H");selectionHighlight->setCheckable(true);tools->addWidget(selectionHighlight);connect(selectionHighlight,&QPushButton::toggled,this,[this](bool on){if(!updating)mask->setChecked(on);});
    tools->addStretch();layout->addLayout(tools);
    auto clear=new QPushButton("清除选区");tools->insertWidget(4,clear);row->addStretch();
    auto preparation=new QWidget;preparation->setLayout(row);preparation->setVisible(false);
    auto setup=new QPushButton("素材分析 ▸");setup->setCheckable(true);tools->insertWidget(5,setup);connect(setup,&QPushButton::toggled,this,[preparation,setup](bool on){preparation->setVisible(on);setup->setText(on?"素材分析 ▾":"素材分析 ▸");});layout->addWidget(preparation);
    connect(load,&QPushButton::clicked,this,[this]{auto path=QFileDialog::getOpenFileName(this,"载入高斯特征分析",analysisPath,"SplatLight Features (*.slfeatures)");if(!path.isEmpty())loadFeatures(path);});
    connect(clear,&QPushButton::clicked,this,[this]{if(tracking)return;view->cancelSelectionStroke();if(!node().selection)return;flushHistory();node().selection.reset();edited();flushHistory();refresh();});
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
    auto field=view->scene?view->scene->features:nullptr;selectionAdd->setEnabled(bool(field));selectionSubtract->setEnabled(bool(field));
    {QSignalBlocker block(selectionHighlight);selectionHighlight->setChecked(doc.mask);}
    selectionLabel->setStyleSheet(field?"":"color:#efb45e;font-weight:600;");
    selectionScale->setEnabled(n.selection.has_value()&&field&&field->id==s.featureId&&field->gateCount>0);
    selectionLabel->setText(analysisLoading?QString("正在自动载入素材分析，完成后即可点选…"):!analysisError.isEmpty()?QString("素材分析未就绪：%1").arg(analysisError):field?QString("%1 · %2 个高斯 · %3 维 · 当前节点 %4 个提示").arg(field->method).arg(field->count).arg(field->dimensions).arg(s.prompts.size()):(view->scene&&!view->scene->savedSelections.empty()?"使用工程内保存的选区。继续画笔或调整相似度需要载入原分析。":"当前素材尚未准备分析，暂时不能点选。请展开「素材分析」准备或导入；Shift+H 仅切换显示。"));
}
void MainWindow::loadFeatures(QString path,bool authored){
    if(!view->scene||tracking)return;auto scene=view->scene;scene->features.reset();analysisLoading=true;analysisError.clear();view->invalidate();analysisPath=QFileInfo(path).absoluteFilePath();auto requested=analysisPath;if(authored)dirty=true;refresh();
    auto watcher=new QFutureWatcher<std::pair<std::shared_ptr<const sl::FeatureField>,QString>>(this);statusLabel->setText("正在校验分析文件…");
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,scene,requested,authored]{auto [field,error]=watcher->result();watcher->deleteLater();if(view->scene!=scene||analysisPath!=requested)return;analysisLoading=false;analysisError=error;if(!error.isEmpty()){refresh();statusLabel->setText("分析载入失败："+error);return;}scene->features=field;if(authored)dirty=true;refresh();statusLabel->setText("分析已载入，可以点选物体。");});
    watcher->setFuture(QtConcurrent::run([scene,path]{try{return std::make_pair(sl::FeatureField::load(path,*scene),QString());}catch(const std::exception&e){return std::make_pair(std::shared_ptr<const sl::FeatureField>(),QString::fromUtf8(e.what()));}}));
}
void MainWindow::pickSelection(quint32 gaussian,int mode){
    strokeSelection({gaussian},mode,{});
}
void MainWindow::strokeSelection(const std::vector<quint32> &ids,int mode,const QJsonObject &stroke){
    if(tracking||loading||!view->scene||ids.empty())return;setPlaying(false);auto field=view->scene->features;
    if(!field){statusLabel->setText("请先载入此素材的分析文件。");return;}std::vector<quint32> valid;for(auto id:ids)if(id<field->count&&field->support[id]>0&&std::find(valid.begin(),valid.end(),id)==valid.end())valid.push_back(id);
    if(valid.empty()){statusLabel->setText("此处尚无可靠特征，请补充分析视角或时段。");return;}
    if(node().selection&&node().selection->featureId!=field->id&&mode!=0){statusLabel->setText("分析已更换，请清除选区后重新画笔。");return;}
    if(mode==2&&!node().selection){statusLabel->setText("先点选或加选一个对象，再减选。");return;}
    if(node().selection&&(node().selection->prompts.size()+valid.size()>256||node().selection->strokes.size()>=256)&&mode!=0){statusLabel->setText("最多 256 个提示，请清除后重选。");return;}
    flushHistory();if(mode==0||!node().selection){sl::SmartSelection s;s.id=sl::newIdentity();s.featureId=field->id;node().selection=s;}
    auto &prompts=node().selection->prompts;for(auto gaussian:valid){prompts.erase(std::remove_if(prompts.begin(),prompts.end(),[&](auto p){return p.gaussian==gaussian;}),prompts.end());prompts.push_back({gaussian,mode!=2,doc.time});}
    if(!stroke.empty())node().selection->strokes.append(stroke);
    doc.mask=true;edited();flushHistory();refresh();statusLabel->setText("正在计算选区…");
}
void MainWindow::analyzeSelection(){
    if(!view->scene||view->scene->path.isEmpty()||loading||tracking||analysisProcess)return;
    auto python=qEnvironmentVariable("SPLATLIGHT_ANALYSIS_PYTHON");if(python.isEmpty())python=QFileDialog::getOpenFileName(this,"选择已安装分析依赖的 Python 解释器");if(python.isEmpty())return;
    auto checkpoint=qEnvironmentVariable("SPLATLIGHT_SAM_CHECKPOINT");if(checkpoint.isEmpty())checkpoint=QFileDialog::getOpenFileName(this,"选择 SAM ViT-B 权重","","PyTorch (*.pth)");if(checkpoint.isEmpty())return;
    auto output=QFileDialog::getSaveFileName(this,"保存离线分析",view->scene->path+".slfeatures","SplatLight Features (*.slfeatures)");if(output.isEmpty())return;
    auto scene=view->scene;auto process=new QProcess(this);QString script=QCoreApplication::applicationDirPath()+"/../Resources/magic_mask/analyze.py";if(!QFileInfo::exists(script))script=QStringLiteral(SPLATLIGHT_SOURCE_DIR "/tools/magic_mask/analyze.py");
    QString cameraPath=output+".camera.json";QSaveFile cameraFile(cameraPath);if(!cameraFile.open(QIODevice::WriteOnly)){statusLabel->setText(cameraFile.errorString());return;}cameraFile.write(QJsonDocument(view->camera.json()).toJson());if(!cameraFile.commit())return;
    process->setProgram(python);process->setArguments({script,"--ply",scene->path,"--output",output,"--sam-checkpoint",checkpoint,"--camera",cameraPath,"--method",scene->dynamic?"split4d":"saga"});process->setProcessChannelMode(QProcess::MergedChannels);
    auto log=std::make_shared<QFile>(output+".log");if(!log->open(QIODevice::WriteOnly))return;
    analysisProcess=process;analyzeButton->setEnabled(false);cancelAnalysisButton->setVisible(true);
    auto cleanup=[this,process]{if(analysisProcess==process){analysisProcess=nullptr;analyzeButton->setEnabled(true);cancelAnalysisButton->setVisible(false);}process->deleteLater();};
    connect(process,&QProcess::readyReadStandardOutput,this,[this,process,log]{auto bytes=process->readAllStandardOutput();log->write(bytes);log->flush();statusLabel->setText(QString::fromUtf8(bytes).trimmed().right(200));});
    connect(process,&QProcess::errorOccurred,this,[this,process,cleanup,log](auto error){statusLabel->setText("分析进程异常："+process->errorString());if(error==QProcess::FailedToStart){log->close();cleanup();}});
    connect(process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this,scene,output,log,cleanup](int code,QProcess::ExitStatus exit){log->close();if(code==0&&exit==QProcess::NormalExit&&view->scene==scene)loadFeatures(output);else statusLabel->setText("分析未完成，查看日志："+output+".log");cleanup();});process->start();statusLabel->setText("离线分析已启动，日志："+output+".log");
}
#include <QApplication>
#include <QMouseEvent>
#include <QKeyEvent>
void MainWindow::runSelectionSmokeTest(QString directory){
    QDir().mkpath(directory);auto timer=new QTimer(this);timer->setInterval(500);
    struct State{int stage=0,wait=0;quint32 seed=0;QPointF pixel;QJsonObject report,expected;};auto state=std::make_shared<State>();
    connect(timer,&QTimer::timeout,this,[this,timer,state,directory]{
        if(loading||!view->scene||(state->stage==0&&!view->scene->features)||view->selectionInputPending){if(++state->wait>180){qCritical("Selection analysis not ready");qApp->exit(2);}return;}
        auto &r=state->report;
        switch(state->stage++){
        case 0:{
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
            r["physicalClick"]=node().selection.has_value();if(!node().selection){pickSelection(state->seed,0);}else state->seed=node().selection->prompts.front().gaussian;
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
