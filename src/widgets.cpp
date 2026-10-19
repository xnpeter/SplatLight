#include "scopes.h"
#include "widgets.h"
#include <QPainter>
#include <QDrag>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QPainterPath>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QContextMenuEvent>
#include <QLineEdit>
#include <QConicalGradient>
#include <QRadialGradient>
#include <QToolButton>
#include <QResizeEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QKeyEvent>
#include <algorithm>
#include <cmath>

namespace {
const QColor panel("#26272d"), label("#c5c5c7"), red("#f44847");
QString timecode(float seconds,float fps) {
    int rate=std::max(1,int(std::round(fps))), f=std::max(0,int(std::round(seconds*rate)));
    return QString("%1:%2:%3:%4").arg(f/(rate*3600),2,10,QChar('0')).arg(f/(rate*60)%60,2,10,QChar('0')).arg(f/rate%60,2,10,QChar('0')).arg(f%rate,2,10,QChar('0'));
}
void playhead(QPainter &p,float x,float top,float bottom) {
    p.setPen(QPen(red,1.5));p.drawLine(QPointF(x,top+9),QPointF(x,bottom));p.setPen(Qt::NoPen);p.setBrush(red);
    p.drawPolygon(QPolygonF{QPointF(x-6,top),QPointF(x+6,top),QPointF(x+6,top+5),QPointF(x,top+11),QPointF(x-6,top+5)});
}
void ruler(QPainter &p,QRectF r,float duration,float fps) {
    p.fillRect(r,QColor("#2b2c31"));p.setFont(QFont("Arial",9));int ticks=std::max(2,int(r.width()/120));
    for(int i=0;i<=ticks;i++) {float x=r.left()+r.width()*i/ticks;p.setPen(QColor("#45464b"));p.drawLine(QPointF(x,r.top()+2),QPointF(x,r.bottom()));p.setPen(QColor("#919195"));if(i<ticks)p.drawText(QRectF(x+5,r.top()+2,110,r.height()-4),Qt::AlignVCenter,timecode(duration*i/ticks,fps));}
}
}
LadderSpinBox::LadderSpinBox(QWidget *p):QDoubleSpinBox(p){lineEdit()->installEventFilter(this);lineEdit()->setCursor(Qt::SizeHorCursor);setToolTip("左右拖动调整 · Shift 精调 · 单击输入数值");}
bool LadderSpinBox::eventFilter(QObject *o,QEvent *e){
    if(o!=lineEdit())return QDoubleSpinBox::eventFilter(o,e);
    switch(e->type()){
    case QEvent::FocusIn: lineEdit()->setCursor(Qt::IBeamCursor);break;
    case QEvent::FocusOut: lineEdit()->setCursor(Qt::SizeHorCursor);break;
    case QEvent::MouseButtonPress: {
        auto m=static_cast<QMouseEvent*>(e);if(lineEdit()->hasFocus()||m->button()!=Qt::LeftButton)break;
        pressed=true;scrubbing=false;pressPosition=m->globalPosition();pressValue=value();return true;
    }
    case QEvent::MouseMove: {
        if(!pressed)break;auto m=static_cast<QMouseEvent*>(e);float dx=m->globalPosition().x()-pressPosition.x();
        if(!scrubbing&&std::abs(dx)>3)scrubbing=true;
        if(scrubbing){double step=singleStep()*(m->modifiers()&Qt::ShiftModifier?.1:1);setValue(pressValue+dx*step);}
        return true;
    }
    case QEvent::MouseButtonRelease:
        if(!pressed)break;pressed=false;if(!scrubbing){lineEdit()->setFocus(Qt::MouseFocusReason);selectAll();}scrubbing=false;return true;
    default: break;
    }
    return QDoubleSpinBox::eventFilter(o,e);
}
ParameterControl::ParameterControl(QString text,double minimum,double maximum,double step,int decimals,QWidget *parent):QWidget(parent) {
    setMinimumWidth(110);setFixedHeight(25);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);setCursor(Qt::SizeHorCursor);
    auto layout=new QHBoxLayout(this);layout->setContentsMargins(3,1,3,1);layout->setSpacing(4);
    caption=new QLabel(text,this);caption->setObjectName("parameter_label");caption->setStyleSheet("color:#a6a6ac;font-size:9px;");caption->setCursor(Qt::SizeHorCursor);layout->addWidget(caption,1);
    number=new LadderSpinBox(this);number->setObjectName("parameter_value");number->setRange(minimum,maximum);number->setSingleStep(step);number->setDecimals(decimals);
    number->setKeyboardTracking(false);number->setButtonSymbols(QAbstractSpinBox::NoButtons);number->setAlignment(Qt::AlignCenter);number->setFixedHeight(21);number->setMinimumWidth(40);number->setMaximumWidth(57);
    number->setStyleSheet("QDoubleSpinBox {background:#1d1e21;border:1px solid #131417;border-radius:2px;padding:1px 2px;color:#c8c8ca;font-size:10px;} QDoubleSpinBox:focus {border-color:#8b8b91;}");
    layout->addWidget(number);editor=number->findChild<QLineEdit*>();setFocusProxy(number);number->setAccessibleName(text);
    setToolTip(text+" · 在名称或数值上左右拖动 · Shift 精调 · 单击输入数值");number->setToolTip({});caption->setToolTip({});
    // Install after LadderSpinBox's filter so focused values still support scrubbing.
    for(QObject *target:{static_cast<QObject*>(this),static_cast<QObject*>(caption),static_cast<QObject*>(number),static_cast<QObject*>(editor)})target->installEventFilter(this);
    connect(number,qOverload<double>(&QDoubleSpinBox::valueChanged),this,&ParameterControl::valueChanged);
    connect(number,&QDoubleSpinBox::editingFinished,this,[this]{if(!scrubbing)finishEdit();});
}
double ParameterControl::value() const {return number->value();}
void ParameterControl::setValue(double value){number->setValue(value);}
void ParameterControl::setDefaultValue(double value){
    defaultValue=std::clamp(value,number->minimum(),number->maximum());hasDefaultValue=true;
}
void ParameterControl::setCompactLayout(){
    auto row=static_cast<QHBoxLayout*>(layout());row->setStretch(0,0);row->setAlignment(Qt::AlignCenter);
    caption->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Preferred);number->setFixedWidth(57);
}
void ParameterControl::beginEdit(){if(!transaction){transaction=true;emit editStarted();}}
void ParameterControl::finishEdit(){if(transaction){transaction=false;emit editFinished();}}
bool ParameterControl::eventFilter(QObject *object,QEvent *event){
    switch(event->type()){
    case QEvent::MouseButtonPress: {
        auto mouse=static_cast<QMouseEvent*>(event);if(mouse->button()!=Qt::LeftButton)break;
        // Do not commit pending text here: this press may be the first half of
        // a reset double click. A drag commits it only after crossing the threshold.
        pressed=true;scrubbing=false;pressGlobal=mouse->globalPosition();pressValue=number->value();return true;
    }
    case QEvent::MouseMove: {
        if(!pressed)break;auto mouse=static_cast<QMouseEvent*>(event);
        double dx=mouse->globalPosition().x()-pressGlobal.x();
        if(!scrubbing&&std::abs(dx)>3){number->interpretText();finishEdit();pressValue=number->value();scrubbing=true;beginEdit();}
        if(scrubbing){double step=number->singleStep()*(mouse->modifiers()&Qt::ShiftModifier?.1:1.);number->setValue(pressValue+dx*step);}
        return true;
    }
    case QEvent::MouseButtonRelease: {
        auto mouse=static_cast<QMouseEvent*>(event);if(mouse->button()!=Qt::LeftButton||!pressed)break;
        pressed=false;if(scrubbing){scrubbing=false;finishEdit();}else{editor->setFocus(Qt::MouseFocusReason);number->selectAll();}return true;
    }
    case QEvent::MouseButtonDblClick: {
        auto mouse=static_cast<QMouseEvent*>(event);if(mouse->button()!=Qt::LeftButton)break;
        pressed=false;scrubbing=false;
        if(hasDefaultValue){
            // setValue also discards uncommitted editor text, avoiding a transient
            // typed value before reset. Reuse any active typing transaction.
            if(number->value()!=defaultValue){beginEdit();number->setValue(defaultValue);}
            else number->setValue(number->value());
            finishEdit();
        }
        editor->setFocus(Qt::MouseFocusReason);number->selectAll();return true;
    }
    case QEvent::KeyPress: {
        auto key=static_cast<QKeyEvent*>(event);int k=key->key();
        if(k==Qt::Key_Escape){if(transaction){number->setValue(number->value());finishEdit();}return true;}
        bool edit=k==Qt::Key_Backspace||k==Qt::Key_Delete||k==Qt::Key_Up||k==Qt::Key_Down||key->matches(QKeySequence::Paste)||key->matches(QKeySequence::Cut)||key->matches(QKeySequence::Undo)||key->matches(QKeySequence::Redo);
        if(!key->text().isEmpty()&&!(key->modifiers()&(Qt::ControlModifier|Qt::MetaModifier|Qt::AltModifier))&&k!=Qt::Key_Return&&k!=Qt::Key_Enter&&k!=Qt::Key_Tab)edit=true;
        if(edit)beginEdit();break;
    }
    case QEvent::InputMethod:beginEdit();break;
    case QEvent::Wheel: {
        auto wheel=static_cast<QWheelEvent*>(event);if(!wheel->angleDelta().y())break;
        beginEdit();double step=number->singleStep()*(wheel->modifiers()&Qt::ShiftModifier?.1:1.);number->setValue(number->value()+wheel->angleDelta().y()/120.*step);finishEdit();wheel->accept();return true;
    }
    default:break;
    }
    return QWidget::eventFilter(object,event);
}
ColorWheel::ColorWheel(QString t,float s,QWidget *p):QWidget(p),title(t),sensitivity(s) {
    setMinimumSize(110,142);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
    setToolTip("拖动色轮调整偏色 · Shift 精细调整 · 双击色轮复位偏色\n拖动底部刻度轮调整主控；外圈亮弧随主控数值变化\n右上角复位按钮同时复位本色轮偏色和主控");
    resetButton=new QToolButton(this);resetButton->setText("↶");resetButton->setAutoRaise(true);resetButton->setFixedSize(18,18);
    resetButton->setCursor(Qt::PointingHandCursor);resetButton->setToolTip("复位 "+title+" 的偏色和主控");resetButton->setAccessibleName(title+" reset");
    resetButton->setStyleSheet("QToolButton {color:#aaaab0;border:0;font-size:15px;background:transparent;} QToolButton:hover {color:white;background:#414249;border-radius:3px;}");
    connect(resetButton,&QToolButton::clicked,this,&ColorWheel::resetRequested);
    disc=QImage(240,240,QImage::Format_ARGB32_Premultiplied);disc.fill(Qt::transparent);
    for(int y=0;y<240;y++)for(int x=0;x<240;x++) {
        float dx=(x-119.5f)/119,dy=(119.5f-y)/119,r=std::hypot(dx,dy);
        if(r>1)continue;
        float h=std::atan2(dy,dx)/(2*3.14159265f)-1.f/3.f;if(h<0)h+=1;
        auto c=QColor::fromHsvF(h,r*.40,.18+.07*r);disc.setPixelColor(x,y,c);
    }
}
QRectF ColorWheel::discRect() const {float size=std::max(48,std::min({width()-34,height()-57,112}));return {(width()-size)/2.f,24,size,size};}
QRectF ColorWheel::rollerRect() const {return {12.,double(height()-16),double(width()-24),10.};}
void ColorWheel::setValue(const sl::Wheel &w){value=w;update();}
void ColorWheel::resizeEvent(QResizeEvent *e){QWidget::resizeEvent(e);resetButton->move(width()-23,0);}
void ColorWheel::paintEvent(QPaintEvent *) {
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setPen(label);p.setFont(QFont("Arial",10));p.drawText(QRect(0,0,width(),20),Qt::AlignCenter,title);
    auto d=discRect();auto c=d.center();float r=d.width()/2;
    p.setBrush(QColor("#111215"));p.setPen(QPen(QColor("#111215"),8));p.drawEllipse(d);
    p.drawImage(d,disc);
    QConicalGradient rainbow(c,120);for(int i=0;i<=12;i++)rainbow.setColorAt(i/12.,QColor::fromHsvF(i==12?0:i/12.,1,1));
    p.setBrush(Qt::NoBrush);p.setPen(QPen(QBrush(rainbow),2.5));p.drawEllipse(d.adjusted(3,3,-3,-3));
    auto ring=d.adjusted(-5,-5,5,5);
    p.setPen(QPen(QColor("#090a0c"),4.0));p.drawEllipse(ring);
    // Qt angles increase counterclockwise. Keep the dim endpoint fixed and
    // sweep clockwise to the bright endpoint; only that endpoint follows master.
    // Neutral: right semicircle for Lift/Gamma/Offset, left for Gain.
    const float start=title=="Gain"?270.f:90.f;
    const float span=std::clamp(180.f+value.master*45.f,4.f,356.f);
    constexpr int segments=100;
    for(int i=0;i<segments;i++){
        float t=(i+.5f)/segments,fade=std::pow(t,.8f);
        int luminance=int(38+210*fade);
        p.setPen(QPen(QColor(luminance,luminance,luminance),1.2+1.7*fade,Qt::SolidLine,Qt::RoundCap));
        p.drawArc(ring,int((start-span*i/segments)*16),-std::max(1,int(span/segments*16)+1));
    }
    p.setPen(QPen(QColor(200,200,200,65),.8));p.drawLine(QPointF(c.x()-r+5,c.y()),QPointF(c.x()+r-5,c.y()));p.drawLine(QPointF(c.x(),c.y()-r+5),QPointF(c.x(),c.y()+r-5));
    // Rotate the opponent-axis display 120 degrees: red upper-left, green lower-left, blue right.
    QPointF direction((-.5f*value.x-.8660254f*value.y)/sensitivity,(-.8660254f*value.x+.5f*value.y)/sensitivity);float length=std::hypot(direction.x(),direction.y());if(length>1)direction/=length;
    QPointF handle=c+direction*(r-5);
    p.setPen(QPen(QColor("#17181b"),1));p.setBrush(QColor("#d1d1d1"));p.drawEllipse(handle,2.6,2.6);
    auto rr=rollerRect();p.setPen(QPen(QColor("#35363a"),1));p.setBrush(QColor("#101114"));p.drawRoundedRect(rr,4,4);
    p.save();p.setClipRect(rr.adjusted(4,1,-4,-1));float offset=std::fmod(value.master*120.f,5.f);
    for(float x=rr.left()+5+offset;x<rr.right()-3;x+=5){float fade=std::min({1.,(x-rr.left())/17.,(rr.right()-x)/17.});p.setPen(QColor(135,135,139,int(170*fade)));p.drawLine(QPointF(x,rr.top()+2),QPointF(x,rr.bottom()-2));}p.restore();
}
void ColorWheel::mousePressEvent(QMouseEvent *e){if(e->button()!=Qt::LeftButton)return;last=e->position();rolling=rollerRect().adjusted(0,-5,0,5).contains(last);dragging=rolling||discRect().adjusted(-8,-8,8,8).contains(last);if(dragging&&!rolling)move(last,e->modifiers());}
void ColorWheel::mouseMoveEvent(QMouseEvent *e){if(!(e->buttons()&Qt::LeftButton)||!dragging)return;if(rolling){float delta=(e->position().x()-last.x())*.003f;if(e->modifiers()&Qt::ShiftModifier)delta*=.1f;last=e->position();emit masterDragged(delta);}else move(e->position(),e->modifiers());}
void ColorWheel::mouseReleaseEvent(QMouseEvent *){rolling=dragging=false;}
void ColorWheel::move(QPointF pt,Qt::KeyboardModifiers mods) {
    auto d=discRect();float r=d.width()/2-5;
    auto toOpponent=[](QPointF screen){float x=screen.x(),y=-screen.y();return QPointF(-.5f*x+.8660254f*y,-.8660254f*x-.5f*y);};
    QPointF v=toOpponent((pt-d.center())/r);
    if(mods&Qt::ShiftModifier)v=QPointF(value.x/sensitivity,value.y/sensitivity)+toOpponent((pt-last)/r)*.1;
    float len=std::hypot(v.x(),v.y());if(len>1)v/=len;
    value.x=v.x()*sensitivity;value.y=v.y()*sensitivity;last=pt;update();emit valueChanged(value.x,value.y);
}
void ColorWheel::mouseDoubleClickEvent(QMouseEvent *e){if(!discRect().adjusted(-8,-8,8,8).contains(e->position()))return;value.x=value.y=0;update();emit valueChanged(0,0);}

