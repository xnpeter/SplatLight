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
#include <cmath>
#include <QStackedWidget>
#include <QComboBox>
#include <QButtonGroup>
#include <QFrame>
#include <QPainter>
#include <atomic>
#include <QResizeEvent>
#include <QClipboard>
#include <QMimeData>
#include <QLineEdit>
#include <QTextEdit>
#include <QPlainTextEdit>

static QPushButton *button(QString text,QWidget *parent=nullptr) {auto b=new QPushButton(text,parent);b->setCursor(Qt::PointingHandCursor);b->setMinimumHeight(22);return b;}
static QDoubleSpinBox *spin(double min,double max,double step,int decimals=2) {
    auto b=new LadderSpinBox;b->setRange(min,max);b->setSingleStep(step);b->setDecimals(decimals);b->setKeyboardTracking(false);b->setButtonSymbols(QAbstractSpinBox::NoButtons);b->setFixedHeight(21);b->setMinimumWidth(42);b->setMaximumWidth(66);b->setAlignment(Qt::AlignCenter);return b;
}
static QLabel *caption(QString text){auto l=new QLabel(text);l->setStyleSheet("color:#95959a;font-size:11px;");return l;}
static QLabel *fieldLabel(QString text){auto l=caption(text);l->setAlignment(Qt::AlignRight|Qt::AlignVCenter);return l;}
static QLabel *sectionTitle(QString text){auto l=new QLabel(text);l->setStyleSheet("color:#c9c9cc;font-size:11px;");return l;}
static QIcon glyph(int kind) {
    QPixmap pm(56,44);pm.setDevicePixelRatio(2);pm.fill(Qt::transparent);QPainter p(&pm);p.setRenderHint(QPainter::Antialiasing);QPen pen(QColor("#d6d6d8"),1.4);p.setPen(pen);
    if(kind==0){p.drawEllipse(QRectF(7,4,14,14));p.setPen(QPen(QColor("#d6d6d8"),.9));p.drawEllipse(QRectF(7,9,14,4));}
    else if(kind==1){p.drawEllipse(QRectF(8,5,12,12));p.setBrush(QColor("#d6d6d8"));p.drawPie(QRectF(8,5,12,12),90*16,180*16);}
    else if(kind==2){p.drawRect(QRectF(7,4,14,14));p.setPen(Qt::NoPen);p.setBrush(QColor("#d6d6d8"));p.drawEllipse(QRectF(11,8,6,6));}
    else {p.drawEllipse(QPointF(14,11),5,5);p.drawLine(QPointF(14,2),QPointF(14,6));p.drawLine(QPointF(14,16),QPointF(14,20));p.drawLine(QPointF(5,11),QPointF(9,11));p.drawLine(QPointF(19,11),QPointF(23,11));}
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
    auto scopeTimer=new QTimer(this);scopeTimer->setInterval(500);connect(scopeTimer,&QTimer::timeout,this,[this]{if(!view->scene||!scopeDirty||!isVisible())return;scopeDirty=false;view->requestPreview();});scopeTimer->start();
    connect(view,&Viewport::previewReady,this,[this](const QImage &frame){if(!frame.isNull()){scopes->setImage(frame);graph->setThumbnail(frame);}},Qt::QueuedConnection);
    applyScene(sl::demoScene());
}
void MainWindow::buildUi() {
    auto file=menuBar()->addMenu("文件");
    auto open=file->addAction("打开 PLY…");open->setShortcut(QKeySequence::Open);
    connect(open,&QAction::triggered,this,[this]{if(!confirmDiscard())return;auto p=QFileDialog::getOpenFileName(this,"打开 SH0 Gaussian PLY",{},"Gaussian PLY (*.ply)");if(!p.isEmpty())openAsset(p);});
    auto openProject=file->addAction("打开工程…");connect(openProject,&QAction::triggered,this,[this]{if(!confirmDiscard())return;auto p=QFileDialog::getOpenFileName(this,"打开 SplatLight 工程",{},"SplatLight (*.splatlight)");if(!p.isEmpty())loadProject(p);});
    auto save=file->addAction("保存工程");save->setShortcut(QKeySequence::Save);connect(save,&QAction::triggered,this,[this]{saveProject();});
    auto saveAs=file->addAction("工程另存为…");saveAs->setShortcut(QKeySequence::SaveAs);connect(saveAs,&QAction::triggered,this,[this]{saveProject(true);});
    file->addSeparator();auto bake=file->addAction("烘焙全局颜色为新 PLY…");connect(bake,&QAction::triggered,this,&MainWindow::bakePly);
    auto edit=menuBar()->addMenu("编辑");auto undoAction=edit->addAction("撤销");undoAction->setShortcut(QKeySequence::Undo);connect(undoAction,&QAction::triggered,this,[this]{undo(-1);});
    auto redo=edit->addAction("重做");redo->setShortcut(QKeySequence::Redo);connect(redo,&QAction::triggered,this,[this]{undo(1);});
    auto help=menuBar()->addMenu("帮助");connect(help->addAction("操作与原型边界"),&QAction::triggered,this,[this]{QMessageBox::information(this,"SplatLight 0.1",QString::fromUtf8(
        "左拖：旋转相机；右拖或 Shift 拖：平移；滚轮：推拉。\n拖 Window 中心十字或 Alt+左拖：移动 Window；Alt+滚轮：缩放。\nSpace：播放；左右方向键：逐帧；Shift+D：旁路；Shift+H：遮罩预览；F：重置相机。\n节点菜单列出所有节点操作与快捷键；右键节点打开菜单，双击改名。色轮双击：复位偏色；Shift：精调。\n\n这是高斯级 RGB 调色原型，LGG 使用自己的明确数学定义，不等同于 Resolve 的数值。\n素材保持训练 RGB 编码；尚未接入 OCIO、HDR 或显示器校准。\n三维 Window 保存在工程中。只有不含有效 Window 的全局调色可烘焙为固定 SH0。\n最多 16 个串行节点；暂不支持并行、图层混合、Outside、Splitter/Combiner 节点。\n拖动节点只调整布局；用处理顺序菜单改变串行顺序。复制与粘贴含 Window 及跟踪数据；仅粘贴颜色可保留目标跟踪。\n常用快捷键参考 Resolve Color 页；尚非完整功能或行为复刻。当前只有一个节点树，Alt+D 与 Shift+D 均旁路调色，保留单节点启停状态。输入文字或数值时不触发节点快捷键。Mac Metal 为首测目标；Windows D3D12 需实机验证。"));});
    auto central=new QWidget;setCentralWidget(central);auto root=panel(central);
    auto top=bar(root,33);auto import=button("▣  Media Pool");connect(import,&QPushButton::clicked,open,&QAction::trigger);top->addWidget(import);
    auto projects=button("Open Project");connect(projects,&QPushButton::clicked,openProject,&QAction::trigger);top->addWidget(projects);
    saveButton=button("Save");connect(saveButton,&QPushButton::clicked,this,[this]{saveProject();});top->addWidget(saveButton);top->addStretch();
    projectLabel=new QLabel("Untitled");projectLabel->setStyleSheet("font-weight:600;color:#e0e0e1;");top->addWidget(projectLabel);top->addStretch();
    auto exportButton=button("↥  Export PLY");connect(exportButton,&QPushButton::clicked,this,&MainWindow::bakePly);top->addWidget(exportButton);top->addWidget(caption("Nodes  ·  Color"));
    auto split=new QSplitter(Qt::Horizontal);split->setHandleWidth(2);root->addWidget(split,1);
    auto viewerPanel=new QWidget;auto vl=panel(viewerPanel);auto meta=bar(vl,26);
    auto reset=button("Fit  ⌖");reset->setToolTip("重置机位 F");meta->addWidget(reset);assetLabel=new QLabel;assetLabel->setAlignment(Qt::AlignCenter);assetLabel->setStyleSheet("font-size:11px;");meta->addWidget(assetLabel,1);
    auto giantFilter=new QCheckBox("Filter");giantFilter->setChecked(true);giantFilter->setToolTip("预览巨点过滤：隐藏投影标准差超过画面高度 6% 的高斯。会隐藏合法大高斯，不写入 PLY。");meta->addWidget(giantFilter);
    view=new Viewport;view->document=&doc;vl->addWidget(new ViewerMatte(view),1);connect(reset,&QPushButton::clicked,view,&Viewport::resetCamera);
    connect(giantFilter,&QCheckBox::toggled,this,[this](bool on){view->maxSigma=on?.06f:0;view->invalidate();});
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
    graph=new NodeGraph;graph->document=&doc;nl->addWidget(graph,1);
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
    QStringList tabNames={"Primaries - Color Wheels","Window","Tracker - Window"};
    for(int i=0;i<3;i++){auto b=button("");b->setIcon(paletteIcon(i));b->setIconSize(QSize(28,24));b->setFixedSize(49,31);b->setToolTip(tabNames[i]);b->setCheckable(true);b->setObjectName("paletteButton");group->addButton(b,i);paletteButtons.push_back(b);tools->addWidget(b);connect(b,&QPushButton::toggled,this,[this,i](bool checked){if(checked)setPalette(i);});}tools->addStretch();tools->addWidget(caption("3D GAUSSIAN COLOR"));
    auto bottom=new QSplitter(Qt::Horizontal);bottom->setHandleWidth(2);bottom->setFixedHeight(280);root->addWidget(bottom);
    auto palettePanel=new QWidget;auto pl=panel(palettePanel);auto ph=bar(pl,24);paletteTitle=new QLabel(tabNames[0]);paletteTitle->setStyleSheet("font-weight:600;");ph->addWidget(paletteTitle);ph->addStretch();auto resetGrade=button("↶");resetGrade->setToolTip("复位当前节点调色；保留 Window 和关键帧");ph->addWidget(resetGrade);
    connect(resetGrade,&QPushButton::clicked,this,[this]{this->resetGrade();});
    paletteStack=new QStackedWidget;pl->addWidget(paletteStack,1);
    auto grading=new QWidget;auto gl=panel(grading);auto basicTop=bar(gl,29);
    QStringList labels={"Exposure","Contrast","Pivot","Saturation","Key Output"};double lo[]={-8,0,.01,0,0},hi[]={8,3,1,3,1},step[]={.05,.02,.01,.02,.02};
    for(int k=0;k<5;k++){auto s=spin(lo[k],hi[k],step[k],k==1||k==2?3:2);primary.push_back(s);connect(s,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this,k](double x){if(updating)return;float *p[]={&node().exposure,&node().contrast,&node().pivot,&node().saturation,&node().mix};*p[k]=x;edited();});}
    for(int k=0;k<3;k++){basicTop->addWidget(caption(labels[k]));basicTop->addWidget(primary[k]);basicTop->addStretch();}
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
    }
    auto basicBottom=bar(gl,29);for(int k=3;k<5;k++){basicBottom->addWidget(caption(labels[k]));basicBottom->addWidget(primary[k]);basicBottom->addStretch();}basicBottom->addWidget(caption("RGB / SH0"));paletteStack->addWidget(grading);
    auto windowTab=new QWidget;auto wl=panel(windowTab);auto shapes=bar(wl,29);auto ellipse=button("");ellipse->setIcon(glyph(0));ellipse->setIconSize(QSize(28,22));ellipse->setText("Ellipsoid");ellipse->setToolTip("创建或启用三维椭球 Window");shapes->addWidget(ellipse);
    auto place=button("");place->setIcon(glyph(3));place->setIconSize(QSize(28,22));place->setText("Center on View");place->setToolTip("把 Window 放到当前视图中心");shapes->addWidget(place);shapes->addStretch();auto clearWindow=button("Delete");clearWindow->setObjectName("outlined");shapes->addWidget(clearWindow);
    connect(ellipse,&QPushButton::clicked,this,[this]{node().window.enabled=true;edited();refresh();});connect(clearWindow,&QPushButton::clicked,this,[this]{node().window.enabled=false;node().windowKeys.clear();edited();refresh();});
    auto windowBody=new QHBoxLayout;windowBody->setContentsMargins(0,0,0,0);windowBody->setSpacing(0);wl->addLayout(windowBody,1);
    auto windowList=new QFrame;windowList->setObjectName("windowList");auto listLayout=new QVBoxLayout(windowList);listLayout->setContentsMargins(0,0,0,0);listLayout->setSpacing(0);
    auto windowRow=new QFrame;windowRow->setObjectName("windowRow");windowRow->setFixedHeight(34);auto rowLayout=new QHBoxLayout(windowRow);rowLayout->setContentsMargins(10,2,10,2);rowLayout->setSpacing(4);
    windowEnabled=iconToggle(0,"启用 / 停用此 Window");windowEnabled->setObjectName("windowShape");rowLayout->addWidget(windowEnabled);rowLayout->addSpacing(6);rowLayout->addWidget(caption("Ellipsoid 1"),1);
    windowInvert=iconToggle(1,"Invert 反选");mask=iconToggle(2,"Highlight 遮罩预览  Shift+H");guides=iconToggle(3,"On-screen controls 视口控制器");for(auto b:{windowInvert,mask,guides})rowLayout->addWidget(b);
    listLayout->addWidget(windowRow);listLayout->addStretch();windowBody->addWidget(windowList,5);
    connect(windowEnabled,&QAbstractButton::toggled,this,[this](bool x){if(!updating){node().window.enabled=x;edited();refresh();}});connect(windowInvert,&QAbstractButton::toggled,this,[this](bool x){if(!updating){node().window.inverted=x;edited();}});
    connect(mask,&QAbstractButton::toggled,this,[this](bool x){if(!updating){doc.mask=x;view->invalidate();}});connect(guides,&QAbstractButton::toggled,this,[this](bool x){if(!updating){doc.guides=x;view->invalidate();}});
    connect(place,&QPushButton::clicked,this,[this]{node().window=node().windowAt(doc.time);node().window.center=view->camera.target;float r=(view->camera.eye-view->camera.target).length()*.18f;node().window.radius={r,r,r};node().window.enabled=true;recordWindowEdit();});
    windowParams=new QWidget;auto coords=new QGridLayout(windowParams);coords->setContentsMargins(14,8,14,8);coords->setHorizontalSpacing(6);coords->setVerticalSpacing(6);coords->addWidget(sectionTitle("Transform"),0,0,1,6);
    QStringList fieldNames={"Pos X","Pos Y","Pos Z","Size X","Size Y","Size Z","Rot X","Rot Y","Rot Z"};for(int row=0;row<3;row++){for(int k=0;k<3;k++){int i=row*3+k;auto f=spin(row==1?.001:-10000,10000,row==2?1:.01,row==2?2:3);f->setToolTip(QString("世界坐标 %1 · 左右拖动调整，Shift 精调").arg(QChar('X'+k)));windowControls.push_back(f);coords->addWidget(fieldLabel(fieldNames[i]),row+1,k*2);coords->addWidget(f,row+1,k*2+1);connect(f,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this,i](double x){if(updating)return;node().window=node().windowAt(doc.time);QVector3D *v[]={&node().window.center,&node().window.radius,&node().window.rotation};(*v[i/3])[i%3]=x;recordWindowEdit();});}}
    auto feather=spin(0,1,.005);feather->setToolTip("向内羽化比例 · 左右拖动调整");windowControls.push_back(feather);coords->addWidget(sectionTitle("Softness"),4,0,1,6);coords->addWidget(fieldLabel("Soft 1"),5,0);coords->addWidget(feather,5,1);connect(feather,qOverload<double>(&QDoubleSpinBox::valueChanged),this,[this](double x){if(!updating){node().window.feather=x;edited();}});
    for(int c=0;c<6;c+=2)coords->setColumnStretch(c,1);coords->setRowStretch(6,1);windowBody->addWidget(windowParams,7);paletteStack->addWidget(windowTab);
    auto trackerTab=new QWidget;auto tl=panel(trackerTab);auto trackingBar=bar(tl,30);auto trackerTools=new QStackedWidget;trackerTools->setFixedHeight(26);trackingBar->addWidget(trackerTools);
    auto clipTools=new QWidget;auto ct=new QHBoxLayout(clipTools);ct->setContentsMargins(0,0,0,0);ct->setSpacing(2);
    auto stepBack=button("|◀");auto reverse=button("◀");auto halt=button("■");auto bothWays=button("◀▶");auto trackForward=button("▶");auto stepForward=button("▶|");
    stepBack->setToolTip("向前跟踪一帧");reverse->setToolTip("从当前帧向前跟踪至片头");halt->setToolTip("停止跟踪");bothWays->setToolTip("从当前帧双向跟踪");trackForward->setToolTip("从当前帧向后跟踪至片尾");stepForward->setToolTip("向后跟踪一帧");
    for(auto b:{stepBack,reverse,halt,bothWays,trackForward,stepForward}){b->setFixedWidth(30);ct->addWidget(b);}
    connect(stepBack,&QPushButton::clicked,this,[this]{startTracking(-1,true);});connect(reverse,&QPushButton::clicked,this,[this]{startTracking(-1);});connect(halt,&QPushButton::clicked,this,[this]{if(trackCancel)trackCancel->store(true);});
    connect(bothWays,&QPushButton::clicked,this,[this]{startTracking(1,false,true);});connect(trackForward,&QPushButton::clicked,this,[this]{startTracking(1);});connect(stepForward,&QPushButton::clicked,this,[this]{startTracking(1,true);});
    trackerTools->addWidget(clipTools);
    auto frameTools=new QWidget;auto ft=new QHBoxLayout(frameTools);ft->setContentsMargins(0,0,0,0);ft->setSpacing(2);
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
    connect(key,&QPushButton::clicked,this,[this]{node().window=node().windowAt(doc.time);node().setWindowKey(doc.time);edited();refresh();});
    connect(prevKey,&QPushButton::clicked,this,[this]{setPlaying(false);for(auto it=node().windowKeys.rbegin();it!=node().windowKeys.rend();++it)if(it->time<doc.time-.001f){setTime(it->time);break;}});
    connect(nextKey,&QPushButton::clicked,this,[this]{setPlaying(false);for(auto &key:node().windowKeys)if(key.time>doc.time+.001f){setTime(key.time);break;}});
    trackerGraph=new TrackerGraph;trackerGraph->document=&doc;tl->addWidget(trackerGraph,1);connect(trackerGraph,&TrackerGraph::seek,this,[this](float t){setPlaying(false);setTime(t);});
    auto trackerBottom=bar(tl,28);trackerLabel=caption("No tracking data");trackerBottom->addWidget(trackerLabel,1);auto method=new QComboBox;method->addItem("3D Gaussian Tracker");method->setToolTip("世界坐标三维跟踪：用高斯自身轨迹预测，再与起始帧的主体点云模板做稳健配准（不累积漂移）。\n不是 AI 主体分割或图像光流；请检查轨迹。旋转 / 缩放为可选实验项。");trackerBottom->addWidget(method);
    connect(removeKey,&QPushButton::clicked,this,[this]{auto pose=node().windowAt(doc.time);if(node().removeWindowKey(doc.time,.5f/view->scene->fps)){node().window=pose;edited();refresh();}});connect(clearKeys,&QPushButton::clicked,this,[this]{node().window=node().windowAt(doc.time);node().windowKeys.clear();edited();refresh();});paletteStack->addWidget(trackerTab);
    bottom->addWidget(palettePanel);auto scopePanel=new QWidget;auto spl=panel(scopePanel);auto sh=bar(spl,24);sh->addWidget(new QLabel("Scopes"));sh->addStretch();auto scopeMode=new QComboBox;scopeMode->addItems({"Waveform","RGB Parade"});sh->addWidget(scopeMode);scopes=new ScopesWidget;scopes->setToolTip("当前显示预览的采样波形（8 bit 读回，0–1023 标尺）；尚非场景浮点/HDR 测量。约每 0.5 秒更新。");spl->addWidget(scopes,1);connect(scopeMode,qOverload<int>(&QComboBox::currentIndexChanged),scopes,&ScopesWidget::setMode);bottom->addWidget(scopePanel);bottom->setSizes({720,720});bottom->setStretchFactor(0,1);bottom->setStretchFactor(1,1);
    auto footer=bar(root,29);auto brand=new QLabel("SplatLight");brand->setStyleSheet("font-weight:600;font-size:12px;");footer->addWidget(brand);footer->addStretch();auto colorPage=new QLabel("◉   Color");colorPage->setStyleSheet("color:#eee;border-bottom:2px solid #f44847;padding:4px 35px;");footer->addWidget(colorPage);footer->addStretch();footer->addWidget(caption("RGB Gaussian Studio"));
    statusLabel=new QLabel("就绪");statsLabel=new QLabel;statusBar()->addWidget(statusLabel,1);statusBar()->addPermanentWidget(statsLabel);statusBar()->setSizeGripEnabled(false);setPalette(0);
    auto shortcut=[this](QString key,std::function<void()> f){auto s=new QShortcut(QKeySequence(key),this);s->setAutoRepeat(false);connect(s,&QShortcut::activated,this,std::move(f));connect(qApp,&QApplication::focusChanged,s,[s](QWidget *,QWidget *w){bool text=false;for(auto p=w;p;p=p->parentWidget())if(qobject_cast<QLineEdit*>(p)||qobject_cast<QAbstractSpinBox*>(p)||qobject_cast<QTextEdit*>(p)||qobject_cast<QPlainTextEdit*>(p))text=true;s->setEnabled(!text);});};
    shortcut("Space",[this]{setPlaying(!playback.isActive());});shortcut("Shift+H",[this]{mask->toggle();});shortcut("F",[this]{view->resetCamera();});
    shortcut("Right",[this]{setPlaying(false);setTime(doc.time+1/view->scene->fps);});shortcut("Left",[this]{setPlaying(false);setTime(doc.time-1/view->scene->fps);});
}
void MainWindow::setPalette(int i){paletteStack->setCurrentIndex(i);paletteButtons[i]->setChecked(true);paletteTitle->setText(QStringList{"Primaries - Color Wheels","Window","Tracker - Window"}[i]);}
void MainWindow::refreshWindow(){
    auto w=node().windowAt(doc.time);bool old=updating;updating=true;QVector3D v[]={w.center,w.radius,w.rotation};for(int i=0;i<9;i++)windowControls[i]->setValue(v[i/3][i%3]);windowControls[9]->setValue(w.feather);updating=old;trackerGraph->update();
    if(!tracking)trackerLabel->setText(node().windowKeys.empty()?"No tracking data":QString("%1 keyframes").arg(node().windowKeys.size()));
}
void MainWindow::refresh() {
    updating=true;const auto &n=node();sl::Wheel ws[]={n.lift,n.gamma,n.gain,n.offset};for(int i=0;i<4;i++){wheels[i]->setValue(ws[i]);masters[i]->setValue(ws[i].master);auto c=ws[i].value();for(int j=0;j<3;j++)channels[i*3+j]->setValue(c[j]);}
    float values[]={n.exposure,n.contrast,n.pivot,n.saturation,n.mix};for(int i=0;i<5;i++)primary[i]->setValue(values[i]);refreshWindow();
    nodeEnabled->setChecked(n.enabled);windowEnabled->setChecked(n.window.enabled);windowInvert->setChecked(n.window.inverted);windowInvert->setEnabled(n.window.enabled);windowParams->setEnabled(n.window.enabled);mask->setChecked(doc.mask);guides->setChecked(doc.guides);bypassButton->setChecked(doc.bypass);
    nodeLabel->setText(QString("%1  /  %2").arg(doc.selected+1,2,10,QChar('0')).arg(n.name));graph->update();updating=false;refreshNodeActions();view->invalidate();updateTitle();
}
namespace {
constexpr auto NodeMime = "application/x-splatlight-node+json";
bool editingText() {
    for(auto w=QApplication::focusWidget();w;w=w->parentWidget())
        if(qobject_cast<QLineEdit*>(w)||qobject_cast<QAbstractSpinBox*>(w)||qobject_cast<QTextEdit*>(w)||qobject_cast<QPlainTextEdit*>(w))return true;
    return false;
}
// Reset only primary color controls. Authored masks and animation are independent.
void clearColor(sl::Node &n) {auto old=n;n=sl::Node{};n.name=old.name;n.enabled=old.enabled;n.window=old.window;n.windowKeys=old.windowKeys;}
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
    bool room=doc.nodes.size()<sl::MaxNodes,hasPaste=QApplication::clipboard()->mimeData()->hasFormat(NodeMime);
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
void MainWindow::recordWindowEdit(){if(autoKey->isChecked()||!node().windowKeys.empty())node().setWindowKey(doc.time);edited();refresh();}
void MainWindow::startTracking(int direction,bool singleFrame,bool bothWays){
    if(tracking||loading||!view->scene)return;
    if(!node().window.enabled){statusLabel->setText("请先启用并放置三维 Window，再开始跟踪。");setPalette(1);return;}
    std::array<bool,3> axes{trackAxes[0]->isChecked(),trackAxes[1]->isChecked(),trackAxes[2]->isChecked()};
    if(!axes[0]&&!axes[1]&&!axes[2]){statusLabel->setText("请至少勾选一个跟踪轴（Pan / Tilt / Depth）。");return;}
    auto scene=view->scene;float start=doc.time,end=direction>0?scene->duration:0;if(singleFrame)end=std::clamp(start+direction/scene->fps,0.f,scene->duration);
    if(std::abs(end-start)<1e-4f){if(bothWays)startTracking(-1);else statusLabel->setText("已在片段边界，无法继续跟踪。");return;}
    setPlaying(false);flushHistory();tracking=true;trackCancel=std::make_shared<std::atomic<bool>>(false);auto cancel=trackCancel;auto n=node();int index=doc.selected;quint64 version=revision;sl::TrackOptions options;options.rotation=trackRotate->isChecked();options.scale=trackZoom->isChecked();
    trackerLabel->setText("Tracking…");statusLabel->setText("正在三维跟踪：高斯运动预测 + 模板配准；可按 ■ 取消。");auto watcher=new QFutureWatcher<sl::TrackResult>(this);
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,cancel,scene,index,version,axes,options,singleFrame,bothWays,end,sourceNode=n]{tracking=false;trackCancel.reset();bool continueReverse=false;try{auto result=watcher->result();if(cancel->load()){statusLabel->setText("跟踪已取消。");}
        else if(view->scene!=scene||revision!=version){statusLabel->setText("工程已修改，未应用过期的跟踪结果。");}
        else if(result.keys.size()>1){auto &n=doc.nodes[index];float lo=result.keys.front().time,hi=result.keys.back().time;if(lo>hi)std::swap(lo,hi);std::erase_if(n.windowKeys,[lo,hi](const sl::WindowKey &k){return k.time>=lo-.001f&&k.time<=hi+.001f;});for(auto &k:result.keys){auto prior=sourceNode.windowAt(k.time);n.window.center=k.center;for(int c=0;c<3;c++)if(!axes[c])n.window.center[c]=prior.center[c];n.window.radius=k.radius;n.window.rotation=k.rotation;n.setWindowKey(k.time);}auto tracked=n;for(auto &k:sourceNode.windowKeys)if(k.time>=lo&&k.time<=hi){n.window=tracked.windowAt(k.time);if(!options.scale)n.window.radius=k.radius;if(!options.rotation)n.window.rotation=k.rotation;n.setWindowKey(k.time);}n.window=n.windowAt(doc.time);edited();flushHistory();statusLabel->setText(result.message);continueReverse=bothWays;if(singleFrame&&result.completed)setTime(end);}else {statusLabel->setText(result.message);continueReverse=bothWays;}
        }catch(const std::exception &e){statusLabel->setText(QString("跟踪失败：%1").arg(e.what()));}refresh();watcher->deleteLater();if(continueReverse)QTimer::singleShot(0,this,[this]{startTracking(-1);});});
    watcher->setFuture(QtConcurrent::run([scene,n,start,end,cancel,options]{return sl::trackWindow(*scene,n,start,end,scene->fps,[cancel]{return cancel->load();},options);}));
}
void MainWindow::edited(){++revision;dirty=true;historyTimer.start();view->invalidate();graph->update();trackerGraph->update();updateTitle();}
void MainWindow::flushHistory(){historyTimer.stop();auto state=doc.json();if(!history.empty() && history[historyIndex]["nodes"]==state["nodes"]){history[historyIndex]["selected"]=state["selected"];return;}history.resize(historyIndex+1);history.push_back(state);historyIndex=int(history.size())-1;if(history.size()>100){history.erase(history.begin());--historyIndex;}}
void MainWindow::undo(int direction){flushHistory();int i=historyIndex+direction;if(i<0 || i>=int(history.size()))return;++revision;historyIndex=i;auto state=sl::Document::fromJson(history[i]);doc.nodes=state.nodes;doc.selected=state.selected;graph->resetLayout();dirty=true;refresh();}
void MainWindow::selectNode(int i){if(i<0||i>=int(doc.nodes.size()))return;flushHistory();doc.selected=i;refresh();}
void MainWindow::addNode(int placement){
    if(doc.nodes.size()>=sl::MaxNodes){statusLabel->setText("最多支持 16 个串行节点。");return;}
    flushHistory();sl::Node n;n.name=QString("Grade %1").arg(doc.nodes.size()+1);
    int at=placement<0?doc.selected:placement>0?int(doc.nodes.size()):doc.selected+1;
    doc.nodes.insert(doc.nodes.begin()+at,n);doc.selected=at;graph->resetLayout();edited();flushHistory();refresh();
}
void MainWindow::deleteNode(){if(doc.nodes.size()==1){statusLabel->setText("至少保留一个节点；可使用复位当前调色。");return;}flushHistory();doc.nodes.erase(doc.nodes.begin()+doc.selected);doc.selected=std::min(doc.selected,int(doc.nodes.size())-1);graph->resetLayout();edited();flushHistory();refresh();}
void MainWindow::moveNode(int d){int next=doc.selected+d;if(next<0 || next>=int(doc.nodes.size()))return;flushHistory();std::swap(doc.nodes[next],doc.nodes[doc.selected]);doc.selected=next;graph->resetLayout();edited();flushHistory();refresh();}
void MainWindow::renameNode(){
    bool ok=false;auto name=QInputDialog::getText(this,"节点标签","名称",QLineEdit::Normal,node().name,&ok).trimmed();
    if(ok&&!name.isEmpty()&&name!=node().name){flushHistory();node().name=name;edited();flushHistory();refresh();}
}
void MainWindow::duplicateNode(){
    if(doc.nodes.size()>=sl::MaxNodes){statusLabel->setText("最多支持 16 个串行节点。");return;}
    flushHistory();auto copied=node();copied.name+=" Copy";doc.nodes.insert(doc.nodes.begin()+doc.selected+1,copied);++doc.selected;
    graph->resetLayout();edited();flushHistory();refresh();
}
void MainWindow::copyNode(){auto mime=new QMimeData;mime->setData(NodeMime,QJsonDocument(node().json()).toJson(QJsonDocument::Compact));QApplication::clipboard()->setMimeData(mime);statusLabel->setText("已复制当前节点的颜色、Window 和跟踪关键帧。");}
void MainWindow::pasteNode(bool colorsOnly){
    const auto mime=QApplication::clipboard()->mimeData();if(!mime->hasFormat(NodeMime))return;
    auto bytes=mime->data(NodeMime);if(bytes.size()>1024*1024)return;QJsonParseError error;
    auto parsed=QJsonDocument::fromJson(bytes,&error);if(error.error!=QJsonParseError::NoError||!parsed.isObject())return;
    auto pasted=sl::Node::fromJson(parsed.object());pasted.name=node().name;pasted.enabled=node().enabled;
    if(colorsOnly){pasted.window=node().window;pasted.windowKeys=node().windowKeys;}
    flushHistory();node()=std::move(pasted);edited();flushHistory();refresh();
}
void MainWindow::resetGrade(bool all){flushHistory();if(all){for(auto &n:doc.nodes)clearColor(n);}else clearColor(node());edited();flushHistory();refresh();}
void MainWindow::toggleNode(){flushHistory();node().enabled=!node().enabled;edited();flushHistory();refresh();}
void MainWindow::toggleAllNodes(){
    // One grade level currently exists, so tree bypass and global bypass coincide.
    // Keep individual enable states intact, including intentionally disabled nodes.
    bypassButton->toggle();
}
void MainWindow::setTime(float t){if(!view->scene)return;doc.time=std::clamp(t,0.f,view->scene->duration);scrubber->time=doc.time;scrubber->duration=view->scene->duration;scrubber->update();
    int rate=std::max(1,int(std::round(view->scene->fps))),f=int(std::round(doc.time*rate));timeLabel->setText(QString("%1:%2:%3:%4").arg(f/(rate*3600),2,10,QChar('0')).arg(f/(rate*60)%60,2,10,QChar('0')).arg(f/rate%60,2,10,QChar('0')).arg(f%rate,2,10,QChar('0')));
    clipTimeline->time=doc.time;clipTimeline->duration=view->scene->duration;clipTimeline->fps=view->scene->fps;clipTimeline->update();trackerGraph->duration=view->scene->duration;trackerGraph->fps=view->scene->fps;refreshWindow();view->invalidate(true);
}
void MainWindow::setPlaying(bool b){if(b && (!view->scene || view->scene->duration<=0 || loading))return;if(b){playStart=doc.time;playbackClock.restart();playback.start();}else playback.stop();playButton->setText(b?"Ⅱ":"▶");}
void MainWindow::updateTitle(){auto title=projectPath.isEmpty()?"Untitled":QFileInfo(projectPath).completeBaseName();setWindowTitle(QString("SplatLight%1 — %2").arg(dirty?" *":"").arg(title));projectLabel->setText(title+(dirty?"  •":""));}
void MainWindow::applyScene(std::shared_ptr<sl::Scene> s){++revision;if(trackCancel)trackCancel->store(true);doc=sl::Document{};view->setScene(s);graph->resetLayout();projectPath.clear();dirty=false;history={doc.json()};historyIndex=0;historyTimer.stop();assetLabel->setText(s->path.isEmpty()?"DEMO / RGB COLOR FIELD":QFileInfo(s->path).fileName());setTime(0);refresh();}
void MainWindow::openAsset(QString path) {
    if(loading)return;setPlaying(false);loading=true;statusLabel->setText("正在读取浮点高斯数据…");
    auto watcher=new QFutureWatcher<std::shared_ptr<sl::Scene>>(this);
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher]{
        loading=false;try {auto s=watcher->result();
            // Validate the entire incoming project before replacing the current session.
            sl::Document incoming;sl::Camera incomingCamera;
            if(!pendingProject.isEmpty()){incoming=sl::Document::fromJson(pendingProject["document"].toObject());incomingCamera=sl::Camera::fromJson(pendingProject["camera"].toObject());}
            applyScene(s);
            if(!pendingProject.isEmpty()){doc=incoming;view->camera=incomingCamera;projectPath=pendingProject["_path"].toString();history={doc.json()};historyIndex=0;setTime(doc.time);pendingProject={};refresh();}
            statusLabel->setText(QString("载入 %1 个高斯 · %2 fps · %3 s%4").arg(QLocale().toString(qint64(s->splats.size()))).arg(s->fps).arg(s->duration,0,'f',2).arg(s->rejected?QString(" · 已隔离 %1 个无效记录").arg(s->rejected):""));
            if(!smokeDirectory.isEmpty())runSmokeTest(smokeDirectory);
        }catch(const std::exception &e){pendingProject={};statusLabel->setText("载入失败");if(!smokeDirectory.isEmpty()){qCritical("%s",e.what());qApp->exit(1);}else QMessageBox::critical(this,"无法载入",QString::fromUtf8(e.what()));}
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([path]{return sl::loadPly(path);}));
}
bool MainWindow::confirmDiscard(){if(!dirty)return true;auto answer=QMessageBox::question(this,"保存调色工程？","当前工程有未保存的修改。",QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel);if(answer==QMessageBox::Save)return saveProject();return answer==QMessageBox::Discard;}
void MainWindow::closeEvent(QCloseEvent *e){if(confirmDiscard()){if(trackCancel)trackCancel->store(true);e->accept();}else e->ignore();}
bool MainWindow::saveProject(bool choose) {
    if(!view->scene || view->scene->path.isEmpty()){QMessageBox::information(this,"保存工程","请先打开一个实际 PLY 素材。");return false;}
    QString path=projectPath;if(path.isEmpty()||choose)path=QFileDialog::getSaveFileName(this,"保存 SplatLight 工程",projectPath,"SplatLight (*.splatlight)");if(path.isEmpty())return false;if(!path.endsWith(".splatlight"))path+=".splatlight";
    QJsonObject o{{"format","splatlight"},{"version",1},{"colorModel","training-rgb-sh0"},{"asset",QDir(QFileInfo(path).absolutePath()).relativeFilePath(view->scene->path)},{"document",doc.json()},{"camera",view->camera.json()}};
    QSaveFile f(path);auto data=QJsonDocument(o).toJson();if(!f.open(QIODevice::WriteOnly)||f.write(data)!=data.size()||!f.commit()){QMessageBox::critical(this,"保存失败",f.errorString());return false;}
    projectPath=path;dirty=false;updateTitle();statusLabel->setText("工程已保存，原始 PLY 未修改。");return true;
}
void MainWindow::loadProject(QString path) {
    if(loading){statusLabel->setText("请等待当前素材载入完成。");return;}
    QFile f(path);if(!f.open(QIODevice::ReadOnly)){QMessageBox::critical(this,"打开失败",f.errorString());return;}
    QJsonParseError err;auto o=QJsonDocument::fromJson(f.readAll(),&err).object();
    if(err.error!=QJsonParseError::NoError || o["format"]!="splatlight" || o["version"].toInt()!=1){QMessageBox::critical(this,"打开失败","无效或不受支持的 SplatLight 工程版本。");return;}
    auto asset=QDir(QFileInfo(path).absolutePath()).absoluteFilePath(o["asset"].toString());if(!QFileInfo::exists(asset)){QMessageBox::critical(this,"素材缺失","找不到工程引用的 PLY：\n"+asset);return;}
    pendingProject=o;pendingProject["_path"]=path;openAsset(asset);
}
void MainWindow::bakePly() {
    if(!sl::canBake(doc)){QMessageBox::information(this,"Window 请保存为工程","当前启用的三维 Window 随高斯运动改变选区，不能准确写入固定 SH0。\n请保存工程，或关闭 Window 后烘焙全局颜色。");return;}
    if(view->scene->path.isEmpty())return;
    auto path=QFileDialog::getSaveFileName(this,"烘焙到新 PLY",QFileInfo(view->scene->path).absolutePath()+"/graded.ply","PLY (*.ply)");if(path.isEmpty())return;if(!path.endsWith(".ply"))path+=".ply";
    setPlaying(false);statusLabel->setText("正在导出…");auto scene=view->scene;auto document=doc;
    auto watcher=new QFutureWatcher<QString>(this);connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher]{auto err=watcher->result();if(err.isEmpty())statusLabel->setText("已导出新的 PLY 和播放元数据。");else QMessageBox::critical(this,"导出失败",err);watcher->deleteLater();});
    watcher->setFuture(QtConcurrent::run([scene,document,path]()->QString{try{sl::exportPly(*scene,document,path);QFile source(QFileInfo(scene->path).absolutePath()+"/"+QFileInfo(scene->path).completeBaseName()+".4dv.json");if(source.open(QIODevice::ReadOnly)){QSaveFile side(QFileInfo(path).absolutePath()+"/"+QFileInfo(path).completeBaseName()+".4dv.json");auto data=source.readAll();if(!side.open(QIODevice::WriteOnly)||side.write(data)!=data.size()||!side.commit())return "PLY 已导出，但播放元数据写入失败。";}return {};}catch(const std::exception &e){return QString::fromUtf8(e.what());}}));
}
void MainWindow::runSmokeTest(QString dir) {
    smokeDirectory=dir;if(loading)return;smokeDirectory.clear();QDir().mkpath(dir);
    setPlaying(false);doc=sl::Document{};doc.guides=false;history={doc.json()};historyIndex=0;setTime(3);refresh();
    struct Smoke {int stage=0,waits=0;QImage baseline,graded,animated;std::vector<sl::WindowKey> keys;QJsonObject report,expected;};
    auto state=std::make_shared<Smoke>();auto timer=new QTimer(this);timer->setInterval(350);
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
            auto clipboardBackup=new QMimeData;const auto clipboard=QApplication::clipboard();
            for(const auto &format:clipboard->mimeData()->formats())clipboardBackup->setData(format,clipboard->mimeData()->data(format));
            doc=sl::Document{};node().name="Tracked";node().exposure=.75f;node().window.enabled=true;node().setWindowKey(1);node().window.center={2,3,4};node().setWindowKey(2);
            auto authored=node().json();history={doc.json()};historyIndex=0;
            findChild<QAction*>("duplicateNode")->trigger();bool nodesOk=doc.nodes.size()==2&&node().windowKeys.size()==2;
            undo(-1);nodesOk&=doc.nodes.size()==1&&node().json()==authored;undo(1);nodesOk&=doc.nodes.size()==2&&doc.selected==1;
            resetGrade();nodesOk&=node().exposure==0&&node().windowKeys.size()==2&&node().window.enabled;
            undo(-1);nodesOk&=node().exposure==.75f;copyNode();addNode(-1);nodesOk&=doc.selected==1&&doc.nodes.size()==3;
            pasteNode();nodesOk&=node().exposure==.75f&&node().windowKeys.size()==2;node().windowKeys.clear();node().window.enabled=false;
            pasteNode(true);nodesOk&=node().windowKeys.empty()&&!node().window.enabled;undo(-1);undo(-1);
            addNode(1);nodesOk&=doc.selected==int(doc.nodes.size())-1;moveNode(-1);nodesOk&=doc.selected==int(doc.nodes.size())-2;
            auto beforeDelete=doc.json();deleteNode();undo(-1);nodesOk&=doc.json()==beforeDelete;
            toggleNode();nodesOk&=!node().enabled;const QJsonValue mixedNodes=doc.json().value("nodes");toggleAllNodes();nodesOk&=doc.bypass&&doc.json()["nodes"]==mixedNodes;toggleAllNodes();nodesOk&=!doc.bypass&&doc.json()["nodes"]==mixedNodes;undo(-1);nodesOk&=node().enabled;
            while(doc.nodes.size()<sl::MaxNodes)addNode();addNode();nodesOk&=doc.nodes.size()==sl::MaxNodes;
            while(doc.nodes.size()>1)deleteNode();deleteNode();nodesOk&=doc.nodes.size()==1&&doc.selected==0;
            primary[0]->setFocus();nodesOk&=findChild<QAction*>("addBefore")->shortcut().isEmpty();graph->setFocus();nodesOk&=findChild<QAction*>("addBefore")->shortcut()==QKeySequence("Shift+S");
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
            sl::Node n;n.name="Subject / Window";n.exposure=.8f;n.window.enabled=true;n.window.center=view->camera.target;n.window.radius={1.1f,1.1f,1.1f};n.setWindowKey(3);n.window.center+=QVector3D(.8f,.3f,0);n.setWindowKey(6);n.window=n.windowAt(3);doc.nodes.push_back(n);doc.selected=1;doc.guides=true;doc.mask=true;refresh();break;
        }
        case 2: {
            auto masked=capture();masked.save(dir+"/03-window-mask.png");grab().save(dir+"/04-interface.png");state->report["maskChangedSamples"]=difference(masked,state->graded);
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
            grab().save(dir+"/09-tracker-panel.png");
            auto &r=state->report;bool ok=r["animatedWindowGpuDifference"].toInt(-1)==0 && r["litSamples"].toInt()>100 && r["changedSamples"].toInt()>100 && r["maskChangedSamples"].toInt()>100 && r["timeChangedSamples"].toInt()>100 && r["bypassDifference"].toInt()==0 && r["undoRedo"].toBool() && r["nodeOperations"].toBool() && r["documentRoundtrip"].toBool() && r["projectSaved"].toBool() && r["projectReopened"].toBool() && r["gpuError"].toString().isEmpty();r["passed"]=ok;
            QFile report(dir+"/smoke.json");if(report.open(QIODevice::WriteOnly))report.write(QJsonDocument(r).toJson());
            dirty=false;timer->stop();qInfo().noquote()<<QJsonDocument(r).toJson(QJsonDocument::Compact);qApp->exit(ok?0:1);break;
        }
        }
    });timer->start();
}
