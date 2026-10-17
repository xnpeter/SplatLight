#include "../src/windowgizmo.h"
#include "../src/viewport.h"
#include <QApplication>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QQuaternion>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool value,const char *message){if(!value)throw std::runtime_error(message);}
void near(double a,double b,double tolerance,const char *message){if(std::abs(a-b)>tolerance)throw std::runtime_error(message);}
sl::Camera frontCamera(){sl::Camera c;c.eye={0,0,5};c.target={0,0,0};c.up={0,1,0};c.fov=60;return c;}
QMatrix4x4 projection(const sl::Camera &c,QSize size){QMatrix4x4 p;p.perspective(c.fov,float(size.width())/size.height(),.05f,10000.f);return p;}
void geometryTests(){
    const QSize size(800,600);auto camera=frontCamera();auto p=projection(camera,size);
    sl::Window w;w.enabled=true;w.radius={1,1,1};w.feather=.25f;
    const double focal=300/std::tan(3.141592653589793/6);
    auto g=sl::windowGizmo(w,camera,p,size);
    require(g.valid,"Front-facing sphere gizmo is invalid");
    near(g.center.x(),400,1e-4,"Sphere center X differs");near(g.center.y(),300,1e-4,"Sphere center Y differs");
    const double radius=focal/std::sqrt(25.-1.);
    near(g.bounds.left(),400-radius,.02,"Sphere silhouette left is not the perspective tangent");
    near(g.bounds.right(),400+radius,.02,"Sphere silhouette right is not the perspective tangent");
    near(g.bounds.top(),300-radius,.02,"Sphere silhouette top is not the perspective tangent");
    near(g.bounds.bottom(),300+radius,.02,"Sphere silhouette bottom is not the perspective tangent");
    const double inner=focal*.75/std::sqrt(25.-.75*.75);
    near(g.inner.boundingRect().width(),inner*2,.02,"Sphere inner feather is not projected from the inner 3D volume");
    require(g.bounds.contains(g.inner.boundingRect()),"Inner feather extends beyond outer sphere");
    w.featherOut=.4f;auto extended=sl::windowGizmo(w,camera,p,size);
    const double outerRadius=focal*1.4/std::sqrt(25.-1.4*1.4);
    near(extended.outer.boundingRect().width(),outerRadius*2,.03,"Outer feather is not projected from the expanded volume");
    require(extended.outer.boundingRect().contains(extended.bounds),"Outer feather does not enclose volume");
    w.featherOut=0;
    w.feather=0;auto noFeather=sl::windowGizmo(w,camera,p,size);
    near(noFeather.inner.boundingRect().width(),noFeather.bounds.width(),1e-4,"Zero feather boundaries differ");
    w.feather=1;require(sl::windowGizmo(w,camera,p,size).inner.isEmpty(),"Full feather must collapse inner boundary");
    w.feather=.25f;w.shape=sl::WindowShape::Box;w.radius={1,2,.5};g=sl::windowGizmo(w,camera,p,size);
    require(g.valid,"Box gizmo is invalid");
    near(g.bounds.width(),2*focal/4.5,.03,"Box X extent differs from projected front corners");
    near(g.bounds.height(),4*focal/4.5,.03,"Box Y extent differs from projected front corners");
    near(g.inner.boundingRect().width(),1.5*focal/(5.-.375),.03,"Box feather geometry differs");
    w.shape=sl::WindowShape::Cylinder;w.radius={1,1.4f,1.2f};g=sl::windowGizmo(w,camera,p,size);
    require(g.valid,"Cylinder gizmo is invalid");
    near(g.bounds.width(),2*focal/3.8,.03,"Cylinder X extent differs from projected near cap");
    near(g.bounds.height(),2.8*focal/3.8,.03,"Cylinder Y extent differs from projected near cap");
    require(g.bounds.contains(g.inner.boundingRect()),"Cylinder feather extends beyond outer volume");
    // Off-axis view must still expose all three shape-specific projected outlines.
    camera.eye={4,3,5};p=projection(camera,size);w.rotation={20,35,10};
    for(auto shape:{sl::WindowShape::Ellipsoid,sl::WindowShape::Box,sl::WindowShape::Cylinder}){
        w.shape=shape;g=sl::windowGizmo(w,camera,p,size);require(g.valid,"Rotated volume has no outline");
        require(g.bounds.width()>20 && g.bounds.height()>20,"Rotated volume outline is degenerate");
        for(auto &h:g.handles)require(std::isfinite(h.point.x()) && std::isfinite(h.point.y()),"Handle projection is not finite");
    }
    camera=frontCamera();p=projection(camera,size);w.center={0,0,6};g=sl::windowGizmo(w,camera,p,size);
    require(!g.valid && g.handles.empty(),"Behind-camera volume exposes editable handles");
    std::cout<<"PASS perspective sphere silhouette, box/cylinder projections, feather bounds, rotated/behind-camera volumes\n";
}
void mouseEvent(Viewport &view,QEvent::Type type,QPointF point,Qt::MouseButton button,Qt::MouseButtons buttons,Qt::KeyboardModifiers modifiers=Qt::NoModifier){
    QMouseEvent event(type,point,point,button,buttons,modifiers);QApplication::sendEvent(&view,&event);
}
void drag(Viewport &view,QPointF start,QPointF finish,Qt::KeyboardModifiers modifiers=Qt::NoModifier){
    mouseEvent(view,QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton,modifiers);
    mouseEvent(view,QEvent::MouseMove,finish,Qt::NoButton,Qt::LeftButton,modifiers);
    mouseEvent(view,QEvent::MouseButtonRelease,finish,Qt::LeftButton,Qt::NoButton,modifiers);
}
sl::GizmoHandle handle(const sl::WindowGizmo &g,sl::GizmoAction action,int axis=-1){
    for(auto h:g.handles)if(h.action==action && (axis<0 || h.axis==axis))return h;
    throw std::runtime_error("Expected gizmo handle is missing");
}
QPointF normalized(QPointF p){double len=std::hypot(p.x(),p.y());require(len>1e-6,"Degenerate drag direction");return p/len;}
void interactionTests(){
    sl::Document doc;doc.guides=true;doc.selected=0;
    Viewport view;view.resize(1000,800);view.document=&doc;view.camera.eye={4,3,5};view.camera.target={0,0,0};view.camera.up={0,1,0};view.camera.fov=60;
    const auto camera=view.camera;
    sl::Window original;original.enabled=true;original.radius={1.1f,.8f,.6f};original.feather=.35f;
    int changes=0,starts=0,finishes=0;bool expectedTransform=true;std::string boundaryOrder;
    view.windowEditStarted=[&]{++starts;boundaryOrder+='S';};
    view.windowChanged=[&]{
        require(view.windowEditInProgress(),"windowChanged is outside the drag boundary");
        require(view.windowTransformEdit()==expectedTransform,"windowChanged reports the wrong transform/feather edit kind");
        ++changes;boundaryOrder+='C';
    };
    view.windowEditFinished=[&]{
        require(!view.windowEditInProgress(),"Finished callback leaves drag active");
        require(view.windowTransformEdit(),"Feather edit state leaked beyond the gesture");
        ++finishes;boundaryOrder+='F';
    };
    auto reset=[&]{view.document=&doc;view.windowEditingEnabled=true;doc.selected=0;doc.guides=true;view.camera=camera;doc.nodes[0].window=original;doc.nodes[0].windowKeys.clear();doc.nodes[0].extraWindows.clear();doc.nodes[0].selectedWindow=0;
        changes=starts=finishes=0;expectedTransform=true;boundaryOrder.clear();};
    auto geometry=[&]{return sl::windowGizmo(doc.nodes[0].window,view.camera,view.projection(),view.size());};
    auto cameraUnchanged=[&]{require(view.camera.eye==camera.eye && view.camera.target==camera.target && view.camera.up==camera.up,"Gizmo drag unexpectedly changed the camera");require(changes>0,"Gizmo drag did not notify windowChanged");
        require(starts==1 && finishes==1 && boundaryOrder=="SCF","Drag must deliver one ordered start/change/finish boundary");
        require(!view.windowEditInProgress(),"Released gesture is still active");};
    reset();auto g=geometry();auto h=handle(g,sl::GizmoAction::Scale);
    drag(view,h.point,h.point+normalized(h.point-g.center)*40);cameraUnchanged();
    auto radius=doc.nodes[0].window.radius;
    require(radius.x()>original.radius.x(),"Outward corner drag did not enlarge the Window");
    near(radius.x()/original.radius.x(),radius.y()/original.radius.y(),1e-4,"Corner scale distorted X/Y proportions");
    near(radius.x()/original.radius.x(),radius.z()/original.radius.z(),1e-4,"Corner scale distorted X/Z proportions");
    for(int axis=0;axis<3;++axis){
        reset();g=geometry();h=handle(g,sl::GizmoAction::Axis,axis);
        drag(view,h.point,h.point+normalized(h.point-g.center)*30);cameraUnchanged();
        radius=doc.nodes[0].window.radius;require(radius[axis]>original.radius[axis],"Positive axis outward drag did not enlarge its radius");
        for(int other=0;other<3;++other)if(other!=axis)near(radius[other],original.radius[other],1e-5,"Axis drag modified another radius");
    }
    for(int axis=0;axis<3;++axis){
        reset();doc.nodes[0].window.rotation={23,34,-18};g=geometry();h=handle(g,sl::GizmoAction::MoveAxis,axis);
        const auto size=doc.nodes[0].window.radius,rotation=doc.nodes[0].window.rotation;
        drag(view,h.point,h.point+normalized(h.point-g.center)*22);cameraUnchanged();
        const auto center=doc.nodes[0].window.center;
        require(center[axis]>original.center[axis]+.01f,"World-axis outward drag did not move its world component");
        for(int other=0;other<3;++other)if(other!=axis)near(center[other],original.center[other],1e-5,"World-axis drag leaked into another world component");
        require(doc.nodes[0].window.radius==size && doc.nodes[0].window.rotation==rotation,"World-axis translation resized or rotated Window");
    }
    reset();g=geometry();h=handle(g,sl::GizmoAction::Rotate);
    drag(view,h.point,h.point+QPointF(40,0));cameraUnchanged();
    auto q=QQuaternion::fromEulerAngles(doc.nodes[0].window.rotation);
    QVector3D axis;float angle=0;q.getAxisAndAngle(&axis,&angle);
    require(std::abs(angle)>1,"Rotate handle did not rotate the Window");
    near(std::abs(QVector3D::dotProduct(axis.normalized(),(camera.target-camera.eye).normalized())),1,.002,"Rotate handle did not rotate about the viewing direction");
    for(int index=0;index<4;++index){
        reset();g=geometry();std::vector<sl::GizmoHandle> feathers;for(auto a:g.handles)if(a.action==sl::GizmoAction::Feather)feathers.push_back(a);
        require(feathers.size()==4,"Expected four feather handles");h=feathers[index];expectedTransform=false;
        drag(view,h.point,h.point+h.direction*15);cameraUnchanged();
        require(doc.nodes[0].window.feather<original.feather,"Outward feather drag must decrease feather");
        require(doc.nodes[0].window.radius==original.radius,"Feather drag changed the volume radius");
    }
    for(int index=0;index<4;++index){
        reset();g=geometry();std::vector<sl::GizmoHandle> tabs;for(auto a:g.handles)if(a.action==sl::GizmoAction::FeatherOuter)tabs.push_back(a);
        require(tabs.size()==4,"Expected four outside-feather handles");h=tabs[index];expectedTransform=false;
        drag(view,h.point,h.point+h.direction*15);cameraUnchanged();
        require(doc.nodes[0].window.featherOut>0,"Outward outside-feather drag must increase featherOut");
        require(doc.nodes[0].window.feather==original.feather && doc.nodes[0].window.radius==original.radius,"Outside-feather drag changed inner feather or radius");
    }
    reset();g=geometry();h=handle(g,sl::GizmoAction::Move);const QPointF delta(24,-12);
    drag(view,h.point,h.point+delta);cameraUnchanged();
    auto moved=doc.nodes[0].window.center-original.center;
    require(moved.length()>.01f,"Center drag did not move the Window");
    near(QVector3D::dotProduct(moved,(camera.target-camera.eye).normalized()),0,1e-5,"Center drag moved out of the camera plane");
    auto projected=view.project(doc.nodes[0].window.center);
    near(projected.x(),g.center.x()+delta.x(),1.5,"Center drag X does not track mouse");
    near(projected.y(),g.center.y()+delta.y(),1.5,"Center drag Y does not track mouse");
    // Shift constrains the center handle to depth, ignoring horizontal motion.
    reset();g=geometry();h=handle(g,sl::GizmoAction::Move);
    drag(view,h.point,h.point+QPointF(30,-24),Qt::ShiftModifier);cameraUnchanged();
    moved=doc.nodes[0].window.center-original.center;
    auto forward=(camera.target-camera.eye).normalized();float depth=QVector3D::dotProduct(moved,forward);
    require(std::abs(depth)>.01f,"Shift+center drag did not change depth");
    near((moved-forward*depth).length(),0,1e-5,"Shift+center depth drag also moved in the viewing plane");
    // Hidden guides give the viewport back to camera navigation. Alt remains an
    // explicit Window-move gesture even when no handle is visible.
    reset();g=geometry();doc.guides=false;
    drag(view,g.center,g.center+QPointF(20,8));
    require(view.camera.eye!=camera.eye,"Hidden guides still intercept camera navigation");
    require(doc.nodes[0].window.center==original.center && doc.nodes[0].window.radius==original.radius,"Hidden-guide camera drag modified Window");
    require(changes==0 && starts==0 && finishes==0,"Camera gesture emitted Window edit boundaries");
    reset();doc.guides=false;
    drag(view,{40,40},{62,29},Qt::AltModifier);cameraUnchanged();
    require((doc.nodes[0].window.center-original.center).length()>.01f,"Alt drag with hidden guides did not move Window");
    // Invalid node selections must not dereference the document, including hover,
    // Alt gestures, and invalidation between a valid press and its release.
    for(int selection:{-1,int(doc.nodes.size()),int(doc.nodes.size())+9}){
        reset();doc.selected=selection;
        mouseEvent(view,QEvent::MouseMove,{500,400},Qt::NoButton,Qt::NoButton);
        drag(view,{500,400},{521,409},Qt::AltModifier);
        require(changes==0 && starts==0 && finishes==0,"Invalid selection started a Window edit");
        require(doc.nodes[0].window.center==original.center,"Invalid selection altered Window");
    }
    reset();g=geometry();
    mouseEvent(view,QEvent::MouseButtonPress,g.center,Qt::LeftButton,Qt::LeftButton);
    doc.selected=-1;
    mouseEvent(view,QEvent::MouseMove,g.center+QPointF(18,10),Qt::NoButton,Qt::LeftButton);
    mouseEvent(view,QEvent::MouseButtonRelease,g.center+QPointF(18,10),Qt::LeftButton,Qt::NoButton);
    require(starts==1 && finishes==1 && changes==0 && boundaryOrder=="SF","Selection invalidation did not close the edit boundary safely");
    require(view.camera.eye==camera.eye && doc.nodes[0].window.center==original.center,"Invalidated active edit mutated camera/Window");
    reset();doc.nodes[0].extraWindows.push_back({original,{}});doc.nodes[0].selectedWindow=1;
    doc.nodes[0].activeWindow().center={.35f,.15f,.1f};const auto extraOriginal=doc.nodes[0].activeWindow();
    g=sl::windowGizmo(doc.nodes[0].windowAt(doc.time),view.camera,view.projection(),view.size());h=handle(g,sl::GizmoAction::MoveAxis,0);
    drag(view,h.point,h.point+normalized(h.point-g.center)*18);cameraUnchanged();
    require(doc.nodes[0].window.center==original.center,"Editing extra Window changed the primary slot");
    require(doc.nodes[0].activeWindow().center.x()!=extraOriginal.center.x(),"Selected extra Window was not edited");
    reset();doc.nodes[0].extraWindows.push_back({original,{}});doc.nodes[0].selectedWindow=1;
    g=sl::windowGizmo(doc.nodes[0].windowAt(doc.time),view.camera,view.projection(),view.size());
    mouseEvent(view,QEvent::MouseButtonPress,g.center,Qt::LeftButton,Qt::LeftButton);
    doc.nodes[0].selectedWindow=0;
    mouseEvent(view,QEvent::MouseMove,g.center+QPointF(18,10),Qt::NoButton,Qt::LeftButton);
    mouseEvent(view,QEvent::MouseButtonRelease,g.center+QPointF(18,10),Qt::LeftButton,Qt::NoButton);
    require(starts==1 && finishes==1 && changes==0 && boundaryOrder=="SF","Changing selected Window mid-drag failed to isolate the gesture");
    require(doc.nodes[0].window.center==original.center && doc.nodes[0].extraWindows[0].window.center==original.center,"Changing selected Window mutated a slot");
    reset();g=geometry();view.windowEditingEnabled=false;
    drag(view,g.center,g.center+QPointF(20,8));
    require(view.camera.eye!=camera.eye && doc.nodes[0].window.center==original.center,"Tracking lock did not retain camera navigation while protecting Window");
    require(starts==0 && changes==0 && finishes==0,"Tracking-locked Window emitted edit callbacks");
    QWheelEvent wheel(g.center,g.center,{},QPoint(0,120),Qt::NoButton,Qt::AltModifier,Qt::NoScrollPhase,false);
    QApplication::sendEvent(&view,&wheel);
    require(doc.nodes[0].window.radius==original.radius,"Alt wheel mutated a tracking-locked Window");
    reset();g=geometry();sl::Document transient=doc;
    mouseEvent(view,QEvent::MouseButtonPress,g.center,Qt::LeftButton,Qt::LeftButton);
    view.document=&transient;
    mouseEvent(view,QEvent::MouseMove,g.center+QPointF(18,10),Qt::NoButton,Qt::LeftButton);
    mouseEvent(view,QEvent::MouseButtonRelease,g.center+QPointF(18,10),Qt::LeftButton,Qt::NoButton);
    require(starts==1 && finishes==1 && changes==0,"Document replacement did not guard the active gesture");
    require(transient.nodes[0].window.center==original.center && doc.nodes[0].window.center==original.center,"Document replacement let a stale gesture edit a Window");
    reset();doc.nodes.clear();doc.selected=0;
    drag(view,{500,400},{521,409},Qt::AltModifier);
    require(changes==0 && starts==0 && finishes==0,"Empty document started a Window edit");
    std::cout<<"PASS native mouse: uniform/axis scale, view-axis rotation, feather, plane/depth move, hidden-guide/Alt navigation; camera preserved\n";
    std::cout<<"PASS world XYZ translation, independent inner/outer feathers, selected-slot isolation, tracking/document guards, edit boundaries\n";
}
}
int main(int argc,char **argv){QApplication app(argc,argv);try{geometryTests();interactionTests();return 0;}catch(const std::exception &e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