EffectLibrary::EffectLibrary(QWidget *p):QListWidget(p){setDragEnabled(true);setSelectionMode(QAbstractItemView::SingleSelection);}
void EffectLibrary::startDrag(Qt::DropActions){if(!currentItem())return;auto mime=new QMimeData;mime->setData("application/x-splatlight-cst","cst");auto drag=new QDrag(this);drag->setMimeData(mime);drag->exec(Qt::CopyAction);}
void NodeGraph::dragEnterEvent(QDragEnterEvent *e){if(e->mimeData()->hasFormat("application/x-splatlight-cst"))e->acceptProposedAction();}
void NodeGraph::dragMoveEvent(QDragMoveEvent *e){if(e->mimeData()->hasFormat("application/x-splatlight-cst")&&hit(scenePoint(e->position()))>=0)e->acceptProposedAction();else e->ignore();}
void NodeGraph::dropEvent(QDropEvent *e){int i=hit(scenePoint(e->position()));if(i>=0&&e->mimeData()->hasFormat("application/x-splatlight-cst")){emit effectDropped(i);e->acceptProposedAction();}}
NodeGraph::NodeGraph(QWidget *p):QWidget(p){setAcceptDrops(true);setMinimumSize(270,160);setFocusPolicy(Qt::StrongFocus);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);setToolTip("点击选择节点 · 拖动排列（不改变处理顺序） · 双击改名 · 右键节点菜单\n滚轮缩放 · 拖动空白区域或中键平移 · 双击空白自动排列");}
void NodeGraph::setThumbnail(const QImage &image){thumbnail=image.scaled(180,100,Qt::KeepAspectRatio,Qt::SmoothTransformation);update();}
QPoint NodeGraph::nodeCenter(int index) const {return (pan+card(index).center()*scale()).toPoint();}
QPointF NodeGraph::alphaPort(int index,bool output) const {return pan+(output?card(index).topRight()+QPointF(7,44):card(index).topLeft()+QPointF(-7,44))*scale();}
void NodeGraph::resetLayout(){positions.clear();pan=QPointF();zoom=1;update();}
float NodeGraph::scale() const {int columns=std::max(1,(width()-110)/124),count=document?int(document->nodes.size()):1,rows=(count+columns-1)/columns;float fit=std::min(1.f,(height()-40.f)/std::max(100.f,rows*105.f));return zoom*std::max(.20f,fit);}
QPointF NodeGraph::scenePoint(QPointF point) const {return (point-pan)/scale();}
QRectF NodeGraph::card(int i) const {if(positions.contains(i))return {positions.value(i),QSizeF(90,67)};int columns=std::max(1,(width()-110)/124);int rows=document?(int(document->nodes.size())+columns-1)/columns:1;float x=70+(i%columns)*124,y=(rows==1?std::max(45,height()/2-70):35)+(i/columns)*105;return {x,y,90,67};}
int NodeGraph::hit(QPointF p) const {if(document)for(int i=int(document->nodes.size())-1;i>=0;i--)if(card(i).contains(p))return i;return -1;}
void NodeGraph::paintEvent(QPaintEvent *) {
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),QColor("#232428"));
    if(!document)return;
    p.translate(pan);p.scale(scale(),scale());
    QPointF inlet=scenePoint(QPointF(17,height()*.64)),outlet=scenePoint(QPointF(width()-17,height()*.64));
    auto link=[&](QPointF a,QPointF b){p.setPen(QPen(QColor("#8a8b8f"),1.3));p.drawLine(a,b);};
    if(!document->nodes.empty()){link(inlet,card(0).topLeft()+QPointF(-10,22));for(int i=1;i<int(document->nodes.size());i++)link(card(i-1).topRight()+QPointF(10,22),card(i).topLeft()+QPointF(-10,22));link(card(int(document->nodes.size())-1).topRight()+QPointF(10,22),outlet);}
    for(auto endpoint:{inlet,outlet}){p.setPen(QColor("#111216"));p.setBrush(QColor("#36373d"));p.drawRoundedRect(QRectF(endpoint-QPointF(6,11),QSizeF(12,22)),3,3);p.setBrush(QColor("#8fcb26"));p.drawEllipse(endpoint,3.5,3.5);}
    p.setBrush(Qt::NoBrush);p.setPen(QPen(QColor("#24b4df"),1.5,Qt::DashLine));
    for(int target=0;target<int(document->nodes.size());target++)for(auto id:document->nodes[target].alphaInputs){
        for(int source=0;source<int(document->nodes.size());source++)if(document->nodes[source].id==id){
            QPointF a=card(source).topRight()+QPointF(7,44),b=card(target).topLeft()+QPointF(-7,44);QPainterPath path(a);double dx=std::clamp(std::abs(b.x()-a.x())*.4,4.,60.);path.cubicTo(a+QPointF(dx,16),b+QPointF(-dx,16),b);p.drawPath(path);
        }
    }
    if(alphaDragging>=0)p.drawLine(card(alphaDragging).topRight()+QPointF(7,44),alphaEnd);
    for(int i=0;i<int(document->nodes.size());i++) {
        auto &n=document->nodes[i];auto r=card(i);bool selected=i==document->selected;
        p.setPen(Qt::NoPen);p.setBrush(QColor(0,0,0,65));p.drawRoundedRect(r.translated(2,3),3,3);
        p.setPen(QPen(selected?red:QColor("#141519"),selected?1.5:1));p.setBrush(QColor("#3c3d43"));p.drawRoundedRect(r,3,3);
        auto preview=r.adjusted(4,4,-4,-24);p.fillRect(preview,QColor("#111215"));
        if(!thumbnail.isNull()){p.save();p.setClipRect(preview);p.setOpacity(n.enabled?1.:.3);QSizeF sz=thumbnail.size();sz.scale(preview.size(),Qt::KeepAspectRatio);p.drawImage(QRectF(preview.center()-QPointF(sz.width()/2,sz.height()/2),sz),thumbnail);p.restore();}
        p.setPen(QPen(n.enabled?QColor("#86aeca"):QColor("#55565a"),2));p.drawLine(preview.bottomLeft()+QPointF(0,3),preview.bottomRight()+QPointF(0,3));
        p.setPen(n.enabled?label:QColor("#78797b"));p.setFont(QFont("Arial",9));p.drawText(r.adjusted(6,46,-5,-2),Qt::AlignLeft|Qt::AlignVCenter,QString("%1").arg(i+1,2,10,QChar('0')));
        if(n.cst){p.setPen(n.cst->enabled?QColor("#90c8ed"):QColor("#777880"));p.setFont(QFont("Arial",8,QFont::Bold));p.drawText(r.adjusted(43,46,-5,-2),Qt::AlignRight|Qt::AlignVCenter,"FX");}
        if(!n.cst&&(n.selection||n.maskOnly)){p.setPen(QColor("#24b4df"));p.drawText(r.adjusted(43,46,-5,-2),Qt::AlignRight|Qt::AlignVCenter,"α");}
        p.setFont(QFont("Arial",8));p.drawText(QRectF(r.x()-10,r.bottom()+6,r.width()+20,17),Qt::AlignCenter,p.fontMetrics().elidedText(n.name,Qt::ElideRight,105));
        for(int row=0;row<2;row++){QColor col=row?QColor("#24b4df"):QColor("#91c83f");p.setPen(QPen(QColor("#15161a"),.8));p.setBrush(col);QPointF a(r.left()-7,r.top()+22+22*row);p.drawPolygon(QPolygonF{a+QPointF(-3,-4),a+QPointF(4,0),a+QPointF(-3,4)});p.drawRect(QRectF(r.right()+3,r.top()+18+22*row,7,7));}
        if(!n.enabled){p.setPen(QPen(QColor("#aaaab0"),1));p.drawLine(preview.topLeft(),preview.bottomRight());}
    }
}
void NodeGraph::mousePressEvent(QMouseEvent *e){
    setFocus(Qt::MouseFocusReason);
    auto point=scenePoint(e->position());
    if(document)for(int j=0;j<int(document->nodes.size());j++){
        if(QLineF(point,card(j).topRight()+QPointF(7,44)).length()<10&&e->button()==Qt::LeftButton){alphaDragging=j;alphaEnd=point;update();return;}
        if(QLineF(point,card(j).topLeft()+QPointF(-7,44)).length()<10&&e->button()==Qt::RightButton){emit alphaDisconnected(j);return;}
    }
    int i=hit(point);
    if(e->button()==Qt::MiddleButton||(e->button()==Qt::LeftButton&&i<0)){panning=true;panLast=e->position();setCursor(Qt::ClosedHandCursor);return;}
    if(i>=0){emit selected(i);if(e->button()==Qt::LeftButton){dragging=i;dragOffset=scenePoint(e->position())-card(i).topLeft();setCursor(Qt::ClosedHandCursor);}}
}
void NodeGraph::contextMenuEvent(QContextMenuEvent *e){if(e->reason()==QContextMenuEvent::Mouse){int i=hit(scenePoint(e->pos()));if(i>=0)emit selected(i);}emit contextRequested(e->globalPos());e->accept();}
void NodeGraph::mouseMoveEvent(QMouseEvent *e){
    if(alphaDragging>=0){alphaEnd=scenePoint(e->position());update();return;}
    if(panning){pan+=e->position()-panLast;panLast=e->position();update();return;}
    if(dragging>=0&&(e->buttons()&Qt::LeftButton)){positions[dragging]=scenePoint(e->position())-dragOffset;update();}
}
void NodeGraph::mouseReleaseEvent(QMouseEvent *e){
    if(alphaDragging>=0&&document){int source=alphaDragging;alphaDragging=-1;auto p=scenePoint(e->position());for(int j=0;j<int(document->nodes.size());j++)if(QLineF(p,card(j).topLeft()+QPointF(-7,44)).length()<12){emit alphaConnected(source,j);break;}update();}
    dragging=-1;panning=false;unsetCursor();}
