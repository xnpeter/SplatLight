#include "widgets.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QContextMenuEvent>
#include <QLineEdit>
#include <QConicalGradient>
#include <QRadialGradient>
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
ColorWheel::ColorWheel(QString t,float s,QWidget *p):QWidget(p),title(t),sensitivity(s) {
    setMinimumSize(110,142);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
    setToolTip("拖动色轮调整偏色 · Shift 精细调整 · 双击色轮复位偏色\n拖动底部刻度轮调整主控");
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
void ColorWheel::paintEvent(QPaintEvent *) {
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setPen(label);p.setFont(QFont("Arial",10));p.drawText(QRect(0,0,width(),20),Qt::AlignCenter,title);
    auto d=discRect();auto c=d.center();float r=d.width()/2;
    p.setBrush(QColor("#111215"));p.setPen(QPen(QColor("#111215"),8));p.drawEllipse(d);
    p.drawImage(d,disc);
    QConicalGradient rainbow(c,120);for(int i=0;i<=12;i++)rainbow.setColorAt(i/12.,QColor::fromHsvF(i==12?0:i/12.,1,1));
    p.setBrush(Qt::NoBrush);p.setPen(QPen(QBrush(rainbow),2.5));p.drawEllipse(d.adjusted(3,3,-3,-3));
    p.setPen(QPen(QColor("#8b8b8e"),2.5,Qt::SolidLine,Qt::RoundCap));p.drawArc(d.adjusted(-5,-5,5,5),-90*16,265*16);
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

NodeGraph::NodeGraph(QWidget *p):QWidget(p){setMinimumSize(270,160);setFocusPolicy(Qt::StrongFocus);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);setToolTip("点击选择节点 · 拖动排列（不改变处理顺序） · 双击改名 · 右键节点菜单\n滚轮缩放 · 拖动空白区域或中键平移 · 双击空白自动排列");}
void NodeGraph::setThumbnail(const QImage &image){thumbnail=image.scaled(180,100,Qt::KeepAspectRatio,Qt::SmoothTransformation);update();}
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
    for(int i=0;i<int(document->nodes.size());i++) {
        auto &n=document->nodes[i];auto r=card(i);bool selected=i==document->selected;
        p.setPen(Qt::NoPen);p.setBrush(QColor(0,0,0,65));p.drawRoundedRect(r.translated(2,3),3,3);
        p.setPen(QPen(selected?red:QColor("#141519"),selected?1.5:1));p.setBrush(QColor("#3c3d43"));p.drawRoundedRect(r,3,3);
        auto preview=r.adjusted(4,4,-4,-24);p.fillRect(preview,QColor("#111215"));
        if(!thumbnail.isNull()){p.save();p.setClipRect(preview);p.setOpacity(n.enabled?1.:.3);QSizeF sz=thumbnail.size();sz.scale(preview.size(),Qt::KeepAspectRatio);p.drawImage(QRectF(preview.center()-QPointF(sz.width()/2,sz.height()/2),sz),thumbnail);p.restore();}
        p.setPen(QPen(n.enabled?QColor("#86aeca"):QColor("#55565a"),2));p.drawLine(preview.bottomLeft()+QPointF(0,3),preview.bottomRight()+QPointF(0,3));
        p.setPen(n.enabled?label:QColor("#78797b"));p.setFont(QFont("Arial",9));p.drawText(r.adjusted(6,46,-5,-2),Qt::AlignLeft|Qt::AlignVCenter,QString("%1").arg(i+1,2,10,QChar('0')));
        p.setFont(QFont("Arial",8));p.drawText(QRectF(r.x()-10,r.bottom()+6,r.width()+20,17),Qt::AlignCenter,p.fontMetrics().elidedText(n.name,Qt::ElideRight,105));
        for(int row=0;row<2;row++){QColor col=row?QColor("#24b4df"):QColor("#91c83f");p.setPen(QPen(QColor("#15161a"),.8));p.setBrush(col);QPointF a(r.left()-7,r.top()+22+22*row);p.drawPolygon(QPolygonF{a+QPointF(-3,-4),a+QPointF(4,0),a+QPointF(-3,4)});p.drawRect(QRectF(r.right()+3,r.top()+18+22*row,7,7));}
        if(!n.enabled){p.setPen(QPen(QColor("#aaaab0"),1));p.drawLine(preview.topLeft(),preview.bottomRight());}
    }
}
void NodeGraph::mousePressEvent(QMouseEvent *e){
    setFocus(Qt::MouseFocusReason);
    int i=hit(scenePoint(e->position()));
    if(e->button()==Qt::MiddleButton||(e->button()==Qt::LeftButton&&i<0)){panning=true;panLast=e->position();setCursor(Qt::ClosedHandCursor);return;}
    if(i>=0){emit selected(i);if(e->button()==Qt::LeftButton){dragging=i;dragOffset=scenePoint(e->position())-card(i).topLeft();setCursor(Qt::ClosedHandCursor);}}
}
void NodeGraph::contextMenuEvent(QContextMenuEvent *e){if(e->reason()==QContextMenuEvent::Mouse){int i=hit(scenePoint(e->pos()));if(i>=0)emit selected(i);}emit contextRequested(e->globalPos());e->accept();}
void NodeGraph::mouseMoveEvent(QMouseEvent *e){
    if(panning){pan+=e->position()-panLast;panLast=e->position();update();return;}
    if(dragging>=0&&(e->buttons()&Qt::LeftButton)){positions[dragging]=scenePoint(e->position())-dragOffset;update();}
}
void NodeGraph::mouseReleaseEvent(QMouseEvent *){dragging=-1;panning=false;unsetCursor();}
void NodeGraph::mouseDoubleClickEvent(QMouseEvent *e){int i=hit(scenePoint(e->position()));if(i>=0)emit rename(i);else if(e->button()==Qt::LeftButton)resetLayout();}
void NodeGraph::wheelEvent(QWheelEvent *e){auto before=scenePoint(e->position());zoom=std::clamp(zoom*std::pow(1.0015f,float(e->angleDelta().y())),.3f,3.f);pan=e->position()-before*scale();update();e->accept();}

