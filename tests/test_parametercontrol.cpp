#include "../src/widgets.h"
#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QVBoxLayout>
#include <cmath>
#include <iostream>

static int failures=0;
static void check(bool condition,const char *message){if(!condition){std::cerr<<"FAIL: "<<message<<'\n';++failures;}}
static void mouse(QWidget *target,QEvent::Type type,QPointF global,Qt::KeyboardModifiers modifiers={}){
    QPointF local=global-target->mapToGlobal(QPoint());
    Qt::MouseButton button=type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton;
    Qt::MouseButtons buttons=type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton;
    QMouseEvent event(type,local,global,button,buttons,modifiers);QApplication::sendEvent(target,&event);
}
static void key(QWidget *target,int code,QString text={},Qt::KeyboardModifiers modifiers={}){
    QKeyEvent down(QEvent::KeyPress,code,modifiers,text);QApplication::sendEvent(target,&down);
    QKeyEvent up(QEvent::KeyRelease,code,modifiers,text);QApplication::sendEvent(target,&up);
}
static bool close(double a,double b){return std::abs(a-b)<1e-6;}
int main(int argc,char **argv){
    QApplication app(argc,argv);QWidget host;host.resize(500,140);
    ParameterControl control("Contrast",-10,10,.1,3,&host);control.setGeometry(20,20,150,25);
    QLineEdit outside(&host);outside.setGeometry(220,20,120,25);host.show();host.activateWindow();app.processEvents();
    auto editor=control.spinBox()->findChild<QLineEdit*>();
    check(control.label()->objectName()=="parameter_label"&&control.spinBox()->objectName()=="parameter_value","stable child names");
    int started=0,finished=0,changed=0;QObject::connect(&control,&ParameterControl::editStarted,[&]{++started;});QObject::connect(&control,&ParameterControl::editFinished,[&]{++finished;});QObject::connect(&control,&ParameterControl::valueChanged,[&](double){++changed;});
    auto reset=[&](double value=0){outside.setFocus();control.setValue(value);started=finished=changed=0;};
    auto drag=[&](QWidget *target,double dx,Qt::KeyboardModifiers modifiers=Qt::NoModifier){
        auto start=target->mapToGlobal(target->rect().center());mouse(target,QEvent::MouseButtonPress,start,modifiers);
        mouse(target,QEvent::MouseMove,start+QPointF(dx*.5,0),modifiers);mouse(target,QEvent::MouseMove,start+QPointF(dx,0),modifiers);mouse(target,QEvent::MouseButtonRelease,start+QPointF(dx,0),modifiers);
    };
    auto doubleClick=[&](QWidget *target){
        auto point=target->mapToGlobal(target->rect().center());
        mouse(target,QEvent::MouseButtonPress,point);mouse(target,QEvent::MouseButtonRelease,point);
        mouse(target,QEvent::MouseButtonDblClick,point);mouse(target,QEvent::MouseButtonRelease,point);
    };
    control.setDefaultValue(1);control.setCompactLayout();control.resize(350,25);app.processEvents();
    check(control.spinBox()->x()-(control.label()->x()+control.label()->width())<=4,"expanded row keeps label beside value");
    int history=0;double before=0;
    QObject::connect(&control,&ParameterControl::editStarted,[&]{before=control.value();});
    QObject::connect(&control,&ParameterControl::editFinished,[&]{if(!close(before,control.value()))++history;});
    for(QWidget *target:{static_cast<QWidget*>(control.label()),static_cast<QWidget*>(editor),static_cast<QWidget*>(control.spinBox())}){
        reset(2.5);history=0;doubleClick(target);
        check(close(control.value(),1)&&started==1&&finished==1&&changed==1&&history==1,"label or value double click resets in one history entry");
        reset(1);history=0;doubleClick(target);
        check(started==0&&finished==0&&changed==0&&history==0,"neutral double click does not add history");
    }
    reset(2.5);history=0;editor->setFocus();control.spinBox()->selectAll();key(editor,Qt::Key_7,"7");
    doubleClick(control.label());
    check(close(control.value(),1)&&started==1&&finished==1&&changed==1&&history==1,"reset discards pending input without transient commit or extra history");
    reset(1);history=0;editor->setFocus();control.spinBox()->selectAll();key(editor,Qt::Key_7,"7");doubleClick(editor);
    check(close(control.value(),1)&&changed==0&&history==0&&finished==1,"reset cancels pending text at neutral without history");
    ParameterControl geometry("Radius",.001,10000,.01,3,&host);geometry.setValue(2.75);doubleClick(geometry.label());
    check(close(geometry.value(),2.75),"unconfigured Window geometry has no inferred reset value");
    for(double neutral:{.18,50.,100.}){
        ParameterControl primary("Primary",0,150,.01,3,&host);primary.setDefaultValue(neutral);primary.setValue(12);
        doubleClick(primary.label());check(close(primary.value(),neutral),"reset uses explicitly configured UI units");
    }
    reset();drag(control.label(),20);check(close(control.value(),2),"whole label scrubs value");check(started==1&&finished==1&&changed>0,"label drag is one transaction");
    reset();drag(&control,20);check(close(control.value(),2),"background scrubs value");check(started==1&&finished==1,"background drag is one transaction");
    reset();editor->setFocus();drag(editor,-20);check(close(control.value(),-2),"focused number still scrubs");check(started==1&&finished==1,"focused value drag has no duplicate finish");
    reset();drag(control.label(),20,Qt::ShiftModifier);check(close(control.value(),.2),"Shift makes drag ten times finer");
    reset(9);drag(editor,100);check(close(control.value(),10),"drag clamps upper range");reset(-9);drag(editor,-100);check(close(control.value(),-10),"drag clamps lower range");
    reset(1.25);auto click=control.label()->mapToGlobal(control.label()->rect().center());mouse(control.label(),QEvent::MouseButtonPress,click);mouse(control.label(),QEvent::MouseMove,click+QPointF(2,0));mouse(control.label(),QEvent::MouseButtonRelease,click+QPointF(2,0));
    check(close(control.value(),1.25)&&started==0&&finished==0,"small click movement does not scrub or create transaction");check(editor->hasFocus()&&editor->selectedText()==editor->text(),"label click focuses and selects numeric text");
    key(editor,Qt::Key_3,"3");key(editor,Qt::Key_Period,".");key(editor,Qt::Key_5,"5");check(close(control.value(),1.25),"typing remains pending until commit");key(editor,Qt::Key_Return);
    check(close(control.value(),3.5)&&started==1&&finished==1,"typed number commits one transaction");key(editor,Qt::Key_Return);outside.setFocus();check(finished==1,"return and focus out do not duplicate transaction end");
    reset();auto global=control.label()->mapToGlobal(control.label()->rect().center());mouse(control.label(),QEvent::MouseButtonPress,global);control.move(control.pos()+QPoint(60,0));mouse(control.label(),QEvent::MouseMove,global+QPointF(10,0));mouse(control.label(),QEvent::MouseButtonRelease,global+QPointF(10,0));check(close(control.value(),1),"drag uses global position even when control moves");
    check(started==1&&finished==1,"moving control drag remains one transaction");
    std::cout<<(failures?"ParameterControl tests failed":"ParameterControl tests passed")<<'\n';return failures?1:0;
}