void NodeGraph::mouseDoubleClickEvent(QMouseEvent *e){int i=hit(scenePoint(e->position()));if(i>=0)emit rename(i);else if(e->button()==Qt::LeftButton)resetLayout();}
void NodeGraph::wheelEvent(QWheelEvent *e){auto before=scenePoint(e->position());zoom=std::clamp(zoom*std::pow(1.0015f,float(e->angleDelta().y())),.3f,3.f);pan=e->position()-before*scale();update();e->accept();}

#include <QMenu>
#include "cie1931_locus.h"
#include <QActionGroup>
ScopesWidget::ScopesWidget(QWidget *p):QWidget(p){setMinimumSize(220,150);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);setToolTip("Full viewer pixels, 1024 numeric RGB levels. CIE xy assumes linear Rec.709 RGB primaries; source colorimetry is not calibrated. Histogram height is logarithmic. Numeric RGB bins clamp values to [0,1]; negative/overrange pixels are counted separately, nonfinite pixels excluded. CIE conversion clamps negative RGB to zero. Spectral-locus reference: CIE 2019, DOI 10.25039/CIE.DS.mifmy4x4, 5 nm samples, CC BY-SA 4.0 (https://creativecommons.org/licenses/by-sa/4.0/).");}
void ScopesWidget::setImage(const QImage &){ }
void ScopesWidget::setFrame(const ScopeFrame &f){plots=f.plots;sourceSize=f.sourceSize;negative=f.negative;overrange=f.overrange;nonfinite=f.nonfinite;latencyMs=f.latencyMs;update();}
void ScopesWidget::setMode(int m){mode=std::clamp(m,0,4);cellModes[0]=mode;update();}
void ScopesWidget::setCellMode(int cell,int type){if(cell<0||cell>=4)return;cellModes[cell]=std::clamp(type,0,4);if(cell==0)mode=cellModes[0];update();}
int ScopesWidget::cellMode(int cell)const{return cell>=0&&cell<4?cellModes[cell]:-1;}
void ScopesWidget::setLayoutCount(int n){layoutCount=n==4?4:n==2?2:1;update();}
QSize ScopesWidget::requestedPlotSize()const{int cols=layoutCount==1?1:2,rows=layoutCount==4?2:1;return QSize(std::clamp(int((width()/cols-48)*devicePixelRatioF()),256,2048),std::clamp(int((height()/rows-60)*devicePixelRatioF()),256,1024));}
void ScopesWidget::paintEvent(QPaintEvent *){
 QPainter p(this);p.fillRect(rect(),QColor("#111216"));p.setFont(QFont("Arial",9));
 const QStringList names={"Waveform RGB","RGB Parade","Vectorscope Cb/Cr","Histogram RGB · log","CIE xy · linear Rec.709 assumption"};
 int cols=layoutCount==1?1:2,rows=layoutCount==4?2:1;
 for(int cell=0;cell<layoutCount;cell++){
  int type=cellModes[cell];
  QRectF outer((cell%cols)*width()/double(cols),(cell/cols)*height()/double(rows),width()/double(cols),height()/double(rows));QRectF area=outer.adjusted(38,25,-10,-28);
  if(type==2||type==4){const double ratio=type==2?1.:8./9.;const double h=std::min(area.height(),area.width()/ratio),w=h*ratio;area=QRectF(area.center().x()-w/2,area.center().y()-h/2,w,h);}
  p.setPen(QColor("#b8b9bf"));p.drawText(outer.adjusted(8,2,-26,0),Qt::AlignTop|Qt::AlignLeft,p.fontMetrics().elidedText(names[type],Qt::ElideRight,std::max(0,int(outer.width()-34))));
  p.setBrush(QColor("#a4a6af"));p.setPen(Qt::NoPen);const QPointF arrow(outer.right()-14,12+outer.top());p.drawPolygon(QPolygonF{arrow+QPointF(-4,-2),arrow+QPointF(4,-2),arrow+QPointF(0,2)});p.setBrush(Qt::NoBrush);
  if(!plots[type].isNull())p.drawImage(area,plots[type]);else{p.setPen(QColor("#747478"));p.drawText(area,Qt::AlignCenter,"Waiting for full precision viewer samples");}
  p.setPen(QColor("#45464d"));p.drawRect(area);
  if(type<2){for(int i=0;i<=4;i++){double y=area.top()+area.height()*i/4.;p.setPen(QColor(100,100,110,100));p.drawLine(QPointF(area.left(),y),QPointF(area.right(),y));p.setPen(QColor("#9799a2"));p.drawText(QRectF(outer.left(),y-7,33,14),Qt::AlignRight|Qt::AlignVCenter,QString::number(1023-i*1023/4));}}
  if(type==1){for(int c=0;c<3;c++){p.setPen(QColor("#8c8e96"));p.drawText(QRectF(area.left()+area.width()*c/3,area.bottom()+2,area.width()/3,14),Qt::AlignCenter,QString("RGB").mid(c,1));}}
  if(type==2){p.setPen(QColor("#555762"));p.drawEllipse(area.center(),area.width()*.25,area.height()*.25);p.drawLine(QPointF(area.center().x(),area.top()),QPointF(area.center().x(),area.bottom()));p.drawLine(QPointF(area.left(),area.center().y()),QPointF(area.right(),area.center().y()));}
  if(type==2){const QString labels="RYGCBM";const std::array<QVector3D,6> colors={QVector3D(1,0,0),QVector3D(1,1,0),QVector3D(0,1,0),QVector3D(0,1,1),QVector3D(0,0,1),QVector3D(1,0,1)};for(int c=0;c<6;c++){auto rgb=colors[c];double y=.2126*rgb.x()+.7152*rgb.y()+.0722*rgb.z();double cb=(rgb.z()-y)/1.8556,cr=(rgb.x()-y)/1.5748;QPointF target(area.left()+(cb+.5)*area.width(),area.bottom()-(cr+.5)*area.height());p.setPen(QColor::fromRgbF(rgb.x(),rgb.y(),rgb.z()));p.drawRect(QRectF(target.x()-3,target.y()-3,6,6));p.drawText(QPointF(std::clamp(target.x()+5,area.left()+2,area.right()-12),std::clamp(target.y()-2,area.top()+12,area.bottom()-3)),labels.mid(c,1));}}
  if(type==4){
   auto mapXY=[&](QPointF xy){return QPointF(area.left()+xy.x()/.8*area.width(),area.bottom()-xy.y()/.9*area.height());};
   p.setFont(QFont("Arial",8));
   for(int i=0;i<=4;i++){double x=area.left()+area.width()*i/4.;p.setPen(QColor(100,100,110,100));p.drawLine(QPointF(x,area.top()),QPointF(x,area.bottom()));p.setPen(QColor("#9799a2"));p.drawText(QRectF(x-18,area.bottom()+1,36,14),Qt::AlignCenter,QString::number(i*.2,'f',1));}
   for(int i=0;i<=3;i++){double y=area.bottom()-area.height()*i/3.;p.setPen(QColor(100,100,110,100));p.drawLine(QPointF(area.left(),y),QPointF(area.right(),y));p.setPen(QColor("#9799a2"));p.drawText(QRectF(area.left()-33,y-7,28,14),Qt::AlignRight|Qt::AlignVCenter,QString::number(i*.3,'f',1));}
   QPolygonF spectral;for(auto xy:ScopeReference::cie1931Locus)spectral<<mapXY(xy);p.setPen(QColor("#b7c1c7"));p.drawPolyline(spectral);p.setPen(QColor("#92789d"));p.drawLine(spectral.last(),spectral.first());
   p.setPen(QColor("#7b8090"));QPolygonF triangle;for(auto xy:{QPointF(.64,.33),QPointF(.30,.60),QPointF(.15,.06)})triangle<<mapXY(xy);p.drawPolygon(triangle);
   const QPointF white=mapXY(QPointF(.3127,.3290));p.drawLine(white+QPointF(-3,0),white+QPointF(3,0));p.drawLine(white+QPointF(0,-3),white+QPointF(0,3));p.drawText(white+QPointF(5,-3),"D65");p.drawText(QRectF(area.right()-35,area.bottom()+14,35,12),Qt::AlignRight,"x");p.drawText(QRectF(area.left()-32,area.top()-14,28,12),Qt::AlignRight,"y");p.setFont(QFont("Arial",9));
  }
 }
 p.setPen(QColor("#92959e"));p.setFont(QFont("Arial",8));p.drawText(QRectF(6,height()-15,width()-12,14),Qt::AlignRight,QString("%1×%2 · %3 ms · <0 %4  >1 %5  invalid %6").arg(sourceSize.width()).arg(sourceSize.height()).arg(latencyMs,0,'f',1).arg(negative).arg(overrange).arg(nonfinite));
}