ScopesWidget::ScopesWidget(QWidget *p):QWidget(p){setMinimumSize(220,150);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);}
void ScopesWidget::setImage(const QImage &image){source=image.scaled(420,240,Qt::IgnoreAspectRatio,Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);rebuild();update();}
void ScopesWidget::setMode(int m){mode=m==1?1:0;rebuild();update();}
void ScopesWidget::rebuild(){
    trace=QImage(768,384,QImage::Format_RGB32);trace.fill(Qt::black);if(source.isNull())return;
    // Accumulate the actual displayed image into RGB density histograms.
    std::vector<unsigned short> bins(768*384*3,0);
    for(int y=0;y<source.height();y++){auto row=reinterpret_cast<const QRgb*>(source.constScanLine(y));for(int x=0;x<source.width();x++){int channels[3]={qRed(row[x]),qGreen(row[x]),qBlue(row[x])};for(int c=0;c<3;c++){int xx=mode?c*256+x*255/std::max(1,source.width()-1):x*767/std::max(1,source.width()-1);int yy=383-channels[c]*383/255;auto &v=bins[(yy*768+xx)*3+c];if(v<65000)v++;}}}
    for(int y=0;y<384;y++){auto row=reinterpret_cast<QRgb*>(trace.scanLine(y));for(int x=0;x<768;x++){int v[3];for(int c=0;c<3;c++)v[c]=std::min(255,int(48*std::log1p(bins[(y*768+x)*3+c])));row[x]=qRgb(v[0],v[1],v[2]);}}
}
void ScopesWidget::paintEvent(QPaintEvent *){
    QPainter p(this);p.fillRect(rect(),Qt::black);QRectF area(40,10,width()-50,height()-29);p.setFont(QFont("Arial",9));
    if(!trace.isNull())p.drawImage(area,trace);
    for(int i=0;i<=8;i++){float y=area.top()+area.height()*i/8;int val=i==0?1023:1024-i*128;p.setPen(QColor("#4f4310"));p.drawLine(QPointF(area.left(),y),QPointF(area.right(),y));p.setPen(QColor("#ae961b"));p.drawText(QRectF(0,y-7,33,14),Qt::AlignRight|Qt::AlignVCenter,QString::number(val));}
    p.setPen(QColor("#756415"));for(int i=0;i<=48;i++){float x=area.left()+area.width()*i/48;p.drawLine(QPointF(x,area.bottom()),QPointF(x,area.bottom()+4));}
    if(source.isNull()){p.setPen(QColor("#747478"));p.drawText(area,Qt::AlignCenter,"Waiting for viewer image");}
    if(mode){p.setPen(QColor("#37373b"));for(int i=1;i<3;i++){float x=area.left()+area.width()*i/3;p.drawLine(QPointF(x,area.top()),QPointF(x,area.bottom()));}p.setFont(QFont("Arial",8));for(int i=0;i<3;i++){p.setPen(i==0?QColor("#b56666"):i==1?QColor("#72b481"):QColor("#6488bd"));p.drawText(QRectF(area.left()+area.width()*i/3,area.bottom()+4,area.width()/3,14),Qt::AlignCenter,QString("RGB").mid(i,1));}}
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
    auto &node=document->nodes[document->selected];auto &keys=node.windowKeys;
    QColor colors[]={QColor("#3fcf6a"),QColor("#4f8dff"),QColor("#e052c9")};
    auto xAt=[&](float t){return area.left()+area.width()*std::clamp(t/std::max(.001f,duration),0.f,1.f);};
    if(!keys.empty()){
        int samples=std::max(2,int(area.width()/2));std::vector<QVector3D> offsets(samples+1);auto origin=keys.front().center;float extent=.05f;
        for(int i=0;i<=samples;i++){offsets[i]=node.windowAt(duration*i/samples).center-origin;for(int c=0;c<3;c++)if(visible[c])extent=std::max(extent,std::abs(offsets[i][c]));}
        for(int c=0;c<3;c++){if(!visible[c])continue;QPainterPath path;for(int i=0;i<=samples;i++){QPointF pt(area.left()+area.width()*i/samples,area.center().y()-offsets[i][c]/extent*area.height()*.4f);if(i)path.lineTo(pt);else path.moveTo(pt);}p.setPen(QPen(colors[c],1.2));p.setBrush(Qt::NoBrush);p.drawPath(path);}
        float tolerance=.5f/std::max(1.f,fps);
        for(auto &k:keys){float x=xAt(k.time),y=area.top()+8;bool current=std::abs(k.time-document->time)<=tolerance;p.setPen(QColor("#17181c"));p.setBrush(current?QColor("#f0a43a"):QColor("#c9c9ce"));p.drawPolygon(QPolygonF{QPointF(x,y-4),QPointF(x+4,y),QPointF(x,y+4),QPointF(x-4,y)});}
    }else {p.setPen(QColor("#717279"));p.setFont(QFont("Arial",9));p.drawText(area,Qt::AlignCenter,"No tracking data");}
    auto w=node.windowAt(document->time);p.setFont(QFont("Arial",9));for(int c=0;c<3;c++){p.setPen(visible[c]?colors[c]:QColor("#4a4b50"));p.drawText(QRectF(area.right()-190+c*62,area.bottom()-14,58,17),Qt::AlignRight,QString::number(w.center[c],'f',2));}
    playhead(p,area.left()+area.width()*std::clamp(document->time/std::max(.001f,duration),0.f,1.f),0,area.bottom());
}
