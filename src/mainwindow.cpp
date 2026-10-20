#include <atomic>
#include "mainwindow.h"
#include "viewport.h"
#include "widgets.h"
#include <QApplication>
#include <QBoxLayout>
#include <QGridLayout>
#include <QSplitter>
#include <QLabel>
#include <QPushButton>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QSlider>
#include <QTabWidget>
#include <QScrollArea>
#include <QFileDialog>
#include <QMessageBox>
#include <QInputDialog>
#include <QMenuBar>
#include <QStatusBar>
#include <QShortcut>
#include <QFileInfo>
#include <QDir>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <QCloseEvent>
#include <QMouseEvent>
#include <cmath>
#include <QStackedWidget>
#include <QComboBox>
#include <QButtonGroup>
#include <QFrame>
#include <QPainter>
#include <atomic>
#include <mutex>
#include <QResizeEvent>
#include <QClipboard>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QLineEdit>
#include <QTextEdit>
#include <QPlainTextEdit>

static QPushButton *button(QString text,QWidget *parent=nullptr) {auto b=new QPushButton(text,parent);b->setCursor(Qt::PointingHandCursor);b->setMinimumHeight(22);return b;}
static QDoubleSpinBox *spin(double min,double max,double step,int decimals=2) {
    auto b=new LadderSpinBox;b->setRange(min,max);b->setSingleStep(step);b->setDecimals(decimals);b->setKeyboardTracking(false);b->setButtonSymbols(QAbstractSpinBox::NoButtons);b->setFixedHeight(21);b->setMinimumWidth(42);b->setMaximumWidth(66);b->setAlignment(Qt::AlignCenter);return b;
}
static QLabel *caption(QString text){auto l=new QLabel(text);l->setStyleSheet("color:#95959a;font-size:11px;");return l;}
static QLabel *sectionTitle(QString text){auto l=new QLabel(text);l->setStyleSheet("color:#c9c9cc;font-size:11px;");return l;}
static QIcon glyph(int kind) {
    QPixmap pm(56,44);pm.setDevicePixelRatio(2);pm.fill(Qt::transparent);QPainter p(&pm);p.setRenderHint(QPainter::Antialiasing);QPen pen(QColor("#d6d6d8"),1.4);p.setPen(pen);
    if(kind==0){p.drawEllipse(QRectF(7,4,14,14));p.setPen(QPen(QColor("#d6d6d8"),.9));p.drawEllipse(QRectF(7,9,14,4));}
    else if(kind==1){p.drawEllipse(QRectF(8,5,12,12));p.setBrush(QColor("#d6d6d8"));p.drawPie(QRectF(8,5,12,12),90*16,180*16);}
    else if(kind==2){p.drawRect(QRectF(7,4,14,14));p.setPen(Qt::NoPen);p.setBrush(QColor("#d6d6d8"));p.drawEllipse(QRectF(11,8,6,6));}
    else {p.drawEllipse(QPointF(14,11),5,5);p.drawLine(QPointF(14,2),QPointF(14,6));p.drawLine(QPointF(14,16),QPointF(14,20));p.drawLine(QPointF(5,11),QPointF(9,11));p.drawLine(QPointF(19,11),QPointF(23,11));}
    return QIcon(pm);
}
static QIcon windowShapeIcon(int shape) {
    QPixmap pm(56,44);pm.setDevicePixelRatio(2);pm.fill(Qt::transparent);QPainter p(&pm);p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#d6d6d8"),1.3));p.setBrush(Qt::NoBrush);
    if(shape==0){p.drawEllipse(QRectF(5,3,18,16));p.setPen(QPen(QColor("#999aa1"),.8));p.drawEllipse(QRectF(5,8,18,6));p.drawEllipse(QRectF(10,3,8,16));}
    else if(shape==1){p.drawRect(QRectF(5,7,13,12));p.drawPolyline(QPolygonF{QPointF(5,7),QPointF(10,3),QPointF(23,3),QPointF(23,15),QPointF(18,19)});p.drawLine(18,7,23,3);p.drawLine(18,7,18,19);}
    else {p.drawEllipse(QRectF(6,3,16,6));p.drawLine(6,6,6,16);p.drawLine(22,6,22,16);p.drawArc(QRectF(6,13,16,6),180*16,180*16);p.setPen(QPen(QColor("#777880"),.8,Qt::DashLine));p.drawArc(QRectF(6,13,16,6),0,180*16);}
    return QIcon(pm);
}
static QPushButton *iconToggle(int kind,QString tip){auto b=button("");b->setIcon(glyph(kind));b->setIconSize(QSize(28,22));b->setFixedSize(32,26);b->setCheckable(true);b->setToolTip(tip);return b;}
static QHBoxLayout *bar(QVBoxLayout *parent,int height=27) {auto w=new QWidget;w->setFixedHeight(height);w->setObjectName("panelBar");auto l=new QHBoxLayout(w);l->setContentsMargins(8,1,8,1);l->setSpacing(7);parent->addWidget(w);return l;}
static QVBoxLayout *panel(QWidget *w) {auto l=new QVBoxLayout(w);l->setContentsMargins(0,0,0,0);l->setSpacing(0);return l;}
class ViewerMatte : public QWidget {
public:
    Viewport *viewport;
    explicit ViewerMatte(Viewport *v):viewport(v){v->setParent(this);setMinimumSize(320,180);setStyleSheet("background:#161719;");}
protected:
    void resizeEvent(QResizeEvent *) override {int w=width(),h=int(w*9./16);if(h>height()){h=height();w=int(h*16./9);}viewport->setGeometry((width()-w)/2,(height()-h)/2,w,h);}
};
static QIcon paletteIcon(int mode) {
    QPixmap pm(28,24);pm.fill(Qt::transparent);QPainter p(&pm);p.setRenderHint(QPainter::Antialiasing);p.setPen(QPen(QColor("#c9c9cb"),1.3));
    if(mode==0){p.drawEllipse(QPointF(14,12),8,8);p.drawEllipse(QPointF(14,12),3,3);}
    else if(mode==1){p.drawEllipse(QRectF(4,5,20,14));for(auto pt:{QPointF(4,12),QPointF(14,5),QPointF(24,12),QPointF(14,19)}){p.setBrush(QColor("#26272d"));p.drawRect(QRectF(pt-QPointF(1.5,1.5),QSizeF(3,3)));}}
    else {p.drawEllipse(QPointF(14,12),7,7);p.drawLine(14,1,14,7);p.drawLine(14,17,14,23);p.drawLine(3,12,9,12);p.drawLine(19,12,25,12);p.drawEllipse(QPointF(14,12),2,2);}return QIcon(pm);
}
MainWindow::MainWindow() {
    resize(1440,900);setMinimumSize(1180,760);buildUi();
    historyTimer.setSingleShot(true);historyTimer.setInterval(350);connect(&historyTimer,&QTimer::timeout,this,&MainWindow::flushHistory);
    playback.setInterval(16);connect(&playback,&QTimer::timeout,this,[this]{if(!view->scene)return;float end=view->scene->duration;float t=playStart+playbackClock.elapsed()/1000.f;if(t>end){t=0;playStart=0;playbackClock.restart();}setTime(t);});
    connect(view,&Viewport::frameStats,this,[this](int n,double ms){statsLabel->setText(QString("%1 高斯实例  ·  %2 排序  ·  CPU %3 ms").arg(QLocale().toString(n)).arg(view->property("performance").toJsonObject()["sortBackend"].toString()=="gpu"?"GPU":"CPU").arg(ms,0,'f',1));});
    connect(view,&Viewport::contentChanged,this,[this]{scopeDirty=true;});
    connect(view,&Viewport::previewError,this,[this](QString message){statusLabel->setText(message);},Qt::QueuedConnection);
    connect(view,&Viewport::error,this,[this](QString error){statusLabel->setText(error);statusLabel->setStyleSheet("color:#f09587");setProperty("gpuError",error);});
    view->windowChanged=[this]{recordWindowEdit();};
    view->windowEditStarted=[this]{setPlaying(false);flushHistory();};
    view->windowEditFinished=[this]{flushHistory();};
    auto scopeTimer=new QTimer(this);scopeTimer->setInterval(500);connect(scopeTimer,&QTimer::timeout,this,[this]{if(!view->scene||!scopeDirty||!isVisible())return;scopeDirty=false;view->requestPreview();});scopeTimer->start();
    connect(view,&Viewport::previewReady,this,[this](const QImage &frame){if(!frame.isNull())graph->setThumbnail(frame);},Qt::QueuedConnection);
    connect(view,&Viewport::scopesReady,this,[this](ScopeFrame frame){scopes->setFrame(frame);setProperty("scopeFrames",property("scopeFrames").toInt()+1);setProperty("scopeSourceSize",frame.sourceSize);},Qt::QueuedConnection);
    connect(view,&Viewport::scopesError,this,[this](QString message){statusLabel->setText(message);},Qt::QueuedConnection);
    auto preciseScopeTimer=new QTimer(this);preciseScopeTimer->setInterval(33);connect(preciseScopeTimer,&QTimer::timeout,this,[this]{if(view->scene&&isVisible()&&scopes->isVisible())view->requestScopes(scopes->requestedPlotSize());});preciseScopeTimer->start();
    applyScene(sl::demoScene());
}
void MainWindow::buildUi() {
    auto file=menuBar()->addMenu("文件");
    auto open=file->addAction("打开 PLY…");open->setShortcut(QKeySequence::Open);
    connect(open,&QAction::triggered,this,[this]{if(!confirmDiscard())return;auto p=QFileDialog::getOpenFileName(this,"打开 Gaussian PLY（SH0 / SH3）",{},"Gaussian PLY (*.ply)");if(!p.isEmpty())openAsset(p);});
    auto openProject=file->addAction("打开工程…");connect(openProject,&QAction::triggered,this,[this]{if(!confirmDiscard())return;auto p=QFileDialog::getOpenFileName(this,"打开 SplatLight 工程",{},"SplatLight (*.splatlight)");if(!p.isEmpty())loadProject(p);});
    auto save=file->addAction("保存工程");save->setShortcut(QKeySequence::Save);connect(save,&QAction::triggered,this,[this]{saveProject();});
    auto saveAs=file->addAction("工程另存为…");saveAs->setShortcut(QKeySequence::SaveAs);connect(saveAs,&QAction::triggered,this,[this]{saveProject(true);});
    file->addSeparator();auto bake=file->addAction("烘焙全局颜色为新 PLY…");connect(bake,&QAction::triggered,this,&MainWindow::bakePly);
    auto edit=menuBar()->addMenu("编辑");auto undoAction=edit->addAction("撤销");undoAction->setShortcut(QKeySequence::Undo);connect(undoAction,&QAction::triggered,this,[this]{undo(-1);});
    auto redo=edit->addAction("重做");redo->setShortcut(QKeySequence::Redo);connect(redo,&QAction::triggered,this,[this]{undo(1);});
    auto help=menuBar()->addMenu("帮助");connect(help->addAction("操作与原型边界"),&QAction::triggered,this,[this]{QMessageBox::information(this,"SplatLight 0.1",QString::fromUtf8(
        "左拖：旋转相机；右拖或 Shift 拖：平移；滚轮：推拉。\n拖 Window 中心十字或 Alt+左拖：移动 Window；Alt+滚轮：缩放。\nSpace：播放；左右方向键：逐帧；Shift+D：旁路；Shift+H：遮罩预览；F：重置相机。\n节点菜单列出所有节点操作与快捷键；右键节点打开菜单，双击改名。色轮双击：复位偏色；Shift：精调。\n\n这是高斯级 RGB 调色原型，LGG 使用自己的明确数学定义，不等同于 Resolve 的数值。\n素材保持训练 RGB 编码；尚未接入 OCIO、HDR 或显示器校准。\nSH0 / SH3 预览支持三维 Window，轨迹和屏幕上限保存在工程中。内置 PLY 导出支持无 Window 的 SH0 / SH3；SH3 纯线性 CST 解析转换，非线性效果近似拟合。\n最多 16 个串行节点；暂不支持并行、图层混合、Outside、Splitter/Combiner 节点。\n拖动节点只调整布局；用处理顺序菜单改变串行顺序。复制与粘贴含 Window 及跟踪数据；仅粘贴颜色可保留目标跟踪。\n常用快捷键参考 Resolve Color 页；尚非完整功能或行为复刻。当前只有一个节点树，Alt+D 与 Shift+D 均旁路调色，保留单节点启停状态。输入文字或数值时不触发节点快捷键。Mac Metal 为首测目标；Windows D3D12 需实机验证。"));});
    auto central=new QWidget;setCentralWidget(central);auto root=panel(central);
    auto top=bar(root,33);auto import=button("▣  Media Pool");connect(import,&QPushButton::clicked,open,&QAction::trigger);top->addWidget(import);
    auto projects=button("Open Project");connect(projects,&QPushButton::clicked,openProject,&QAction::trigger);top->addWidget(projects);
    saveButton=button("Save");connect(saveButton,&QPushButton::clicked,this,[this]{saveProject();});top->addWidget(saveButton);top->addStretch();
    projectLabel=new QLabel("Untitled");projectLabel->setStyleSheet("font-weight:600;color:#e0e0e1;");top->addWidget(projectLabel);top->addStretch();
    auto exportButton=button("↥  Export PLY");connect(exportButton,&QPushButton::clicked,this,&MainWindow::bakePly);top->addWidget(exportButton);top->addWidget(caption("Nodes  ·  Color"));
    auto split=new QSplitter(Qt::Horizontal);split->setHandleWidth(2);root->addWidget(split,1);
    auto viewerPanel=new QWidget;auto vl=panel(viewerPanel);auto meta=bar(vl,26);
    auto reset=button("Fit  ⌖");reset->setToolTip("重置机位 F");meta->addWidget(reset);assetLabel=new QLabel;assetLabel->setAlignment(Qt::AlignCenter);assetLabel->setStyleSheet("font-size:11px;");meta->addWidget(assetLabel,1);
    screenLimit=new QDoubleSpinBox;screenLimit->setObjectName("screenLimit");screenLimit->setRange(0,100);screenLimit->setDecimals(1);screenLimit->setSingleStep(1);screenLimit->setValue(6);screenLimit->setPrefix("屏幕上限 ");screenLimit->setSuffix("%");screenLimit->setSpecialValueText("屏幕上限：关闭");screenLimit->setFixedWidth(140);
    screenLimit->setToolTip("按投影标准差过滤近相机遮挡高斯，默认 6%，与 webrender 一致。0 为关闭。仅影响预览，保存在工程中；不删除 PLY 中的高斯。");meta->addWidget(screenLimit);
    view=new Viewport;view->document=&doc;vl->addWidget(new ViewerMatte(view),1);connect(reset,&QPushButton::clicked,view,&Viewport::resetCamera);
    connect(screenLimit,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this](double value){view->maxSigma=float(value*.01);view->invalidate();if(!loading&&!updating){dirty=true;updateTitle();}});
    scrubber=new ViewerScrubber;vl->addWidget(scrubber);connect(scrubber,&ViewerScrubber::seek,this,[this](float t){setPlaying(false);setTime(t);});
    auto transport=bar(vl,31);bypassButton=button("◐");bypassButton->setToolTip("旁路全部调色 Shift+D");bypassButton->setCheckable(true);transport->addWidget(bypassButton);
    connect(bypassButton,&QPushButton::toggled,this,[this](bool x){if(!updating){doc.bypass=x;refreshNodeActions();view->invalidate();}});transport->addStretch();
    auto first=button("|◀");auto back=button("◀");auto stop=button("■");playButton=button("▶");auto forward=button("▶|");
    for(auto b:{first,back,stop,playButton,forward}){b->setFixedWidth(30);transport->addWidget(b);}transport->addWidget(caption("↻"));transport->addStretch();timeLabel=new QLabel;timeLabel->setMinimumWidth(100);timeLabel->setStyleSheet("font-weight:600;");transport->addWidget(timeLabel);
    connect(first,&QPushButton::clicked,this,[this]{setPlaying(false);setTime(0);});connect(stop,&QPushButton::clicked,this,[this]{setPlaying(false);});
    connect(playButton,&QPushButton::clicked,this,[this]{setPlaying(!playback.isActive());});
    connect(back,&QPushButton::clicked,this,[this]{setPlaying(false);setTime(doc.time-1/view->scene->fps);});connect(forward,&QPushButton::clicked,this,[this]{setPlaying(false);setTime(doc.time+1/view->scene->fps);});
    split->addWidget(viewerPanel);
    auto nodesPanel=new QWidget;auto nl=panel(nodesPanel);auto nh=bar(nl,26);nh->addWidget(caption("Clip"));nh->addStretch();nodeLabel=new QLabel;nodeLabel->setStyleSheet("font-size:11px;");nh->addWidget(nodeLabel);nh->addStretch();nodeEnabled=new QCheckBox("Enable");nh->addWidget(nodeEnabled);
    effectsToggle=button("Effects / FX");effectsToggle->setObjectName("effectsToggle");effectsToggle->setCheckable(true);nh->addWidget(effectsToggle);
    auto nodeBody=new QWidget;auto nodeBodyLayout=new QHBoxLayout(nodeBody);nodeBodyLayout->setContentsMargins(0,0,0,0);nodeBodyLayout->setSpacing(2);nl->addWidget(nodeBody,1);
    graph=new NodeGraph;graph->setObjectName("nodeGraph");graph->document=&doc;nodeBodyLayout->addWidget(graph,1);
    effectsPane=new QScrollArea;effectsPane->setObjectName("effectsPane");effectsPane->setFixedWidth(265);auto fxContent=new QWidget;auto fx=new QVBoxLayout(fxContent);fx->setContentsMargins(8,6,8,6);fx->setSpacing(5);static_cast<QScrollArea*>(effectsPane)->setWidget(fxContent);static_cast<QScrollArea*>(effectsPane)->setWidgetResizable(true);nodeBodyLayout->addWidget(effectsPane);effectsPane->hide();
    connect(effectsToggle,&QPushButton::toggled,effectsPane,&QWidget::setVisible);
    fx->addWidget(sectionTitle("Effects · Built-in Color"));auto fxSearch=new QLineEdit;fxSearch->setObjectName("effectsSearch");fxSearch->setPlaceholderText("Search effects");fx->addWidget(fxSearch);
    auto library=new EffectLibrary;library->setObjectName("effectsLibrary");library->setFixedHeight(48);auto cstItem=new QListWidgetItem("Color Space Transform",library);cstItem->setToolTip("Double-click to add to the selected node, or drag onto a node.");fx->addWidget(library);
    connect(fxSearch,&QLineEdit::textChanged,this,[cstItem](const QString &text){cstItem->setHidden(!QString("Color Space Transform CST").contains(text,Qt::CaseInsensitive));});
    connect(library,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem*){attachCst(doc.selected);});connect(graph,&NodeGraph::effectDropped,this,&MainWindow::attachCst);
    cstStatus=caption("");cstStatus->setWordWrap(true);fx->addWidget(cstStatus);
    cstSettings=new QWidget;auto settings=new QVBoxLayout(cstSettings);settings->setContentsMargins(0,0,0,0);settings->setSpacing(5);fx->addWidget(cstSettings);
    cstEnabled=new QCheckBox("Color Space Transform");cstEnabled->setObjectName("cstEnabled");settings->addWidget(cstEnabled);
    const char *cstFieldNames[]={"cstInputGamut","cstInputTransfer","cstOutputGamut","cstOutputTransfer"};const char *cstFieldLabels[]={"Input Color Space","Input Gamma","Output Color Space","Output Gamma"};
    for(int i=0;i<4;i++){settings->addWidget(caption(cstFieldLabels[i]));auto combo=new QComboBox;combo->setObjectName(cstFieldNames[i]);combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);combo->setMinimumContentsLength(10);for(auto option:(i%2?sl::transferRegistry():sl::gamutRegistry()))combo->addItem(QString::fromUtf8(option.label),option.code);cstCombos[i]=combo;settings->addWidget(combo);}
    cstAdaptation=new QCheckBox("Chromatic adaptation (CAT02)");cstAdaptation->setObjectName("cstAdaptation");settings->addWidget(cstAdaptation);
    auto fxButtons=new QHBoxLayout;cstReset=button("Reset");cstReset->setObjectName("cstReset");cstRemove=button("Remove");cstRemove->setObjectName("cstRemove");fxButtons->addWidget(cstReset);fxButtons->addWidget(cstRemove);settings->addLayout(fxButtons);
    auto note=caption("Gaussian color / before compositing\nAfter Primaries · before Window / node mix\nFull node mix recommended.\nNo tone or gamut mapping.");note->setWordWrap(true);settings->addWidget(note);fx->addStretch();
    auto changeCst=[this]{if(updating||tracking||!node().cst)return;auto value=*node().cst;value.enabled=cstEnabled->isChecked();value.inputGamut=sl::ColorGamut(cstCombos[0]->currentData().toInt());value.inputTransfer=sl::TransferFunction(cstCombos[1]->currentData().toInt());value.outputGamut=sl::ColorGamut(cstCombos[2]->currentData().toInt());value.outputTransfer=sl::TransferFunction(cstCombos[3]->currentData().toInt());value.chromaticAdaptation=cstAdaptation->isChecked();if(value==*node().cst)return;flushHistory();node().cst=value;edited();flushHistory();refresh();};
    for(auto combo:cstCombos)connect(combo,&QComboBox::currentIndexChanged,this,changeCst);connect(cstEnabled,&QCheckBox::toggled,this,changeCst);connect(cstAdaptation,&QCheckBox::toggled,this,changeCst);
    connect(cstRemove,&QPushButton::clicked,this,[this]{if(tracking||!node().cst)return;flushHistory();node().cst.reset();edited();flushHistory();refresh();});
    connect(cstReset,&QPushButton::clicked,this,[this]{if(tracking||!node().cst||*node().cst==sl::ColorSpaceTransform{})return;flushHistory();node().cst=sl::ColorSpaceTransform{};edited();flushHistory();refresh();});
    connect(graph,&NodeGraph::selected,this,&MainWindow::selectNode);
    connect(graph,&NodeGraph::rename,this,[this](int i){selectNode(i);renameNode();});
    buildNodeActions();
    auto order=bar(nl,29);auto add=button("＋ Serial");auto before=button("＋ Before");auto del=button("−");auto earlier=button("←");auto later=button("→");auto arrange=button("Arrange");
    add->setToolTip("在选中节点后添加串行节点 · "+QKeySequence("Alt+S").toString(QKeySequence::NativeText));
    before->setToolTip("在选中节点前添加串行节点 · Shift+S");del->setToolTip("删除选中节点（至少保留一个节点）");
    earlier->setToolTip("将选中节点向处理链前方移动；改变处理顺序");later->setToolTip("将选中节点向处理链后方移动；改变处理顺序");
    for(auto b:{add,before,del,earlier,later})order->addWidget(b);order->addStretch();order->addWidget(arrange);
    connect(add,&QPushButton::clicked,this,[this]{addNode();});connect(before,&QPushButton::clicked,this,[this]{addNode(-1);});connect(del,&QPushButton::clicked,this,&MainWindow::deleteNode);connect(earlier,&QPushButton::clicked,this,[this]{moveNode(-1);});connect(later,&QPushButton::clicked,this,[this]{moveNode(1);});connect(arrange,&QPushButton::clicked,graph,&NodeGraph::resetLayout);
    connect(nodeEnabled,&QCheckBox::toggled,this,[this](bool x){if(!updating&&node().enabled!=x)toggleNode();});
    split->addWidget(nodesPanel);split->setStretchFactor(0,1);split->setStretchFactor(1,1);split->setSizes({750,690});
    clipTimeline=new ClipTimeline;clipTimeline->setFixedHeight(51);root->addWidget(clipTimeline);connect(clipTimeline,&ClipTimeline::seek,this,[this](float t){setPlaying(false);setTime(t);});
    auto tools=bar(root,34);auto group=new QButtonGroup(this);group->setExclusive(true);
    QStringList tabNames={"Primaries - Color Wheels","Window","Tracker - Window","Magic Mask"};
    for(int i=0;i<4;i++){auto b=button(i==3?"Magic Mask":"");if(i<3)b->setIcon(paletteIcon(i));b->setIconSize(QSize(28,24));b->setFixedSize(i==3?104:49,31);b->setToolTip(tabNames[i]);b->setCheckable(true);b->setObjectName("paletteButton");group->addButton(b,i);paletteButtons.push_back(b);tools->addWidget(b);connect(b,&QPushButton::toggled,this,[this,i](bool checked){if(checked)setPalette(i);});}tools->addStretch();tools->addWidget(caption("3D GAUSSIAN COLOR"));
    auto bottom=new QSplitter(Qt::Horizontal);bottom->setHandleWidth(2);bottom->setFixedHeight(300);root->addWidget(bottom);
    auto palettePanel=new QWidget;auto pl=panel(palettePanel);auto ph=bar(pl,24);paletteTitle=new QLabel(tabNames[0]);paletteTitle->setStyleSheet("font-weight:600;");ph->addWidget(paletteTitle);ph->addStretch();auto resetGrade=button("↶");resetGrade->setToolTip("复位当前节点调色；保留 Window 和关键帧");ph->addWidget(resetGrade);
    connect(resetGrade,&QPushButton::clicked,this,[this]{this->resetGrade();});
    paletteStack=new QStackedWidget;pl->addWidget(paletteStack,1);
    auto grading=new QWidget;auto gl=panel(grading);auto basicTop=bar(gl,29);
    const QStringList labels={"Exposure","Contrast","Pivot","Saturation","Key Output","Temp","Tint","Color Boost","Shadows","Highlights","Hue","Lum Mix"};
    const double lo[]={-8,0,.01,0,0,-100,-100,-100,-100,-100,0,0};
    const double hi[]={8,3,1,150,1,100,100,100,100,100,100,100};
    const double step[]={.05,.02,.005,.5,.01,.5,.5,.5,.5,.5,.1,.5};
    const double defaults[]={0,1,.18,50,1,0,0,0,0,0,50,100};
    const QStringList tips={
        "曝光补偿，单位 EV", "围绕 Pivot 调整对比度", "对比度中心，使用源 RGB 亮度单位",
        "饱和度：50 为中性，0 为黑白", "节点调色与输入颜色的混合比例",
        "源 RGB 相对冷暖：正值暖，负值冷；不是 RAW 色温或开尔文值",
        "源 RGB 绿/品红偏移：正值品红，负值绿",
        "优先调整低饱和度颜色，已有高饱和度颜色受影响较小",
        "阴影明暗：正值提亮，负值压暗，按源 RGB 亮度柔和加权",
        "高光明暗：正值提亮，负值压暗，按源 RGB 亮度柔和加权",
        "色相：50 为中性，围绕亮度轴旋转颜色，范围对应 −180° 到 +180°",
        "色轮明度混合：100 保留完整 RGB 影响，0 保留主控明度、抑制偏色造成的明度变化"
    };
    for(int k=0;k<labels.size();++k){
        auto control=new ParameterControl(labels[k],lo[k],hi[k],step[k],k==1||k==2?3:k==5?1:2);
        control->setDefaultValue(defaults[k]);control->setCompactLayout();
        control->setObjectName(QString("primary_%1").arg(k));control->setToolTip(tips[k]+"\n名称和数值均可左右拖动 · Shift 精调 · 单击输入 · 双击复位");
        primaryControls.push_back(control);primary.push_back(control->spinBox());
        connect(control,&ParameterControl::editStarted,this,[this]{flushHistory();parameterEditing=true;});
        connect(control,&ParameterControl::editFinished,this,[this]{parameterEditing=false;flushHistory();});
        connect(control,&ParameterControl::valueChanged,this,[this,k](double x){
            if(updating)return;
            float *p[]={&node().exposure,&node().contrast,&node().pivot,&node().saturation,&node().mix,&node().temperature,&node().tint,&node().colorBoost,&node().shadows,&node().highlights,&node().hue,&node().lumMix};
            *p[k]=k==3?x*.02:k==10?(x-50)*3.6:x;edited();
        });
    }
    for(int k:{5,6,1,2})basicTop->addWidget(primaryControls[k],1);
    auto detail=new ParameterControl("Mid/Detail",-100,100,.5);detail->setEnabled(false);detail->setObjectName("unsupportedDetail");
    detail->setCompactLayout();
    detail->setToolTip("尚不支持：Midtone Detail 需要邻域或图像空间局部对比度滤波，当前逐高斯调色无法正确实现。");basicTop->addWidget(detail,1);
    auto wheelRow=new QHBoxLayout;wheelRow->setContentsMargins(8,2,8,3);wheelRow->setSpacing(10);gl->addLayout(wheelRow,1);
    const QStringList names={"Lift","Gamma","Gain","Offset"};const QStringList channelColors={"#dedede","#e54c4c","#42c362","#477be6"};
    for(int k=0;k<4;k++) {
        auto col=new QVBoxLayout;col->setSpacing(2);auto w=new ColorWheel(names[k],k==0||k==3?.25f:.75f);wheels.push_back(w);col->addWidget(w,1);
        auto nums=new QHBoxLayout;nums->setSpacing(3);col->addLayout(nums);wheelRow->addLayout(col,1);
        auto get=[this,k]()->sl::Wheel&{sl::Wheel *ws[]={&node().lift,&node().gamma,&node().gain,&node().offset};return *ws[k];};
        for(int ch=0;ch<4;ch++){auto field=spin(ch==0?-4:-16,ch==0?4:16,.01);field->setMaximumWidth(48);field->setMinimumWidth(30);field->setStyleSheet(QString("QDoubleSpinBox {border-bottom:2px solid %1;font-size:10px;}").arg(channelColors[ch]));field->setToolTip(ch==0?"Y / Master":QString("%1 通道调色量；Gamma/Gain 为指数参数，0 是中性").arg(QString("RGB")[ch-1]));nums->addWidget(field,1);
            if(ch==0){masters.push_back(field);connect(field,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this,get](double x){if(updating)return;get().master=x;edited();refresh();});}
            else {channels.push_back(field);connect(field,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this,get,ch](double x){if(updating)return;auto v=get().value();v[ch-1]=x;get().x=std::clamp((2*v.x()-v.y()-v.z())/3,-4.f,4.f);get().y=std::clamp((v.y()-v.z())/std::sqrt(3.f),-4.f,4.f);get().master=std::clamp(QVector3D::dotProduct(v,{.2126f,.7152f,.0722f}),-4.f,4.f);edited();refresh();});}}
        connect(w,&ColorWheel::valueChanged,this,[this,get](float x,float y){if(updating)return;get().x=x;get().y=y;edited();refresh();});
        connect(w,&ColorWheel::masterDragged,this,[this,get](float delta){get().master=std::clamp(get().master+delta,-4.f,4.f);edited();refresh();});
        connect(w,&ColorWheel::resetRequested,this,[this,get]{flushHistory();get()=sl::Wheel{};edited();flushHistory();refresh();});
    }
    auto basicBottom=bar(gl,29);for(int k:{7,8,9,3,10,11})basicBottom->addWidget(primaryControls[k],1);
    auto extra=bar(gl,29);extra->addWidget(primaryControls[0]);extra->addWidget(primaryControls[4]);extra->addStretch();extra->addWidget(caption("SOURCE RGB / SH0 + SH3"));paletteStack->addWidget(grading);
    auto windowTab=new QWidget;auto wl=panel(windowTab);auto shapes=bar(wl,29);windowToolbar=shapes->parentWidget();
    const QStringList shapeNames={"Ellipsoid","Box","Cylinder"};
    const QStringList shapeTips={"椭球 Window：Size X/Y/Z 为局部各轴半径", "长方体 Window：Size X/Y/Z 为局部各轴半边长", "椭圆柱 Window：Size X/Y 为截面半径，Size Z 为沿局部 Z 轴的半高"};
    for(int i=0;i<3;i++){
        auto b=button("+ "+shapeNames[i]);b->setIcon(windowShapeIcon(i));b->setIconSize(QSize(24,20));b->setObjectName("windowShape");
        b->setToolTip(shapeTips[i]+"\n添加独立 Window；每个节点最多 8 个，选区按并集合并。");windowShapeButtons[i]=b;shapes->addWidget(b);
        connect(b,&QPushButton::clicked,this,[this,i]{addWindow(static_cast<sl::WindowShape>(i));});
    }
    auto place=button("Center on View");place->setIcon(glyph(3));place->setToolTip("把选中的 Window 放到当前视图中心");shapes->addWidget(place);shapes->addStretch();auto clearWindow=button("Delete");clearWindow->setObjectName("outlined");shapes->addWidget(clearWindow);
    connect(clearWindow,&QPushButton::clicked,this,&MainWindow::deleteWindow);
    auto windowBody=new QHBoxLayout;windowBody->setContentsMargins(0,0,0,0);windowBody->setSpacing(0);wl->addLayout(windowBody,1);
    windowList=new QFrame;windowList->setObjectName("windowList");auto listLayout=new QVBoxLayout(windowList);listLayout->setContentsMargins(0,0,0,0);listLayout->setSpacing(0);
    auto listTools=new QWidget;auto listToolsLayout=new QHBoxLayout(listTools);listToolsLayout->setContentsMargins(10,2,10,2);listToolsLayout->addWidget(caption("Windows"),1);
    mask=iconToggle(2,"Highlight 当前节点选区 / Window 遮罩  Shift+H");guides=iconToggle(3,"On-screen controls 视口控制器");for(auto b:{mask,guides})listToolsLayout->addWidget(b);listLayout->addWidget(listTools);
    auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);auto rows=new QWidget;auto rowsLayout=new QVBoxLayout(rows);rowsLayout->setContentsMargins(0,0,0,0);rowsLayout->setSpacing(0);
    for(int i=0;i<sl::MaxWindows;++i){
        auto row=new QFrame;row->setFixedHeight(49);windowRows[i]=row;auto layout=new QHBoxLayout(row);layout->setContentsMargins(7,3,7,3);layout->setSpacing(6);
        auto choose=button("");choose->setObjectName(QString("selectWindow_%1").arg(i));choose->setCheckable(true);choose->setIconSize(QSize(30,30));choose->setMinimumHeight(40);windowSelectButtons[i]=choose;choose->setProperty("shapeIndex",-1);layout->addWidget(choose,1);
        auto enabled=iconToggle(0,"启用 / 停用此 Window");auto invert=iconToggle(1,"反选此 Window");windowRowEnabled[i]=enabled;windowRowInverted[i]=invert;layout->addWidget(enabled);layout->addWidget(invert);rowsLayout->addWidget(row);
        connect(choose,&QPushButton::clicked,this,[this,i]{selectWindow(i);});
        connect(enabled,&QAbstractButton::toggled,this,[this,i](bool on){if(updating||i>=node().windowCount())return;flushHistory();auto &w=i==0?node().window:node().extraWindows[i-1].window;w.enabled=on;edited();flushHistory();refresh();});
        connect(invert,&QAbstractButton::toggled,this,[this,i](bool on){if(updating||i>=node().windowCount())return;flushHistory();auto &w=i==0?node().window:node().extraWindows[i-1].window;w.inverted=on;edited();flushHistory();refresh();});
    }
    rowsLayout->addStretch();scroll->setWidget(rows);listLayout->addWidget(scroll,1);windowBody->addWidget(windowList,5);
    connect(mask,&QAbstractButton::toggled,this,[this](bool x){if(!updating){doc.mask=x;refreshSelection();view->invalidate();}});connect(guides,&QAbstractButton::toggled,this,[this](bool x){if(!updating){doc.guides=x;view->invalidate();}});
    connect(place,&QPushButton::clicked,this,[this]{node().activeWindow()=node().windowAt(doc.time);auto &w=node().activeWindow();w.center=view->camera.target;float r=(view->camera.eye-view->camera.target).length()*.18f;w.radius={r,r,r};w.enabled=true;recordWindowEdit();});
    windowParams=new QWidget;auto coords=new QGridLayout(windowParams);coords->setContentsMargins(14,8,14,8);coords->setHorizontalSpacing(6);coords->setVerticalSpacing(6);coords->addWidget(sectionTitle("Transform"),0,0,1,6);
    auto windowTransaction=[this](ParameterControl *control){
        connect(control,&ParameterControl::editStarted,this,[this]{setPlaying(false);flushHistory();parameterEditing=true;});
        connect(control,&ParameterControl::editFinished,this,[this]{parameterEditing=false;flushHistory();});
    };
    QStringList fieldNames={"Pos X","Pos Y","Pos Z","Size X","Size Y","Size Z","Rot X","Rot Y","Rot Z"};
    for(int row=0;row<3;row++)for(int k=0;k<3;k++){
        int i=row*3+k;auto control=new ParameterControl(fieldNames[i],row==1?.001:-10000,10000,row==2?1:.01,row==2?2:3);
        control->setObjectName(QString("windowParameter_%1").arg(i));windowTransaction(control);
        control->setToolTip(QString("%1 · 名称和数值均可左右拖动，Shift 精调").arg(fieldNames[i]));
        auto f=control->spinBox();f->setMaximumWidth(66);windowControls.push_back(f);coords->addWidget(control,row+1,k*2,1,2);
        connect(control,&ParameterControl::valueChanged,this,[this,i](double x){if(updating)return;node().activeWindow()=node().windowAt(doc.time);QVector3D *v[]={&node().activeWindow().center,&node().activeWindow().radius,&node().activeWindow().rotation};(*v[i/3])[i%3]=x;recordWindowEdit();});
    }
    auto featherControl=new ParameterControl("Inside",0,1,.005,3);windowTransaction(featherControl);featherControl->setObjectName("windowParameter_9");
    featherControl->setToolTip("从所选形状边界向内羽化的比例 · 名称和数值均可左右拖动，Shift 精调");windowControls.push_back(featherControl->spinBox());coords->addWidget(sectionTitle("Softness"),4,0,1,6);coords->addWidget(featherControl,5,0,1,2);
    connect(featherControl,&ParameterControl::valueChanged,this,[this](double x){if(!updating){node().activeWindow().feather=x;edited();}});
    auto outerControl=new ParameterControl("Outside",0,1,.005,3);windowTransaction(outerControl);outerControl->setObjectName("windowParameter_10");
    outerControl->setToolTip("从形状边界向外扩展羽化的比例 · 不改变原始尺寸");windowControls.push_back(outerControl->spinBox());coords->addWidget(outerControl,5,2,1,2);
    connect(outerControl,&ParameterControl::valueChanged,this,[this](double x){if(!updating){node().activeWindow().featherOut=x;edited();}});
    for(int c=0;c<6;c+=2)coords->setColumnStretch(c,1);coords->setRowStretch(6,1);windowBody->addWidget(windowParams,7);paletteStack->addWidget(windowTab);
    auto trackerTab=new QWidget;auto tl=panel(trackerTab);auto trackingBar=bar(tl,30);auto trackerTools=new QStackedWidget;trackerTools->setFixedHeight(26);trackingBar->addWidget(trackerTools);
    auto clipTools=new QWidget;auto ct=new QHBoxLayout(clipTools);ct->setContentsMargins(0,0,0,0);ct->setSpacing(2);
    auto stepBack=button("|◀");auto reverse=button("◀");auto halt=button("■");auto bothWays=button("◀▶");auto trackForward=button("▶");auto stepForward=button("▶|");
    stepBack->setToolTip("向前跟踪一帧");reverse->setToolTip("从当前帧向前跟踪至片头");halt->setToolTip("停止跟踪");bothWays->setToolTip("从当前帧双向跟踪");trackForward->setToolTip("从当前帧向后跟踪至片尾");stepForward->setToolTip("向后跟踪一帧");
    for(auto b:{stepBack,reverse,halt,bothWays,trackForward,stepForward}){b->setFixedWidth(30);ct->addWidget(b);}
    connect(stepBack,&QPushButton::clicked,this,[this]{startTracking(-1,true);});connect(reverse,&QPushButton::clicked,this,[this]{startTracking(-1);});connect(halt,&QPushButton::clicked,this,[this]{if(trackCancel){trackCancel->store(true);trackerLabel->setText("Stopping…");}});
    connect(bothWays,&QPushButton::clicked,this,[this]{startTracking(1,false,true);});connect(trackForward,&QPushButton::clicked,this,[this]{startTracking(1);});connect(stepForward,&QPushButton::clicked,this,[this]{startTracking(1,true);});
    trackerTools->addWidget(clipTools);
    auto frameTools=new QWidget;trackFrameTools=frameTools;auto ft=new QHBoxLayout(frameTools);ft->setContentsMargins(0,0,0,0);ft->setSpacing(2);
    auto prevKey=button("‹ ◆");auto key=button("◆");auto nextKey=button("◆ ›");auto removeKey=button("− Key");auto clearKeys=button("Clear");key->setToolTip("在当前帧添加/更新关键帧");prevKey->setToolTip("上一个关键帧");nextKey->setToolTip("下一个关键帧");removeKey->setToolTip("删除当前帧关键帧");clearKeys->setToolTip("清空动画，保留当前姿态");
    for(auto b:{prevKey,key,nextKey,removeKey,clearKeys})ft->addWidget(b);autoKey=new QCheckBox("Auto key");autoKey->setToolTip("开启后编辑 Window 变换会添加关键帧；已有动画始终编辑当前帧");ft->addSpacing(6);ft->addWidget(autoKey);
    trackerTools->addWidget(frameTools);trackingBar->addSpacing(10);
    const QStringList axisNames={"Pan X","Tilt Y","Depth Z"},axisColors={"#3fcf6a","#4f8dff","#e052c9"};
    for(int c=0;c<3;c++){auto box=new QCheckBox(axisNames[c]);box->setChecked(true);box->setStyleSheet(QString("QCheckBox {color:%1;}").arg(axisColors[c]));box->setToolTip("参与跟踪并在曲线中显示该轴；未勾选的轴保持原有位置");trackAxes[c]=box;trackingBar->addWidget(box);connect(box,&QCheckBox::toggled,this,[this,c](bool on){trackerGraph->visible[c]=on;trackerGraph->update();});}
    trackRotate=new QCheckBox("Rotate");trackRotate->setStyleSheet("QCheckBox {color:#e8d24a;}");trackZoom=new QCheckBox("Zoom");trackZoom->setStyleSheet("QCheckBox {color:#f08a3c;}");
    for(auto box:{trackRotate,trackZoom}){box->setToolTip("实验性：同时估计 Window 的旋转 / 缩放。适合轮廓清楚的立体物体；平面、稀疏或很小的区域容易漂移。未勾选时保留手动关键帧。");trackingBar->addWidget(box);}
    trackingBar->addStretch();auto clipMode=button("Clip");auto frameMode=button("Frame");auto modeGroup=new QButtonGroup(this);
    for(auto b:{clipMode,frameMode}){b->setCheckable(true);b->setObjectName("segment");modeGroup->addButton(b);trackingBar->addWidget(b);}trackingBar->setSpacing(7);
    clipMode->setChecked(true);clipMode->setToolTip("Clip：对整段做高斯运动跟踪");frameMode->setToolTip("Frame：逐帧手动打关键帧");
    connect(clipMode,&QPushButton::toggled,this,[trackerTools](bool on){trackerTools->setCurrentIndex(on?0:1);});
    connect(key,&QPushButton::clicked,this,[this]{node().activeWindow()=node().windowAt(doc.time);node().setWindowKey(doc.time);edited();refresh();});
    connect(prevKey,&QPushButton::clicked,this,[this]{setPlaying(false);for(auto it=node().activeWindowKeys().rbegin();it!=node().activeWindowKeys().rend();++it)if(it->time<doc.time-.001f){setTime(it->time);break;}});
    connect(nextKey,&QPushButton::clicked,this,[this]{setPlaying(false);for(auto &key:node().activeWindowKeys())if(key.time>doc.time+.001f){setTime(key.time);break;}});
    trackerGraph=new TrackerGraph;trackerGraph->document=&doc;tl->addWidget(trackerGraph,1);connect(trackerGraph,&TrackerGraph::seek,this,[this](float t){setPlaying(false);setTime(t);});
    auto trackerBottom=bar(tl,28);trackerLabel=caption("No tracking data");trackerBottom->addWidget(trackerLabel,1);auto method=new QComboBox;method->addItem("3D Gaussian Tracker");method->setToolTip("世界坐标三维跟踪：用高斯自身轨迹预测，再与起始帧的主体点云模板做稳健配准（不累积漂移）。\n不是 AI 主体分割或图像光流；请检查轨迹。旋转 / 缩放为可选实验项。");trackerBottom->addWidget(method);
    connect(removeKey,&QPushButton::clicked,this,[this]{auto pose=node().windowAt(doc.time);if(node().removeWindowKey(doc.time,.5f/view->scene->fps)){node().activeWindow()=pose;edited();refresh();}});connect(clearKeys,&QPushButton::clicked,this,[this]{node().activeWindow()=node().windowAt(doc.time);node().activeWindowKeys().clear();edited();refresh();});paletteStack->addWidget(trackerTab);
    buildSelectionUi();
    bottom->addWidget(palettePanel);auto scopePanel=new QWidget;auto spl=panel(scopePanel);auto sh=bar(spl,24);sh->addWidget(new QLabel("Scopes"));sh->addStretch();auto scopeMode=new QComboBox;scopeMode->setObjectName("scopeMode");scopeMode->addItems({"Waveform","RGB Parade","Vectorscope","Histogram","CIE Chromaticity"});sh->addWidget(scopeMode);auto scopeLayout=new QComboBox;scopeLayout->setObjectName("scopeLayout");scopeLayout->addItems({"1","2","4"});scopeLayout->setToolTip("示波器布局：单图、双图、四图");sh->addWidget(scopeLayout);scopes=new ScopesWidget;scopes->setToolTip("完整视口 RGBA16F 浮点像素在 GPU 统计，1024 档；负值、超范围值单独计数。CIE 使用线性 Rec.709 参考假设，源颜色空间尚未标定。\n光谱轨迹数据：CIE (2019), DOI 10.25039/CIE.DS.mifmy4x4，CC BY-SA 4.0。");spl->addWidget(scopes,1);connect(scopeMode,qOverload<int>(&QComboBox::currentIndexChanged),scopes,&ScopesWidget::setMode);connect(scopes,&ScopesWidget::modeChanged,scopeMode,&QComboBox::setCurrentIndex);connect(scopeLayout,qOverload<int>(&QComboBox::currentIndexChanged),this,[this](int i){scopes->setLayoutCount(i==0?1:i==1?2:4);});bottom->addWidget(scopePanel);bottom->setSizes({780,660});bottom->setStretchFactor(0,1);bottom->setStretchFactor(1,1);
    auto footer=bar(root,29);auto brand=new QLabel("SplatLight");brand->setStyleSheet("font-weight:600;font-size:12px;");footer->addWidget(brand);footer->addStretch();auto colorPage=new QLabel("◉   Color");colorPage->setStyleSheet("color:#eee;border-bottom:2px solid #f44847;padding:4px 35px;");footer->addWidget(colorPage);footer->addStretch();footer->addWidget(caption("RGB Gaussian Studio"));
    statusLabel=new QLabel("就绪");statsLabel=new QLabel;statusBar()->addWidget(statusLabel,1);statusBar()->addPermanentWidget(statsLabel);statusBar()->setSizeGripEnabled(false);setPalette(0);
    auto shortcut=[this](QString key,std::function<void()> f){auto s=new QShortcut(QKeySequence(key),this);s->setAutoRepeat(false);connect(s,&QShortcut::activated,this,std::move(f));connect(qApp,&QApplication::focusChanged,s,[s](QWidget *,QWidget *w){bool text=false;for(auto p=w;p;p=p->parentWidget())if(qobject_cast<QLineEdit*>(p)||qobject_cast<QAbstractSpinBox*>(p)||qobject_cast<QTextEdit*>(p)||qobject_cast<QPlainTextEdit*>(p))text=true;s->setEnabled(!text);});};
    shortcut("Space",[this]{setPlaying(!playback.isActive());});shortcut("Shift+H",[this]{mask->toggle();});shortcut("F",[this]{view->resetCamera();});
    shortcut("Right",[this]{setPlaying(false);setTime(doc.time+1/view->scene->fps);});shortcut("Left",[this]{setPlaying(false);setTime(doc.time-1/view->scene->fps);});
}
void MainWindow::setPalette(int i){paletteStack->setCurrentIndex(i);paletteButtons[i]->setChecked(true);paletteTitle->setText(QStringList{"Primaries - Color Wheels","Window","Tracker - Window","Magic Mask"}[i]);view->selectionTool=i==3?selectionMode:-1;view->windowEditingEnabled=i!=3;view->setCursor(i==3?Qt::CrossCursor:Qt::ArrowCursor);view->invalidate();}
void MainWindow::addWindow(sl::WindowShape shape){
    if(tracking)return;
    auto &n=node();bool reuse=n.extraWindows.empty()&&!n.window.enabled&&n.windowKeys.empty();
    if(!reuse&&n.windowCount()>=sl::MaxWindows){statusLabel->setText("每个节点最多 8 个 Window。");return;}
    flushHistory();sl::Window w=n.windowAt(doc.time);w.shape=shape;w.enabled=true;w.inverted=false;
    if(reuse){w.center=view->camera.target;float r=(view->camera.eye-view->camera.target).length()*.18f;w.radius={r,r,r};n.window=w;n.selectedWindow=0;}
    else{n.extraWindows.push_back({w,{}});n.selectedWindow=n.windowCount()-1;}
    edited();flushHistory();refresh();
}
void MainWindow::selectWindow(int index){
    if(tracking||index<0||index>=node().windowCount())return;
    flushHistory();node().selectedWindow=index;
    // Window selection is editor state, not a new grading undo operation.
    history[historyIndex]["nodes"]=doc.json()["nodes"];refresh();
}
void MainWindow::deleteWindow(){
    if(tracking)return;flushHistory();auto &n=node();int index=n.selectedWindow;
    if(index>0)n.extraWindows.erase(n.extraWindows.begin()+index-1);
    else if(!n.extraWindows.empty()){n.window=n.extraWindows.front().window;n.windowKeys=n.extraWindows.front().keys;n.extraWindows.erase(n.extraWindows.begin());}
    else{n.window=sl::Window{};n.windowKeys.clear();}
    n.selectedWindow=std::clamp(index,0,n.windowCount()-1);edited();flushHistory();refresh();
}
void MainWindow::refreshWindow(){
    const auto &display=tracking&&view->document==&trackingDocument?trackingDocument.nodes[trackingDocument.selected]:node();
    auto w=display.windowAt(doc.time);bool old=updating;updating=true;
    const QStringList names={"Ellipsoid","Box","Cylinder"};
    for(int i=0;i<sl::MaxWindows;++i){
        bool exists=i<node().windowCount();windowRows[i]->setVisible(exists);if(!exists)continue;
        auto slot=node().windowAt(doc.time,i);int shape=std::clamp(int(slot.shape),0,2);
        auto choose=windowSelectButtons[i];if(choose->property("shapeIndex").toInt()!=shape){choose->setIcon(windowShapeIcon(shape));choose->setProperty("shapeIndex",shape);}choose->setText(names[shape]+QString(" %1").arg(i+1));bool selected=node().selectedWindow==i;choose->setChecked(selected);
        if(!choose->property("selectedStyle").isValid()||choose->property("selectedStyle").toBool()!=selected){
            choose->setStyleSheet(selected?"QPushButton {border:1px solid #efac49;background:#303137;}":"QPushButton {border:1px solid #414249;background:#27282d;}");choose->setProperty("selectedStyle",selected);
        }
        windowRowEnabled[i]->setChecked(slot.enabled);windowRowInverted[i]->setChecked(slot.inverted);
        windowRowInverted[i]->setEnabled(slot.enabled);
    }
    windowToolbar->setEnabled(!tracking);windowList->setEnabled(!tracking);
    clipTimeline->setEnabled(!tracking);scrubber->setEnabled(!tracking);trackerGraph->setEnabled(!tracking);trackFrameTools->setEnabled(!tracking);
    for(auto axis:trackAxes)axis->setEnabled(!tracking);trackRotate->setEnabled(!tracking);trackZoom->setEnabled(!tracking);
    for(auto b:windowShapeButtons)b->setEnabled(node().windowCount()<sl::MaxWindows);
    int shape=std::clamp(int(w.shape),0,2);
    for(int i=0;i<3;i++){
        QString size=shape==0?"椭球局部半径":shape==1?"长方体局部半边长":i==2?"椭圆柱局部 Z 轴半高":"椭圆柱截面局部半径";
        windowControls[3+i]->setToolTip(size+" "+QChar('X'+i)+" · 左右拖动调整，Shift 精调");
    }
    QVector3D v[]={w.center,w.radius,w.rotation};for(int i=0;i<9;i++)windowControls[i]->setValue(v[i/3][i%3]);windowControls[9]->setValue(w.feather);windowControls[10]->setValue(w.featherOut);
    windowParams->setEnabled(w.enabled&&!tracking);updating=old;trackerGraph->update();
    if(!tracking)trackerLabel->setText(node().activeWindowKeys().empty()?"No tracking data":QString("%1 keyframes").arg(node().activeWindowKeys().size()));
}
void MainWindow::attachCst(int index){
    if(tracking||index<0||index>=int(doc.nodes.size()))return;
    selectNode(index);effectsToggle->setChecked(true);
    if(node().cst)return;
    flushHistory();node().cst=sl::ColorSpaceTransform{};edited();flushHistory();refresh();
}
void MainWindow::refreshEffects(){
    const bool old=updating;updating=true;const auto &effect=node().cst;
    cstSettings->setVisible(effect.has_value());cstSettings->setEnabled(!tracking);
    cstStatus->setText(effect?QString("Node %1 · one CST effect").arg(doc.selected+1):QString("Node %1 · double-click or drag CST to a node").arg(doc.selected+1));
    if(effect){cstEnabled->setChecked(effect->enabled);cstAdaptation->setChecked(effect->chromaticAdaptation);const int values[]={int(effect->inputGamut),int(effect->inputTransfer),int(effect->outputGamut),int(effect->outputTransfer)};for(int i=0;i<4;i++)cstCombos[i]->setCurrentIndex(cstCombos[i]->findData(values[i]));}
    updating=old;
}
void MainWindow::refresh() {
    updating=true;const auto &n=node();sl::Wheel ws[]={n.lift,n.gamma,n.gain,n.offset};for(int i=0;i<4;i++){wheels[i]->setValue(ws[i]);masters[i]->setValue(ws[i].master);auto c=ws[i].value();for(int j=0;j<3;j++)channels[i*3+j]->setValue(c[j]);}
    float values[]={n.exposure,n.contrast,n.pivot,n.saturation*50,n.mix,n.temperature,n.tint,n.colorBoost,n.shadows,n.highlights,n.hue/3.6f+50,n.lumMix};for(int i=0;i<12;i++)primaryControls[i]->setValue(values[i]);refreshWindow();
    refreshEffects();refreshSelection();nodeEnabled->setChecked(n.enabled);mask->setChecked(doc.mask);guides->setChecked(doc.guides);bypassButton->setChecked(doc.bypass);
    nodeLabel->setText(QString("%1  /  %2").arg(doc.selected+1,2,10,QChar('0')).arg(n.name));graph->update();updating=false;refreshNodeActions();view->invalidate();updateTitle();
}
namespace {
constexpr auto NodeMime = "application/x-splatlight-node-v2+json";
constexpr auto LegacyNodeMime = "application/x-splatlight-node+json";
bool editingText() {
    for(auto w=QApplication::focusWidget();w;w=w->parentWidget())
        if(qobject_cast<QLineEdit*>(w)||qobject_cast<QAbstractSpinBox*>(w)||qobject_cast<QTextEdit*>(w)||qobject_cast<QPlainTextEdit*>(w))return true;
    return false;
}
// Reset only primary color controls. Authored masks and animation are independent.
void clearColor(sl::Node &n) {auto old=n;n=sl::Node{};n.name=old.name;n.enabled=old.enabled;n.window=old.window;n.windowKeys=old.windowKeys;n.extraWindows=old.extraWindows;n.selectedWindow=old.selectedWindow;n.cst=old.cst;n.id=old.id;n.selection=old.selection;n.alphaInputs=old.alphaInputs;n.alphaOperation=old.alphaOperation;n.alphaInvert=old.alphaInvert;n.maskOnly=old.maskOnly;}
}
void MainWindow::buildNodeActions() {
    auto menu=new QMenu("节点",this);menuBar()->insertMenu(menuBar()->actions().last(),menu);
    auto action=[this,menu](QString id,QString text,QString key,std::function<void()> fn,bool graphOnly=false){
        auto a=menu->addAction(text);a->setObjectName(id);a->setProperty("key",key);a->setProperty("graphOnly",graphOnly);a->setAutoRepeat(false);
        a->setShortcut(QKeySequence(key));a->setShortcutContext(graphOnly?Qt::WidgetShortcut:Qt::WindowShortcut);graph->addAction(a);
        connect(a,&QAction::triggered,this,[fn]{fn();});nodeActions.push_back(a);return a;
    };
    // Qt maps Ctrl to Command on macOS, and Alt to Option. Resolve's documented bindings.
    action("addSerial","添加串行节点（后方）","Alt+S",[this]{addNode();});
    action("addBefore","在当前节点前添加","Shift+S",[this]{addNode(-1);});
    action("appendNode","在处理链末尾追加","Alt+K",[this]{addNode(1);});
    action("duplicateNode","复制为新串行节点",{},[this]{duplicateNode();});
    menu->addSeparator();
    action("renameNode","节点标签…",{},[this]{renameNode();});
    action("toggleNode","启用 / 停用当前节点","Ctrl+D",[this]{toggleNode();});
    action("toggleAllNodes","旁路当前节点树","Alt+D",[this]{toggleAllNodes();})->setCheckable(true);
    action("bypassGrade","旁路全部调色","Shift+D",[this]{bypassButton->toggle();refreshNodeActions();})->setCheckable(true);
    menu->addSeparator();
    action("copyNode","复制节点调色与 Window","Ctrl+C",[this]{copyNode();},true);
    action("pasteNode","粘贴调色与 Window","Ctrl+V",[this]{pasteNode();},true);
    action("pasteColors","仅粘贴颜色（保留 Window）",{},[this]{pasteNode(true);});
    action("resetGrade","复位当前调色（保留 Window）","Shift+Home",[this]{resetGrade();});
    action("resetAllGrades","复位所有调色（保留节点与 Window）","Ctrl+Shift+Home",[this]{resetGrade(true);});
    action("resetNodes","复位全部调色与节点","Ctrl+Home",[this]{flushHistory();doc.nodes={sl::Node{}};doc.selected=0;graph->resetLayout();edited();flushHistory();refresh();});
    menu->addSeparator();
    action("deleteNode","删除当前节点","Backspace",[this]{deleteNode();},true)->setShortcuts({QKeySequence(Qt::Key_Backspace),QKeySequence(Qt::Key_Delete)});
    action("previousNode","选择前一个节点",{},[this]{selectNode(doc.selected-1);});
    action("nextNode","选择后一个节点",{},[this]{selectNode(doc.selected+1);});
    action("moveEarlier","处理顺序前移",{},[this]{moveNode(-1);});
    action("moveLater","处理顺序后移",{},[this]{moveNode(1);});
    action("arrangeNodes","自动排列节点",{},[this]{graph->resetLayout();});
    menu->addSeparator();auto limits=menu->addAction("串行处理 · 最多 16 个节点");limits->setEnabled(false);
    connect(graph,&NodeGraph::contextRequested,this,[this,menu](QPoint p){refreshNodeActions();menu->exec(p);});
    connect(menu,&QMenu::aboutToShow,this,&MainWindow::refreshNodeActions);
    connect(QApplication::clipboard(),&QClipboard::dataChanged,this,&MainWindow::refreshNodeActions);
    connect(qApp,&QApplication::focusChanged,this,[this](QWidget *,QWidget *){refreshNodeActions();});
}
void MainWindow::refreshNodeActions() {
    bool room=doc.nodes.size()<sl::MaxNodes,hasPaste=QApplication::clipboard()->mimeData()->hasFormat(NodeMime)||QApplication::clipboard()->mimeData()->hasFormat(LegacyNodeMime);
    for(auto a:nodeActions){auto id=a->objectName();
        if(id=="addSerial"||id=="addBefore"||id=="appendNode"||id=="duplicateNode")a->setEnabled(room);
        if(id=="deleteNode")a->setEnabled(doc.nodes.size()>1);
        if(id=="previousNode"||id=="moveEarlier")a->setEnabled(doc.selected>0);
        if(id=="nextNode"||id=="moveLater")a->setEnabled(doc.selected+1<int(doc.nodes.size()));
        if(id=="pasteNode"||id=="pasteColors")a->setEnabled(hasPaste);
        if(id=="bypassGrade"||id=="toggleAllNodes")a->setChecked(doc.bypass);
        if(!a->property("graphOnly").toBool())a->setShortcut(editingText()?QKeySequence():QKeySequence(a->property("key").toString()));
    }
}
void MainWindow::recordWindowEdit(){if(view->windowTransformEdit() && (autoKey->isChecked()||!node().activeWindowKeys().empty()))node().setWindowKey(doc.time);edited();refresh();}
namespace {
struct TrackingMailbox {
    std::mutex mutex;
    std::vector<sl::WindowKey> keys;
    sl::TrackProgress progress;
};
void applyTrackingKeys(sl::Node &target,const sl::Node &source,const std::vector<sl::WindowKey> &keys,
                       std::array<bool,3> axes,sl::TrackOptions options,float time){
    if(keys.empty())return;
    float lo=keys.front().time,hi=lo;for(const auto &k:keys){lo=std::min(lo,k.time);hi=std::max(hi,k.time);}
    auto &destination=target.activeWindowKeys();
    std::erase_if(destination,[lo,hi](const sl::WindowKey &k){return k.time>=lo-.001f&&k.time<=hi+.001f;});
    for(const auto &k:keys){
        auto prior=source.windowAt(k.time);auto &w=target.activeWindow();w.center=k.center;
        for(int c=0;c<3;c++)if(!axes[c])w.center[c]=prior.center[c];
        w.radius=k.radius;w.rotation=k.rotation;target.setWindowKey(k.time);
    }
    const auto tracked=target;
    for(const auto &k:source.activeWindowKeys())if(k.time>=lo&&k.time<=hi){
        auto &w=target.activeWindow();w=tracked.windowAt(k.time);
        if(!options.scale)w.radius=k.radius;if(!options.rotation)w.rotation=k.rotation;target.setWindowKey(k.time);
    }
    target.activeWindow()=target.windowAt(time);
}
}
void MainWindow::startTracking(int direction,bool singleFrame,bool bothWays){
    if(tracking||loading||!view->scene)return;
    if(!node().activeWindow().enabled){statusLabel->setText("请先启用并放置三维 Window，再开始跟踪。");setPalette(1);return;}
    std::array<bool,3> axes{trackAxes[0]->isChecked(),trackAxes[1]->isChecked(),trackAxes[2]->isChecked()};
    if(!axes[0]&&!axes[1]&&!axes[2]){statusLabel->setText("请至少勾选一个跟踪轴（Pan / Tilt / Depth）。");return;}
    auto scene=view->scene;float start=doc.time,end=direction>0?scene->duration:0;if(singleFrame)end=std::clamp(start+direction/scene->fps,0.f,scene->duration);
    if(std::abs(end-start)<1e-4f){if(bothWays)startTracking(-1);else statusLabel->setText("已在片段边界，无法继续跟踪。");return;}
    setPlaying(false);flushHistory();tracking=true;trackCancel=std::make_shared<std::atomic<bool>>(false);auto cancel=trackCancel;
    const auto source=node();int index=doc.selected,windowIndex=source.selectedWindow;quint64 version=revision,session=++trackingSession;
    sl::TrackOptions options;options.rotation=trackRotate->isChecked();options.scale=trackZoom->isChecked();
    view->windowEditingEnabled=false;trackerGraph->tracking=true;trackerGraph->progressStart=start;trackerGraph->progressTime=start;trackerGraph->progressMin=start;trackerGraph->progressMax=start;trackerGraph->completedFrames=0;trackerGraph->totalFrames=int(std::ceil(std::abs(end-start)*scene->fps))+1+(bothWays?int(std::ceil(start*scene->fps)):0);
    trackerLabel->setText("Preparing…");statusLabel->setText("正在三维跟踪，曲线与播放头随完成帧更新；按 ■ 取消。");refreshWindow();
    auto mailbox=std::make_shared<TrackingMailbox>();auto shown=std::make_shared<int>(0);auto poll=new QTimer(this);poll->setInterval(33);
    connect(poll,&QTimer::timeout,this,[this,mailbox,shown,cancel,scene,index,windowIndex,version,session,source,axes,options]{
        if(cancel->load()||session!=trackingSession)return;
        if(view->scene!=scene||revision!=version||doc.selected!=index||node().selectedWindow!=windowIndex){cancel->store(true);return;}
        std::vector<sl::WindowKey> keys;sl::TrackProgress progress;
        {std::lock_guard lock(mailbox->mutex);if(int(mailbox->keys.size())==*shown)return;keys=mailbox->keys;progress=mailbox->progress;*shown=int(keys.size());}
        trackingDocument=doc;auto &preview=trackingDocument.nodes[index];preview=source;applyTrackingKeys(preview,source,keys,axes,options,progress.key.time);trackingDocument.time=progress.key.time;
        view->document=&trackingDocument;trackerGraph->document=&trackingDocument;
        trackerGraph->completedFrames=progress.completedFrames;trackerGraph->totalFrames=progress.totalFrames;trackerGraph->progressTime=progress.key.time;trackerGraph->progressMin=keys.front().time;trackerGraph->progressMax=keys.front().time;for(const auto &k:keys){trackerGraph->progressMin=std::min(trackerGraph->progressMin,k.time);trackerGraph->progressMax=std::max(trackerGraph->progressMax,k.time);}
        trackerLabel->setText(QString("Tracking %1 / %2 · %3%").arg(progress.completedFrames).arg(progress.totalFrames).arg(int(100.f*progress.completedFrames/std::max(1,progress.totalFrames))));
        setTime(progress.key.time);trackerGraph->update();
        setProperty("trackingPreviewUpdates",property("trackingPreviewUpdates").toInt()+1);
    });poll->start();
    auto watcher=new QFutureWatcher<sl::TrackResult>(this);
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,poll,cancel,scene,index,windowIndex,version,session,axes,options,bothWays,start,source]{
        poll->stop();poll->deleteLater();if(session!=trackingSession){watcher->deleteLater();return;}view->document=&doc;trackerGraph->document=&doc;view->windowEditingEnabled=true;trackerGraph->tracking=false;tracking=false;trackCancel.reset();
        try{
            auto result=watcher->result();
            if(cancel->load()){statusLabel->setText("跟踪已取消，临时预览未写入工程。");if(view->scene==scene&&revision==version&&doc.selected==index)setTime(start);}
            else if(view->scene!=scene||revision!=version||doc.selected!=index||index>=int(doc.nodes.size())||doc.nodes[index].selectedWindow!=windowIndex){statusLabel->setText("工程已修改，未应用过期的跟踪结果。");}
            else if(result.keys.size()>1){
                float current=result.keys.back().time;if(bothWays)current=result.keys.front().time;else for(const auto &k:result.keys)if(std::abs(k.time-start)>std::abs(current-start))current=k.time;
                applyTrackingKeys(doc.nodes[index],source,result.keys,axes,options,current);
                setTime(current);edited();flushHistory();statusLabel->setText(result.message);
            }else statusLabel->setText(result.message);
        }catch(const std::exception &e){statusLabel->setText(QString("跟踪失败：%1").arg(e.what()));}
        refresh();watcher->deleteLater();
    });
    const int total=trackerGraph->totalFrames;
    watcher->setFuture(QtConcurrent::run([scene,source,start,end,cancel,options,mailbox,bothWays,total]{
        int completed=0;
        auto publish=[&](const sl::TrackProgress &p,int offset,bool skipInitial){
            if(skipInitial&&p.completedFrames==1)return;auto update=p;update.completedFrames=offset+p.completedFrames-(skipInitial?1:0);update.totalFrames=total;completed=update.completedFrames;
            std::lock_guard lock(mailbox->mutex);mailbox->keys.push_back(update.key);mailbox->progress=update;
        };
        auto forward=sl::trackWindow(*scene,source,start,end,scene->fps,[cancel]{return cancel->load();},options,[&](const sl::TrackProgress &p){publish(p,0,false);});
        if(!bothWays||cancel->load()||forward.keys.empty()||start<=0)return forward;
        const int offset=completed;
        auto reverse=sl::trackWindow(*scene,source,start,0,scene->fps,[cancel]{return cancel->load();},options,[&](const sl::TrackProgress &p){publish(p,offset,true);});
        forward.keys.insert(forward.keys.end(),reverse.keys.begin(),reverse.keys.end());
        std::sort(forward.keys.begin(),forward.keys.end(),[](const sl::WindowKey &a,const sl::WindowKey &b){return a.time<b.time;});
        forward.keys.erase(std::unique(forward.keys.begin(),forward.keys.end(),[](const sl::WindowKey &a,const sl::WindowKey &b){return std::abs(a.time-b.time)<1e-4f;}),forward.keys.end());
        forward.completed=forward.completed&&reverse.completed;forward.message=QString("正向：%1 · 反向：%2").arg(forward.message,reverse.message);return forward;
    }));
}
void MainWindow::edited(){++revision;dirty=true;if(!view->windowEditInProgress()&&!parameterEditing)historyTimer.start();view->invalidate();graph->update();trackerGraph->update();updateTitle();}
void MainWindow::flushHistory(){historyTimer.stop();auto state=doc.json();if(!history.empty() && history[historyIndex]["nodes"]==state["nodes"]){history[historyIndex]["selected"]=state["selected"];return;}history.resize(historyIndex+1);history.push_back(state);historyIndex=int(history.size())-1;if(history.size()>100){history.erase(history.begin());--historyIndex;}}
void MainWindow::undo(int direction){flushHistory();int i=historyIndex+direction;if(i<0 || i>=int(history.size()))return;++revision;historyIndex=i;auto state=sl::Document::fromJson(history[i]);doc.nodes=state.nodes;doc.selected=state.selected;graph->resetLayout();dirty=true;refresh();}
void MainWindow::selectNode(int i){if(i<0||i>=int(doc.nodes.size()))return;flushHistory();doc.selected=i;refresh();}
void MainWindow::addNode(int placement){
    if(doc.nodes.size()>=sl::MaxNodes){statusLabel->setText("最多支持 16 个串行节点。");return;}
    flushHistory();sl::Node n;n.name=QString("Grade %1").arg(doc.nodes.size()+1);
    int at=placement<0?doc.selected:placement>0?int(doc.nodes.size()):doc.selected+1;
    doc.nodes.insert(doc.nodes.begin()+at,n);doc.selected=at;graph->resetLayout();edited();flushHistory();refresh();
}
void MainWindow::deleteNode(){if(doc.nodes.size()==1){statusLabel->setText("至少保留一个节点；可使用复位当前调色。");return;}flushHistory();auto removed=node().id;for(auto &n:doc.nodes)n.alphaInputs.removeAll(removed);doc.nodes.erase(doc.nodes.begin()+doc.selected);doc.selected=std::min(doc.selected,int(doc.nodes.size())-1);graph->resetLayout();edited();flushHistory();refresh();}
void MainWindow::moveNode(int d){int next=doc.selected+d;if(next<0 || next>=int(doc.nodes.size()))return;flushHistory();std::swap(doc.nodes[next],doc.nodes[doc.selected]);doc.selected=next;graph->resetLayout();edited();flushHistory();refresh();}
void MainWindow::renameNode(){
    bool ok=false;auto name=QInputDialog::getText(this,"节点标签","名称",QLineEdit::Normal,node().name,&ok).trimmed();
    if(ok&&!name.isEmpty()&&name!=node().name){flushHistory();node().name=name;edited();flushHistory();refresh();}
}
void MainWindow::duplicateNode(){
    if(doc.nodes.size()>=sl::MaxNodes){statusLabel->setText("最多支持 16 个串行节点。");return;}
    flushHistory();auto copied=node();copied.id=sl::newIdentity();copied.name+=" Copy";doc.nodes.insert(doc.nodes.begin()+doc.selected+1,copied);++doc.selected;
    graph->resetLayout();edited();flushHistory();refresh();
}
void MainWindow::copyNode(){auto mime=new QMimeData;mime->setData(NodeMime,QJsonDocument(node().json()).toJson(QJsonDocument::Compact));QApplication::clipboard()->setMimeData(mime);statusLabel->setText("已复制当前节点的颜色、Window 和跟踪关键帧。");}
void MainWindow::pasteNode(bool colorsOnly){
    const auto mime=QApplication::clipboard()->mimeData();if(!mime->hasFormat(NodeMime)&&!mime->hasFormat(LegacyNodeMime))return;
    auto bytes=mime->data(mime->hasFormat(NodeMime)?NodeMime:LegacyNodeMime);if(bytes.size()>1024*1024)return;QJsonParseError error;
    auto parsed=QJsonDocument::fromJson(bytes,&error);if(error.error!=QJsonParseError::NoError||!parsed.isObject())return;
    try {
    auto pasted=sl::Node::fromJson(parsed.object());pasted.name=node().name;pasted.enabled=node().enabled;pasted.id=node().id;
    if(colorsOnly){pasted.selection=node().selection;pasted.alphaInputs=node().alphaInputs;pasted.alphaOperation=node().alphaOperation;pasted.alphaInvert=node().alphaInvert;pasted.maskOnly=node().maskOnly;pasted.window=node().window;pasted.windowKeys=node().windowKeys;pasted.extraWindows=node().extraWindows;pasted.selectedWindow=node().selectedWindow;}
    auto candidate=doc;candidate.nodes[doc.selected]=pasted;sl::alphaOrder(candidate);
    flushHistory();node()=std::move(pasted);edited();flushHistory();refresh();
    } catch(const std::exception &error) {statusLabel->setText(QString("无法粘贴节点：%1").arg(QString::fromUtf8(error.what())));}
}
void MainWindow::resetGrade(bool all){flushHistory();if(all){for(auto &n:doc.nodes)clearColor(n);}else clearColor(node());edited();flushHistory();refresh();}
void MainWindow::toggleNode(){flushHistory();node().enabled=!node().enabled;edited();flushHistory();refresh();}
void MainWindow::toggleAllNodes(){
    // One grade level currently exists, so tree bypass and global bypass coincide.
    // Keep individual enable states intact, including intentionally disabled nodes.
    bypassButton->toggle();
}
void MainWindow::setTime(float t){if(!view->scene)return;if(tracking&&(view->document!=&trackingDocument||std::abs(t-trackingDocument.time)>.001f))return;doc.time=std::clamp(t,0.f,view->scene->duration);scrubber->time=doc.time;scrubber->duration=view->scene->duration;scrubber->update();
    int rate=std::max(1,int(std::round(view->scene->fps))),f=int(std::round(doc.time*rate));timeLabel->setText(QString("%1:%2:%3:%4").arg(f/(rate*3600),2,10,QChar('0')).arg(f/(rate*60)%60,2,10,QChar('0')).arg(f/rate%60,2,10,QChar('0')).arg(f%rate,2,10,QChar('0')));
    clipTimeline->time=doc.time;clipTimeline->duration=view->scene->duration;clipTimeline->fps=view->scene->fps;clipTimeline->update();trackerGraph->duration=view->scene->duration;trackerGraph->fps=view->scene->fps;refreshWindow();view->invalidate(true);
}
void MainWindow::setPlaying(bool b){if(b && (!view->scene || view->scene->duration<=0 || loading || tracking))return;if(b){playStart=doc.time;playbackClock.restart();playback.start();}else playback.stop();playButton->setText(b?"Ⅱ":"▶");}
void MainWindow::updateTitle(){auto title=projectPath.isEmpty()?"Untitled":QFileInfo(projectPath).completeBaseName();setWindowTitle(QString("SplatLight%1 — %2").arg(dirty?" *":"").arg(title));projectLabel->setText(title+(dirty?"  •":""));}
void MainWindow::applyScene(std::shared_ptr<sl::Scene> s){cancelAnalysis();++revision;++trackingSession;if(trackCancel)trackCancel->store(true);trackCancel.reset();tracking=false;view->document=&doc;trackerGraph->document=&doc;view->windowEditingEnabled=true;trackerGraph->tracking=false;doc=sl::Document{};view->setScene(s);analysisPath.clear();analysisLoading=false;analysisError.clear();view->maxSigma=.06f;{QSignalBlocker block(screenLimit);screenLimit->setValue(6);}graph->resetLayout();projectPath.clear();dirty=false;history={doc.json()};historyIndex=0;historyTimer.stop();assetLabel->setText(s->path.isEmpty()?"DEMO / RGB COLOR FIELD":QFileInfo(s->path).fileName());setTime(0);refresh();}
void MainWindow::openAsset(QString path) {
    if(path.endsWith(".splatlight",Qt::CaseInsensitive)){loadProject(path);return;}
    loadScene(std::move(path));
}
void MainWindow::loadScene(QString path, std::optional<sl::Project> project, QString projectFile) {
    if(loading)return;setPlaying(false);loading=true;statusLabel->setText("正在读取浮点高斯数据…");
    auto watcher=new QFutureWatcher<std::shared_ptr<sl::Scene>>(this);
    // This request owns its already validated project; later UI state cannot
    // accidentally replace the payload associated with the asset being loaded.
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,project=std::move(project),projectFile=std::move(projectFile)]{
        loading=false;try {auto s=watcher->result();
            if(project)for(auto &saved:project->selections)if(saved.assetHash!=s->assetHash||!saved.weights||saved.weights->size()!=s->splats.size())throw std::runtime_error("工程内选区与原始素材不匹配（SHA-256 或高斯数量）。");
            applyScene(s);
            if(project){view->scene->savedSelections=project->selections;doc=project->document;view->camera=project->camera;view->maxSigma=project->maxSigma;{QSignalBlocker block(screenLimit);screenLimit->setValue(project->maxSigma*100);}projectPath=projectFile;history={doc.json()};historyIndex=0;setTime(doc.time);refresh();}
            statusLabel->setText(QString("载入 %1 个高斯 · %2 fps · %3 s%4 · SH%5").arg(QLocale().toString(qint64(s->splats.size()))).arg(s->fps).arg(s->duration,0,'f',2).arg(s->rejected?QString(" · 已隔离 %1 个无效记录").arg(s->rejected):"").arg(s->shDegree));
            // Plain PLY opens must restore analysis too, not only saved projects.
            QString features=project?project->analysisPath:QString();
            if(features.isEmpty()||!QFileInfo::exists(features)){
                for(auto candidate:{s->path+".slfeatures",QFileInfo(s->path).absolutePath()+"/"+QFileInfo(s->path).completeBaseName()+".slfeatures",analysisCachePath()})
                    if(QFileInfo::exists(candidate)){features=candidate;break;}
            }
            if(!features.isEmpty())loadFeatures(features,false);
            if(!smokeDirectory.isEmpty())runSmokeTest(smokeDirectory);
        }catch(const std::exception &e){statusLabel->setText("载入失败");if(!smokeDirectory.isEmpty()){qCritical("%s",e.what());qApp->exit(1);}else QMessageBox::critical(this,"无法载入",QString::fromUtf8(e.what()));}
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([path]{return sl::loadPly(path);}));
}
bool MainWindow::confirmDiscard(){if(view->drawingSelection||view->selectionInputPending){statusLabel->setText("正在处理笔画，请稍候再关闭或切换素材。");return false;}if(!dirty)return true;auto answer=QMessageBox::question(this,"保存调色工程？","当前工程有未保存的修改。",QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel);if(answer==QMessageBox::Save)return saveProject();return answer==QMessageBox::Discard;}
void MainWindow::closeEvent(QCloseEvent *e){if(confirmDiscard()){cancelAnalysis();if(trackCancel)trackCancel->store(true);e->accept();}else e->ignore();}
bool MainWindow::saveProject(bool choose) {
    if(view->drawingSelection||view->selectionInputPending||!pendingSelections.empty()){statusLabel->setText("请等本机分析与笔画处理完成再保存工程，或取消分析。");return false;}
    if(!view->scene || view->scene->path.isEmpty()){QMessageBox::information(this,"保存工程","请先打开一个实际 PLY 素材。");return false;}
    QString path=projectPath;if(path.isEmpty()||choose)path=QFileDialog::getSaveFileName(this,"保存 SplatLight 工程",projectPath,"SplatLight (*.splatlight)");if(path.isEmpty())return false;if(!path.endsWith(".splatlight"))path+=".splatlight";
    try {sl::Project p{doc,view->camera,view->scene->path,view->maxSigma,analysisPath};p.selections=sl::captureSelections(*view->scene,doc);sl::ProjectCodec::save(path,p);view->scene->savedSelections=p.selections;}
    catch(const std::exception &e){QMessageBox::critical(this,"保存失败",QString::fromUtf8(e.what()));return false;}
    projectPath=path;dirty=false;updateTitle();statusLabel->setText("工程已保存，原始 PLY 未修改。");return true;
}
void MainWindow::loadProject(QString path) {
    if(loading){statusLabel->setText("请等待当前素材载入完成。");return;}
    try {
        auto project=sl::ProjectCodec::load(path);
        if(!QFileInfo::exists(project.assetPath)){QMessageBox::critical(this,"素材缺失","找不到工程引用的 PLY：\n"+project.assetPath);return;}
        const auto asset=project.assetPath;loadScene(asset,std::move(project),path);
    }catch(const std::exception &e){QMessageBox::critical(this,"打开失败",QString::fromUtf8(e.what()));}
}
void MainWindow::bakePly() {
    if(!view->scene||loading||exporting)return;
    if(!sl::canBake(doc)){QMessageBox::information(this,"选区请保存为工程","Window、Magic Mask 和 alpha 图请保存为工程。当前 PLY 烘焙只支持全局颜色。");return;}
    if(view->scene->path.isEmpty())return;
    auto path=QFileDialog::getSaveFileName(this,"烘焙到新 PLY",QFileInfo(view->scene->path).absolutePath()+"/graded.ply","PLY (*.ply)");if(path.isEmpty())return;if(!path.endsWith(".ply"))path+=".ply";
    setPlaying(false);statusLabel->setText("正在导出… SH3 非线性效果将近似拟合。");auto scene=view->scene;auto document=doc;
    exporting=true;auto percent=std::make_shared<std::atomic<int>>(0);
    auto report=std::make_shared<sl::ExportReport>();
    auto watcher=new QFutureWatcher<QString>(this);connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,report]{exporting=false;auto err=watcher->result();if(err.isEmpty()) {
        QString message="已导出新的 PLY。";
        if(report->analytic||report->fitted)message+=QString(" 解析 %1 / 拟合 %2 个高斯；抽样 RGB RMSE %3，最大误差 %4（非像素指标）。")
            .arg(report->analytic).arg(report->fitted).arg(report->rmse(),0,'g',4).arg(report->maxError,0,'g',4);
        statusLabel->setText(message);
        if(report->fitted)QMessageBox::information(this,"SH3 近似烘焙完成",message+"\n非线性结果受 SH3 阶数限制；请检查实际机位画面。重新打开烘焙 PLY 时不要重复应用原调色。");
    }else QMessageBox::critical(this,"导出失败",err);watcher->deleteLater();});
    auto progressTimer=new QTimer(watcher);progressTimer->setInterval(500);
    connect(progressTimer,&QTimer::timeout,this,[this,percent]{statusLabel->setText(QString("正在烘焙 PLY… %1%").arg(percent->load()));});
    connect(watcher,&QFutureWatcherBase::finished,progressTimer,&QTimer::stop);progressTimer->start();
    watcher->setFuture(QtConcurrent::run([scene,document,path,report,percent]()->QString{try{*report=sl::exportPly(*scene,document,path,[percent](float p){percent->store(int(p*100));});QFile source(QFileInfo(scene->path).absolutePath()+"/"+QFileInfo(scene->path).completeBaseName()+".4dv.json");if(source.open(QIODevice::ReadOnly)){QSaveFile side(QFileInfo(path).absolutePath()+"/"+QFileInfo(path).completeBaseName()+".4dv.json");auto data=source.readAll();if(!side.open(QIODevice::WriteOnly)||side.write(data)!=data.size()||!side.commit())return "PLY 已导出，但播放元数据写入失败。";}return {};}catch(const std::exception &e){return QString::fromUtf8(e.what());}}));
}
void MainWindow::runSmokeTest(QString dir) {
    smokeDirectory=dir;if(loading)return;smokeDirectory.clear();QDir().mkpath(dir);
    setPlaying(false);doc=sl::Document{};doc.guides=false;history={doc.json()};historyIndex=0;setTime(3);refresh();
    struct Smoke {int stage=0,waits=0;QImage baseline,graded,animated,ellipsoidMask,boxMask;std::vector<sl::WindowKey> keys;QJsonObject report,expected,trackingBaseline,cancelBaseline;int updatesBefore=0;bool streamingCaptured=false,cancelIssued=false,scopeMeasuring=false;QElapsedTimer scopeClock;int scopeBefore=0,submitted=0,submittedBefore=0;std::vector<double> scopeLatencies;};
    auto state=std::make_shared<Smoke>();auto timer=new QTimer(this);timer->setInterval(350);
    connect(view,&QRhiWidget::frameSubmitted,timer,[state]{++state->submitted;});
    connect(view,&Viewport::scopesReady,timer,[state](const ScopeFrame &frame){if(state->scopeMeasuring)state->scopeLatencies.push_back(frame.latencyMs);});
    auto difference=[](const QImage &a,const QImage &b){
        if(a.size()!=b.size() || a.isNull() || b.isNull())return -1;
        int changed=0;for(int y=0;y<a.height();y+=3)for(int x=0;x<a.width();x+=3){auto p=a.pixelColor(x,y),q=b.pixelColor(x,y);if(std::abs(p.red()-q.red())+std::abs(p.green()-q.green())+std::abs(p.blue()-q.blue())>8)++changed;}return changed;
    };
    connect(timer,&QTimer::timeout,this,[this,dir,state,timer,difference]{
        if(loading){if(++state->waits>80){qCritical("Smoke test timed out loading project");qApp->exit(1);}return;}
        auto capture=[this]{return view->grabFramebuffer().convertToFormat(QImage::Format_RGB32);};
        switch(state->stage++) {
        case 0: {
            // Exercise editing transactions without changing the render comparison fixture.
            auto savedDoc=doc;auto savedHistory=history;int savedIndex=historyIndex;bool savedDirty=dirty;
            doc=sl::Document{};history={doc.json()};historyIndex=0;refresh();
            attachCst(0);bool effectsOk=node().cst.has_value()&&effectsPane->isVisible()&&findChild<QLineEdit*>("effectsSearch")&&findChild<QListWidget*>("effectsLibrary");int cstHistory=historyIndex;attachCst(0);effectsOk&=historyIndex==cstHistory;
            cstCombos[0]->setCurrentIndex(cstCombos[0]->findData(int(sl::ColorGamut::ACESAP1)));effectsOk&=node().cst->inputGamut==sl::ColorGamut::ACESAP1;
            auto cstSaved=doc.json();effectsOk&=sl::Document::fromJson(cstSaved).json()==cstSaved;
            try{sl::Project p;p.document=doc;p.assetPath=QDir(dir).absoluteFilePath("cst-fixture.ply");p.camera=view->camera;const auto path=dir+"/cst-roundtrip.splatlight";sl::ProjectCodec::save(path,p);effectsOk&=sl::ProjectCodec::load(path).document.json()==cstSaved;}catch(const std::exception &){effectsOk=false;}
            cstEnabled->setChecked(false);effectsOk&=!node().cst->enabled;undo(-1);effectsOk&=node().cst->enabled;
            cstReset->click();effectsOk&=*node().cst==sl::ColorSpaceTransform{};undo(-1);effectsOk&=node().cst->inputGamut==sl::ColorGamut::ACESAP1;
            auto effectDoc=doc;auto effectHistory=history;int effectHistoryIndex=historyIndex;addNode();effectsOk&=!node().cst&&cstSettings->isHidden();selectNode(0);effectsOk&=cstSettings->isVisible()&&cstCombos[0]->currentData().toInt()==int(sl::ColorGamut::ACESAP1);
            // Drop at the second node card; the selected first node must retain its authored effect.
            QMimeData effectMime;effectMime.setData("application/x-splatlight-cst","cst");QPoint dropPoint=graph->nodeCenter(1);
            QDragEnterEvent enter(dropPoint,Qt::CopyAction,&effectMime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(graph,&enter);QDropEvent drop(dropPoint,Qt::CopyAction,&effectMime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(graph,&drop);
            effectsOk&=doc.selected==1&&node().cst.has_value()&&doc.nodes[0].cst->inputGamut==sl::ColorGamut::ACESAP1;undo(-1);effectsOk&=!node().cst;doc=effectDoc;history=effectHistory;historyIndex=effectHistoryIndex;refresh();
            grab().save(dir+"/00-cst-effects.png");
            cstRemove->click();effectsOk&=!node().cst;undo(-1);effectsOk&=node().cst&&node().cst->inputGamut==sl::ColorGamut::ACESAP1;
            undo(-1);effectsOk&=node().cst&&node().cst->inputGamut==sl::ColorGamut::Rec709;undo(-1);effectsOk&=!node().cst;
            state->report["cstEffectsUiTransactions"]=effectsOk;effectsToggle->setChecked(false);
            auto clipboardBackup=new QMimeData;const auto clipboard=QApplication::clipboard();
            for(const auto &format:clipboard->mimeData()->formats())clipboardBackup->setData(format,clipboard->mimeData()->data(format));
            auto malformedNode=node().json();malformedNode["cst"]=QJsonObject{{"inputGamut","unsupported-gamut"}};auto malformedMime=new QMimeData;malformedMime->setData(NodeMime,QJsonDocument(malformedNode).toJson());clipboard->setMimeData(malformedMime);auto beforeBadPaste=doc.json();int beforeBadHistory=historyIndex;pasteNode();bool rejectedCst=doc.json()==beforeBadPaste&&historyIndex==beforeBadHistory;state->report["cstMalformedPasteRejected"]=rejectedCst;state->report["cstEffectsUiTransactions"]=state->report["cstEffectsUiTransactions"].toBool()&&rejectedCst;

            doc=sl::Document{};node().name="Tracked";node().exposure=.75f;node().temperature=20;node().tint=-8;node().colorBoost=12;node().shadows=18;node().highlights=-15;node().hue=35;node().lumMix=60;node().window.enabled=true;node().setWindowKey(1);node().window.center={2,3,4};node().setWindowKey(2);
            sl::WindowSlot spare;spare.window.enabled=true;spare.window.shape=sl::WindowShape::Box;spare.window.featherOut=.3f;node().extraWindows.push_back(spare);node().selectedWindow=1;node().activeWindow().center={-2,1,0};node().setWindowKey(4);auto authored=node().json();history={doc.json()};historyIndex=0;
            findChild<QAction*>("duplicateNode")->trigger();bool nodesOk=doc.nodes.size()==2&&node().windowKeys.size()==2&&node().extraWindows.size()==1&&node().selectedWindow==1;
            undo(-1);nodesOk&=doc.nodes.size()==1&&node().json()==authored;undo(1);nodesOk&=doc.nodes.size()==2&&doc.selected==1;
            resetGrade();nodesOk&=node().exposure==0&&node().temperature==0&&node().tint==0&&node().colorBoost==0&&node().shadows==0&&node().highlights==0&&node().hue==0&&node().lumMix==100&&node().extraWindows.size()==1&&node().selectedWindow==1&&node().activeWindowKeys().size()==1&&node().windowKeys.size()==2&&node().window.enabled;
            undo(-1);nodesOk&=node().exposure==.75f;copyNode();addNode(-1);nodesOk&=doc.selected==1&&doc.nodes.size()==3;
            pasteNode();nodesOk&=node().exposure==.75f&&node().windowKeys.size()==2;node().windowKeys.clear();node().window.enabled=false;
            pasteNode(true);nodesOk&=node().windowKeys.empty()&&!node().window.enabled&&node().extraWindows.size()==1&&node().selectedWindow==1&&node().activeWindowKeys().size()==1;undo(-1);undo(-1);
            addNode(1);nodesOk&=doc.selected==int(doc.nodes.size())-1;moveNode(-1);nodesOk&=doc.selected==int(doc.nodes.size())-2;
            auto beforeDelete=doc.json();deleteNode();undo(-1);nodesOk&=doc.json()==beforeDelete;
            toggleNode();nodesOk&=!node().enabled;const QJsonValue mixedNodes=doc.json().value("nodes");toggleAllNodes();nodesOk&=doc.bypass&&doc.json()["nodes"]==mixedNodes;toggleAllNodes();nodesOk&=!doc.bypass&&doc.json()["nodes"]==mixedNodes;undo(-1);nodesOk&=node().enabled;
            while(doc.nodes.size()<sl::MaxNodes)addNode();addNode();nodesOk&=doc.nodes.size()==sl::MaxNodes;
            while(doc.nodes.size()>1)deleteNode();deleteNode();nodesOk&=doc.nodes.size()==1&&doc.selected==0;
            state->report["nodeTransactions"]=nodesOk;
            // A terminal-launched smoke process may lack an active Qt window.
            // Establish the window before testing focus-dependent shortcuts.
            QApplication::setActiveWindow(this);
            primary[0]->setFocus();bool textShortcut=findChild<QAction*>("addBefore")->shortcut().isEmpty();
            graph->setFocus();bool graphShortcut=findChild<QAction*>("addBefore")->shortcut()==QKeySequence("Shift+S");
            state->report["nodeTextShortcutSuppressed"]=textShortcut;state->report["nodeGraphShortcutRestored"]=graphShortcut;nodesOk&=textShortcut&&graphShortcut;
            doc=sl::Document{};history={doc.json()};historyIndex=0;refresh();
            bool parametersOk=true,parameterResetOk=true;
            for(auto control:primaryControls){
                auto before=node().json();auto label=control->label();QPointF local=label->rect().center(),global=label->mapToGlobal(local.toPoint());
                auto mouse=[&](QEvent::Type type,QPointF delta,Qt::MouseButton button,Qt::MouseButtons buttons){QMouseEvent e(type,local+delta,global+delta,button,buttons,Qt::NoModifier);QApplication::sendEvent(label,&e);};
                mouse(QEvent::MouseButtonPress,{},Qt::LeftButton,Qt::LeftButton);
                mouse(QEvent::MouseMove,{-20,0},Qt::NoButton,Qt::LeftButton);
                mouse(QEvent::MouseButtonRelease,{-20,0},Qt::LeftButton,Qt::NoButton);
                parametersOk&=node().json()!=before&&!parameterEditing;undo(-1);parametersOk&=node().json()==before;
                mouse(QEvent::MouseButtonPress,{},Qt::LeftButton,Qt::LeftButton);
                mouse(QEvent::MouseMove,{-20,0},Qt::NoButton,Qt::LeftButton);
                mouse(QEvent::MouseButtonRelease,{-20,0},Qt::LeftButton,Qt::NoButton);
                const auto changed=node().json();
                mouse(QEvent::MouseButtonDblClick,{},Qt::LeftButton,Qt::LeftButton);
                parameterResetOk&=node().json()==before&&!parameterEditing;
                undo(-1);parameterResetOk&=node().json()==changed;
                undo(-1);parameterResetOk&=node().json()==before;
            }
            state->report["parameterResetUndo"]=parameterResetOk;parametersOk&=parameterResetOk;
            parametersOk&=primaryControls[3]->value()==50&&primaryControls[10]->value()==50&&primaryControls[11]->value()==100;
            node().window.enabled=true;setPalette(1);refresh();flushHistory();
            for(int i=0;i<11;++i){
                auto control=findChild<ParameterControl*>(QString("windowParameter_%1").arg(i));
                auto before=node().json();auto label=control->label();QPointF local=label->rect().center(),global=label->mapToGlobal(local.toPoint());
                auto mouse=[&](QEvent::Type type,QPointF delta,Qt::MouseButton button,Qt::MouseButtons buttons){QMouseEvent e(type,local+delta,global+delta,button,buttons,Qt::NoModifier);QApplication::sendEvent(label,&e);};
                mouse(QEvent::MouseButtonPress,{},Qt::LeftButton,Qt::LeftButton);
                QPointF delta(i==10?20:-20,0);
                mouse(QEvent::MouseMove,delta,Qt::NoButton,Qt::LeftButton);
                mouse(QEvent::MouseButtonRelease,delta,Qt::LeftButton,Qt::NoButton);
                parametersOk&=node().json()!=before&&!parameterEditing;undo(-1);parametersOk&=node().json()==before;
            }
            setPalette(0);state->report["parameterOperations"]=parametersOk;
            clipboard->setMimeData(clipboardBackup);doc=savedDoc;history=savedHistory;historyIndex=savedIndex;dirty=savedDirty;historyTimer.stop();graph->resetLayout();refresh();
            state->report["nodeOperations"]=nodesOk;
            state->baseline=capture();state->baseline.save(dir+"/01-neutral.png");int lit=0;
            for(int y=0;y<state->baseline.height();y+=3)for(int x=0;x<state->baseline.width();x+=3){auto c=state->baseline.pixelColor(x,y);if(c.red()+c.green()+c.blue()>40)++lit;}
            state->report["litSamples"]=lit;
            doc.nodes[0].exposure=.7f;doc.nodes[0].gain.x=.12f;edited();flushHistory();
            undo(-1);bool undoOk=doc.nodes[0].exposure==0;undo(1);state->report["undoRedo"]=undoOk && doc.nodes[0].exposure==.7f;refresh();break;
        }
        case 1: {
            state->graded=capture();state->graded.save(dir+"/02-grade.png");state->report["changedSamples"]=difference(state->baseline,state->graded);
            sl::Node n;n.name="Subject / Window";n.exposure=.8f;n.temperature=20;n.tint=10;n.colorBoost=20;n.shadows=10;n.highlights=-10;n.hue=8;n.lumMix=40;n.window.enabled=true;n.window.center=view->camera.target;n.window.radius={1.1f,1.1f,1.1f};n.setWindowKey(3);n.window.center+=QVector3D(.8f,.3f,0);n.setWindowKey(6);n.window=n.windowAt(3);doc.nodes.push_back(n);doc.selected=1;doc.guides=true;doc.mask=true;refresh();break;
        }
        case 2: {
            auto masked=capture();state->ellipsoidMask=masked;masked.save(dir+"/03-window-mask.png");grab().save(dir+"/04-interface.png");state->report["maskChangedSamples"]=difference(masked,state->graded);
            doc.mask=false;refresh();break;
        }
        case 3: {
            capture().save(dir+"/05-window-grade.png");grab().save(dir+"/06-interface-grade.png");
            auto restored=sl::Document::fromJson(doc.json());state->report["documentRoundtrip"]=restored.json()==doc.json();
            state->expected=doc.json();
            if(!view->scene->path.isEmpty()) {
                projectPath=dir+"/smoke.splatlight";bool saved=saveProject();state->report["projectSaved"]=saved;
                doc=sl::Document{};refresh();loadProject(projectPath);
            }else {state->report["projectSaved"]=true;}
            break;
        }
        case 4:
            state->report["projectReopened"]=doc.json()==state->expected;
            doc.bypass=true;doc.mask=false;doc.guides=false;setTime(3);refresh();break;
        case 5:
            state->report["bypassDifference"]=difference(state->baseline,capture());
            setTime(6);break;
        case 6: {
            auto later=capture();later.save(dir+"/07-time-6.png");state->report["timeChangedSamples"]=difference(state->baseline,later);
            state->report["gpuError"]=property("gpuError").toString();state->report["sceneCount"]=int(view->scene->splats.size());
#ifdef Q_OS_MACOS
            state->report["backend"]="Metal";
#else
            state->report["backend"]="D3D12";
#endif
            doc.bypass=false;doc.guides=true;setPalette(1);refresh();break;
        }
        case 7:
            grab().save(dir+"/08-window-panel.png");state->animated=capture();state->keys=node().windowKeys;
            node().window=node().windowAt(doc.time);node().windowKeys.clear();refresh();break;
        case 8:
            state->report["animatedWindowGpuDifference"]=difference(state->animated,capture());node().windowKeys=state->keys;setPalette(2);refresh();break;
        case 9: {
            grab().save(dir+"/09-tracker-panel.png");setTime(3);setPalette(1);doc.mask=true;
            auto before=node().json();windowShapeButtons[1]->click();
            bool changed=node().activeWindow().shape==sl::WindowShape::Box && node().windowCount()==2 && node().windowKeys.size()==state->keys.size();
            undo(-1);changed&=node().json()==before;undo(1);changed&=node().activeWindow().shape==sl::WindowShape::Box&&node().windowCount()==2;
            state->report["shapeSwitchUndo"]=changed;refresh();break;
        }
        case 10:
            state->boxMask=capture();state->boxMask.save(dir+"/10-box-mask.png");grab().save(dir+"/11-box-controls.png");
            state->report["boxMaskDifference"]=difference(state->ellipsoidMask,state->boxMask);
            windowShapeButtons[2]->click();refresh();break;
        case 11: {
            auto cylindrical=capture();cylindrical.save(dir+"/12-cylinder-mask.png");grab().save(dir+"/13-cylinder-controls.png");
            state->report["cylinderMaskDifference"]=difference(state->boxMask,cylindrical);
            auto saved=node().json();auto restored=sl::Node::fromJson(saved);state->report["shapeRoundtrip"]=restored.json()==saved;
            // One screen drag is one undo transaction, including authored keys.
            auto center=view->project(node().windowAt(doc.time).center);
            auto event=[this](QEvent::Type type,QPointF pos,Qt::MouseButton button,Qt::MouseButtons buttons){QMouseEvent e(type,pos,pos,button,buttons,Qt::NoModifier);QApplication::sendEvent(view,&e);};
            event(QEvent::MouseButtonPress,center,Qt::LeftButton,Qt::LeftButton);
            event(QEvent::MouseMove,center+QPointF(25,-10),Qt::NoButton,Qt::LeftButton);
            event(QEvent::MouseButtonRelease,center+QPointF(25,-10),Qt::LeftButton,Qt::NoButton);
            bool dragged=node().json()!=saved;undo(-1);state->report["gizmoUndo"]=dragged&&node().json()==saved;
            setTime(4.5f);auto g=sl::windowGizmo(node().windowAt(doc.time),view->camera,view->projection(),view->size());
            bool featherOk=false;
            for(auto h:g.handles)if(h.action==sl::GizmoAction::Feather){
                event(QEvent::MouseButtonPress,h.point,Qt::LeftButton,Qt::LeftButton);
                event(QEvent::MouseMove,h.point-h.direction*10,Qt::NoButton,Qt::LeftButton);
                event(QEvent::MouseButtonRelease,h.point-h.direction*10,Qt::LeftButton,Qt::NoButton);
                featherOk=node().activeWindow().feather>sl::Node::fromJson(saved).activeWindow().feather && node().activeWindowKeys().empty();
                undo(-1);featherOk&=node().json()==saved;break;
            }
            state->report["featherNoTransformKey"]=featherOk;setTime(3);
            selectWindow(0);node().activeWindow().featherOut=.2f;doc.mask=false;setPalette(0);refresh();break;
        }
        case 12:
            grab().save(dir+"/14-wheels-and-ellipsoid.png");setPalette(1);findChild<QComboBox*>("scopeLayout")->setCurrentIndex(2);refresh();break;
        case 13:
            if(!state->scopeClock.isValid()){state->scopeClock.start();state->scopeBefore=property("scopeFrames").toInt();state->submittedBefore=state->submitted;state->scopeMeasuring=true;setPlaying(true);--state->stage;break;}
            if(state->scopeClock.elapsed()<8000){--state->stage;break;}
            setPlaying(false);state->scopeMeasuring=false;
            state->report["scopeGuiHz"]=(property("scopeFrames").toInt()-state->scopeBefore)/(state->scopeClock.elapsed()/1000.);
            state->report["scopeGuiSubmissionFps"]=(state->submitted-state->submittedBefore)/(state->scopeClock.elapsed()/1000.);
            if(!state->scopeLatencies.empty()){auto values=state->scopeLatencies;std::sort(values.begin(),values.end());state->report["scopeGuiLatencyP95Ms"]=values[size_t((values.size()-1)*.95)];}
            setTime(3);
            grab().save(dir+"/15-windows-four-scopes.png");selectWindow(0);setTime(3);setPalette(2);
            state->trackingBaseline=node().json();state->updatesBefore=property("trackingPreviewUpdates").toInt();state->waits=0;startTracking(1,false,true);break;
        case 14:
            if(tracking){
                if(trackerGraph->completedFrames>1&&!state->streamingCaptured){
                    state->streamingCaptured=true;state->report["streamingAuthorUnchanged"]=node().json()==state->trackingBaseline;
                    state->report["streamingPlayhead"]=doc.time>3&&trackerGraph->document==&trackingDocument&&view->document==&trackingDocument;
                    grab().save(dir+"/16-live-tracking.png");
                }
                if(++state->waits>180){qCritical("Streaming tracking timed out");qApp->exit(2);return;}--state->stage;break;
            }
            state->report["streamingUpdates"]=property("trackingPreviewUpdates").toInt()-state->updatesBefore;
            state->report["trackingCommitted"]=node().json()!=state->trackingBaseline&&view->document==&doc&&trackerGraph->document==&doc;
            grab().save(dir+"/17-tracking-complete.png");undo(-1);state->report["trackingSingleUndo"]=node().json()==state->trackingBaseline;
            setTime(3);state->cancelBaseline=node().json();state->updatesBefore=property("trackingPreviewUpdates").toInt();state->waits=0;startTracking(1,false,true);break;
        case 15: {
            if(tracking){
                if(!state->cancelIssued&&property("trackingPreviewUpdates").toInt()>state->updatesBefore){trackCancel->store(true);state->cancelIssued=true;}
                if(++state->waits>180){qCritical("Tracking cancellation timed out");qApp->exit(2);return;}--state->stage;break;
            }
            state->report["trackingCancelSafe"]=state->cancelIssued&&node().json()==state->cancelBaseline&&view->document==&doc;
            setPalette(1);selectWindow(1);auto beforeDelete=node().json();deleteWindow();bool deleteOk=node().windowCount()==2;undo(-1);deleteOk&=node().json()==beforeDelete;
            state->report["windowDeleteUndo"]=deleteOk;findChild<QComboBox*>("scopeLayout")->setCurrentIndex(0);findChild<QComboBox*>("scopeMode")->setCurrentIndex(4);refresh();break;
        }
        case 16: {
            grab().save(dir+"/18-cie-scope.png");state->report["scopesFrames"]=property("scopeFrames").toInt();auto scopeSize=property("scopeSourceSize").toSize();state->report["scopeSourceWidth"]=scopeSize.width();state->report["scopeSourceHeight"]=scopeSize.height();
            state->report["multiWindowRoundtrip"]=sl::Node::fromJson(node().json()).json()==node().json();
            // Replacing an asset during tracking must detach the old preview
            // immediately; its delayed completion must not move the new playhead.
            selectWindow(0);setTime(3);startTracking(1);applyScene(sl::demoScene());setTime(1.25f);node().exposure=.13f;refresh();state->expected=doc.json();state->waits=0;break;
        }
        case 17: {
            if(++state->waits<3){--state->stage;break;}
            state->report["trackingSceneReplacementSafe"]=doc.json()==state->expected&&view->document==&doc&&trackerGraph->document==&doc&&!tracking&&view->windowEditingEnabled;
            auto &r=state->report;bool ok=r["cstEffectsUiTransactions"].toBool() && r["trackingSceneReplacementSafe"].toBool() && r["windowDeleteUndo"].toBool() && r["multiWindowRoundtrip"].toBool() && r["scopesFrames"].toInt()>5 && r["trackingCancelSafe"].toBool() && r["trackingSingleUndo"].toBool() && r["trackingCommitted"].toBool() && r["streamingAuthorUnchanged"].toBool() && r["streamingPlayhead"].toBool() && r["streamingUpdates"].toInt()>0 && r["parameterOperations"].toBool() && r["featherNoTransformKey"].toBool() && r["gizmoUndo"].toBool() && r["shapeRoundtrip"].toBool() && r["shapeSwitchUndo"].toBool() && r["boxMaskDifference"].toInt()>10 && r["cylinderMaskDifference"].toInt()>10 && r["animatedWindowGpuDifference"].toInt(-1)==0 && r["litSamples"].toInt()>100 && r["changedSamples"].toInt()>100 && r["maskChangedSamples"].toInt()>100 && r["timeChangedSamples"].toInt()>100 && r["bypassDifference"].toInt()==0 && r["undoRedo"].toBool() && r["nodeOperations"].toBool() && r["documentRoundtrip"].toBool() && r["projectSaved"].toBool() && r["projectReopened"].toBool() && r["gpuError"].toString().isEmpty();r["passed"]=ok;
            QFile report(dir+"/smoke.json");if(report.open(QIODevice::WriteOnly))report.write(QJsonDocument(r).toJson());
            dirty=false;timer->stop();qInfo().noquote()<<QJsonDocument(r).toJson(QJsonDocument::Compact);qApp->exit(ok?0:1);break;
        }
        }
    });timer->start();
}