void ScopesWidget::mousePressEvent(QMouseEvent *event){
 if(event->button()!=Qt::LeftButton||event->position().x()<0||event->position().y()<0){QWidget::mousePressEvent(event);return;}
 const int cols=layoutCount==1?1:2,rows=layoutCount==4?2:1;
 const double cw=width()/double(cols),ch=height()/double(rows);
 const int col=int(event->position().x()/std::max(1.,cw)),row=int(event->position().y()/std::max(1.,ch)),cell=row*cols+col;
 if(col<0||col>=cols||row<0||row>=rows||cell>=layoutCount||event->position().y()-row*ch>=24){QWidget::mousePressEvent(event);return;}
 auto menu=new QMenu(this);menu->setObjectName("scopeTypeMenu");menu->setAttribute(Qt::WA_DeleteOnClose);menu->setToolTipsVisible(true);
 const QStringList names={"Waveform","RGB Parade","Vectorscope","Histogram","CIE Chromaticity"};
 auto group=new QActionGroup(menu);group->setExclusive(true);
 for(int type=0;type<5;type++){auto action=menu->addAction(names[type]);action->setObjectName(QString("scopeType_%1").arg(type));if(type==4)action->setToolTip("CIE 1931 2° spectral-locus reference: CIE 2019, DOI 10.25039/CIE.DS.mifmy4x4. Coordinates sampled at 5 nm; CC BY-SA 4.0, https://creativecommons.org/licenses/by-sa/4.0/. Viewer conversion assumes linear Rec.709 RGB; source colorimetry is not calibrated.");action->setCheckable(true);group->addAction(action);action->setChecked(cellModes[cell]==type);connect(action,&QAction::triggered,this,[this,cell,type]{setCellMode(cell,type);if(cell==0)emit modeChanged(type);});}
 menu->popup(mapToGlobal(QPoint(int(col*cw+8),int(row*ch+24))));event->accept();
}

