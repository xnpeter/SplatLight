#include "../src/widgets.h"
#include "../src/scopes.h"
#include <QApplication>
#include <QMenu>
#include <QMouseEvent>
#include <QImage>
#include <iostream>
#include <algorithm>
#include <cmath>
static int failures=0;
static void check(bool value,const char *message){if(!value){failures++;std::cerr<<"FAIL "<<message<<'\n';}}
int main(int argc,char **argv){
 QApplication app(argc,argv);ScopesWidget widget;widget.resize(1000,600);widget.show();app.processEvents();
 for(int c=0;c<4;c++)check(widget.cellMode(c)==c,"independent initial modes");
 widget.setCellMode(1,4);widget.setCellMode(2,4);widget.setCellMode(3,0);widget.setMode(2);
 check(widget.cellMode(0)==2&&widget.cellMode(1)==4&&widget.cellMode(2)==4&&widget.cellMode(3)==0,"global mode affects first cell only, duplicate types allowed");
 for(int layout:{1,2,4,1,4})widget.setLayoutCount(layout);
 check(widget.cellMode(0)==2&&widget.cellMode(1)==4&&widget.cellMode(2)==4&&widget.cellMode(3)==0,"layouts preserve all cell choices");
 widget.setCellMode(-1,3);widget.setCellMode(4,3);check(widget.cellMode(-1)==-1&&widget.cellMode(4)==-1,"invalid cell indices safe");
 ScopeFrame frame;for(int type=0;type<5;type++){frame.plots[type]=QImage(256,256,QImage::Format_RGBA8888);frame.plots[type].fill(QColor(30+type*35,45,70));}frame.sourceSize=QSize(1920,1080);widget.setFrame(frame);
 for(int layout:{1,2,4}){widget.setLayoutCount(layout);QImage image(widget.size(),QImage::Format_ARGB32);image.fill(Qt::transparent);widget.render(&image);check(qAlpha(image.pixel(60,60))==255,"populated layout renders");check(widget.requestedPlotSize().width()>=256,"physical plot size valid");}
 auto plotBounds=[&](int type){widget.setLayoutCount(1);widget.setMode(type);QImage image(widget.size(),QImage::Format_ARGB32);image.fill(Qt::transparent);widget.render(&image);const QRgb color=frame.plots[type].pixel(0,0);int left=image.width(),right=-1,top=image.height(),bottom=-1;for(int y=0;y<image.height();y++)for(int x=0;x<image.width();x++)if(image.pixel(x,y)==color){left=std::min(left,x);right=std::max(right,x);top=std::min(top,y);bottom=std::max(bottom,y);}return QRect(left,top,right-left+1,bottom-top+1);};
 auto vectorBounds=plotBounds(2),cieBounds=plotBounds(4);check(vectorBounds.width()>0&&std::abs(vectorBounds.width()-vectorBounds.height())<=2,"vector fixture renders at equal horizontal and vertical scale");check(cieBounds.width()>0&&std::abs(double(cieBounds.width())/cieBounds.height()-8./9.)<.01,"CIE fixture preserves x/y unit aspect");widget.setMode(2);
 widget.setLayoutCount(4);int notifications=0,last=-1;QObject::connect(&widget,&ScopesWidget::modeChanged,[&](int type){notifications++;last=type;});
 auto select=[&](QPoint pos,int type){QMouseEvent event(QEvent::MouseButtonPress,QPointF(pos),QPointF(widget.mapToGlobal(pos)),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&widget,&event);app.processEvents();auto menu=widget.findChild<QMenu*>("scopeTypeMenu");check(menu!=nullptr,"header opens scope menu");if(!menu)return;check(menu->actions().size()==5,"menu offers all five types");int checked=0;for(auto action:menu->actions())checked+=action->isChecked();check(checked==1,"only current menu type checked");auto action=menu->findChild<QAction*>(QString("scopeType_%1").arg(type));check(action!=nullptr,"named scope action exists");if(action)action->trigger();menu->close();app.sendPostedEvents(nullptr,QEvent::DeferredDelete);};
 select(QPoint(550,12),1);check(widget.cellMode(1)==1&&widget.cellMode(0)==2&&notifications==0,"second menu independent, no global signal");
 select(QPoint(30,312),0);select(QPoint(550,312),2);check(widget.cellMode(2)==0&&widget.cellMode(3)==2&&notifications==0,"bottom cells have independent menus");
 select(QPoint(30,12),4);check(widget.cellMode(0)==4&&widget.cellMode(1)==1&&notifications==1&&last==4,"first menu updates global mode signal");
 widget.setMode(3);check(notifications==1&&widget.cellMode(0)==3,"external mode does not loop signal");
 QMouseEvent body(QEvent::MouseButtonPress,QPointF(100,100),QPointF(widget.mapToGlobal(QPoint(100,100))),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&widget,&body);check(widget.findChild<QMenu*>("scopeTypeMenu")==nullptr,"plot body does not open menu");
 std::cout<<(failures?"FAIL ":"PASS ")<<"scope cell choices, layout preservation, five-type menu, first-cell synchronization, and rendering\n";return failures?1:0;
}