ClipTimeline::ClipTimeline(QWidget *p):QWidget(p){setMinimumHeight(57);setMaximumHeight(66);setMouseTracking(true);}
void ClipTimeline::seekAt(float x){time=std::clamp((x-30)/std::max(1.f,float(width()-40)),0.f,1.f)*duration;emit seek(time);update();}
void ClipTimeline::mousePressEvent(QMouseEvent *e){if(e->button()==Qt::LeftButton)seekAt(e->position().x());}
void ClipTimeline::mouseMoveEvent(QMouseEvent *e){if(e->buttons()&Qt::LeftButton)seekAt(e->position().x());}
void ClipTimeline::paintEvent(QPaintEvent *){QPainter p(this);p.fillRect(rect(),QColor("#23242a"));QRectF r(30,1,width()-40,28);ruler(p,r,duration,fps);p.setPen(QColor("#c3c3c6"));p.setFont(QFont("Arial",8));p.drawText(QRectF(2,31,25,20),Qt::AlignCenter,"V1");QRectF clip(30,36,width()-40,13);p.fillRect(clip,QColor("#327d9b"));p.setPen(QColor("#14171c"));p.drawRect(clip);p.setPen(QColor("#b7d2db"));p.setFont(QFont("Arial",8));p.drawText(clip.adjusted(6,0,-6,0),Qt::AlignVCenter,"4D Gaussian Scene");playhead(p,30+(width()-40)*std::clamp(time/std::max(.001f,duration),0.f,1.f),0,height()-4);}

ViewerScrubber::ViewerScrubber(QWidget *p):QWidget(p){setFixedHeight(16);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);setToolTip("单击或拖动定位时间");}
QRectF ViewerScrubber::track() const {return {10,height()/2.-1,width()-20.,2};}
void ViewerScrubber::seekAt(float x){auto r=track();time=std::clamp(float((x-r.left())/std::max(1.,r.width())),0.f,1.f)*duration;emit seek(time);update();}
void ViewerScrubber::mousePressEvent(QMouseEvent *e){if(e->button()==Qt::LeftButton)seekAt(e->position().x());}
void ViewerScrubber::mouseMoveEvent(QMouseEvent *e){if(e->buttons()&Qt::LeftButton)seekAt(e->position().x());}
void ViewerScrubber::paintEvent(QPaintEvent *){
    QPainter p(this);p.fillRect(rect(),QColor("#1c1d21"));auto r=track();p.fillRect(r,QColor("#3a3b41"));
    float x=r.left()+r.width()*std::clamp(time/std::max(.001f,duration),0.f,1.f);
    p.fillRect(QRectF(x-1,2,2,height()-4),QColor("#e8e8ea"));
}

TrackerGraph::TrackerGraph(QWidget *p):QWidget(p){setMinimumSize(220,115);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);}
void TrackerGraph::seekAt(float x){float t=std::clamp((x-14)/std::max(1.f,float(width()-28)),0.f,1.f)*duration;emit seek(t);update();}
void TrackerGraph::mousePressEvent(QMouseEvent *e){if(e->button()==Qt::LeftButton)seekAt(e->position().x());}
void TrackerGraph::mouseMoveEvent(QMouseEvent *e){if(e->buttons()&Qt::LeftButton)seekAt(e->position().x());}
void TrackerGraph::paintEvent(QPaintEvent *){
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.fillRect(rect(),QColor("#202127"));QRectF area(14,29,width()-28,height()-47);ruler(p,QRectF(14,0,width()-28,27),duration,fps);
    p.setPen(QColor("#292a30"));for(int i=0;i<5;i++){float y=area.top()+area.height()*i/4;p.drawLine(QPointF(area.left(),y),QPointF(area.right(),y));}
    if(!document||document->selected<0||document->selected>=int(document->nodes.size()))return;
    auto &node=document->nodes[document->selected];auto &keys=node.activeWindowKeys();
    QColor colors[]={QColor("#3fcf6a"),QColor("#4f8dff"),QColor("#e052c9")};
    auto xAt=[&](float t){return area.left()+area.width()*std::clamp(t/std::max(.001f,duration),0.f,1.f);};
    if(tracking){
        float lo=xAt(progressMin),hi=xAt(progressMax);
        p.fillRect(QRectF(lo,area.top(),std::max(1.f,hi-lo),area.height()),QColor(68,112,90,35));
        
    }
    if(!keys.empty()){
        int samples=std::max(2,int(area.width()/2));std::vector<QVector3D> offsets(samples+1);auto origin=keys.front().center;float extent=.05f;
        for(int i=0;i<=samples;i++){float sampleTime=duration*i/samples;offsets[i]=node.windowAt(sampleTime).center-origin;for(int c=0;c<3;c++)if(visible[c]&&(!tracking||(sampleTime>=progressMin&&sampleTime<=progressMax)))extent=std::max(extent,std::abs(offsets[i][c]));}
        for(int c=0;c<3;c++){if(!visible[c])continue;QPainterPath path;bool drawing=false;for(int i=0;i<=samples;i++){float t=duration*i/samples;if(tracking&&(t<progressMin||t>progressMax))continue;QPointF pt(area.left()+area.width()*i/samples,area.center().y()-offsets[i][c]/extent*area.height()*.4f);if(drawing)path.lineTo(pt);else path.moveTo(pt);drawing=true;}p.setPen(QPen(colors[c],1.2));p.setBrush(Qt::NoBrush);p.drawPath(path);}
        float tolerance=.5f/std::max(1.f,fps);
        for(auto &k:keys){if(tracking&&(k.time<progressMin||k.time>progressMax))continue;float x=xAt(k.time),y=area.top()+8;bool current=std::abs(k.time-document->time)<=tolerance;p.setPen(QColor("#17181c"));p.setBrush(current?QColor("#f0a43a"):QColor("#c9c9ce"));p.drawPolygon(QPolygonF{QPointF(x,y-4),QPointF(x+4,y),QPointF(x,y+4),QPointF(x-4,y)});}
    }else {p.setPen(QColor("#717279"));p.setFont(QFont("Arial",9));p.drawText(area,Qt::AlignCenter,"No tracking data");}
    auto w=node.windowAt(document->time);p.setFont(QFont("Arial",9));for(int c=0;c<3;c++){p.setPen(visible[c]?colors[c]:QColor("#4a4b50"));p.drawText(QRectF(area.right()-190+c*62,area.bottom()-14,58,17),Qt::AlignRight,QString::number(w.center[c],'f',2));}
    playhead(p,area.left()+area.width()*std::clamp(document->time/std::max(.001f,duration),0.f,1.f),0,area.bottom());
}
