#include "windowgizmo.h"
#include <algorithm>
#include <cmath>

namespace sl {
WindowGizmo windowGizmo(const Window &w,const Camera &camera,const QMatrix4x4 &projection,QSize size) {
    WindowGizmo g;
    auto vp=projection*camera.view(), transform=w.localToWorld();
    auto project=[&](QVector3D world,QPointF &screen){
        auto p=vp*QVector4D(world,1);
        if(p.w()<=.05f || !std::isfinite(p.w()))return false;
        screen={(p.x()/p.w()*.5f+.5f)*size.width(),(.5f-p.y()/p.w()*.5f)*size.height()};
        return std::isfinite(screen.x()) && std::isfinite(screen.y());
    };
    if(!project(w.center,g.center))return g;
    auto line=[&](QPainterPath &path,QVector3D a,QVector3D b){
        bool drawing=false;
        for(int i=0;i<=16;++i){QPointF p;if(!project(transform.map(a+(b-a)*(i/16.f)),p)){drawing=false;continue;}
            if(drawing)path.lineTo(p);else path.moveTo(p);drawing=true;}
    };
    auto ring=[&](QPainterPath &path,QVector3D center,QVector3D a,QVector3D b,float radius){
        bool drawing=false;
        for(int i=0;i<=128;++i){float t=i*2*3.14159265f/128;QPointF p;
            if(!project(transform.map(center+radius*(a*std::cos(t)+b*std::sin(t))),p)){drawing=false;continue;}
            if(drawing)path.lineTo(p);else path.moveTo(p);drawing=true;}
    };
    auto geometry=[&](QPainterPath &path,float radius){
        if(radius<=.0001f)return;
        if(w.shape==WindowShape::Box){
            for(int axis=0;axis<3;++axis)for(int a:{-1,1})for(int b:{-1,1}){
                QVector3D p;p[axis]=-radius;p[(axis+1)%3]=a*radius;p[(axis+2)%3]=b*radius;
                auto q=p;q[axis]=radius;line(path,p,q);
            }
        }else if(w.shape==WindowShape::Cylinder){
            for(int z:{-1,1})ring(path,{0,0,z*radius},{1,0,0},{0,1,0},radius);
            // Side tangents in the cylinder's local XY plane, plus faint axes
            // in the context path, show the cylindrical volume from any camera.
            auto eye=w.worldToLocal().map(camera.eye);float length=std::hypot(eye.x(),eye.y());
            if(length>radius){
                QVector3D direction(eye.x()/length,eye.y()/length,0),side(-direction.y(),direction.x(),0);
                float cosine=radius/length,sine=std::sqrt(std::max(0.f,1-cosine*cosine));
                for(int sign:{-1,1}){auto p=radius*(direction*cosine+side*(sign*sine));p.setZ(-radius);auto q=p;q.setZ(radius);line(path,p,q);}
            }
        }else{
            auto eye=w.worldToLocal().map(camera.eye);float squared=eye.lengthSquared();
            if(squared>radius*radius){
                auto normal=eye.normalized();auto a=QVector3D::crossProduct(normal,std::abs(normal.z())<.9f?QVector3D(0,0,1):QVector3D(0,1,0)).normalized();
                auto b=QVector3D::crossProduct(normal,a);
                ring(path,eye*(radius*radius/squared),a,b,radius*std::sqrt(1-radius*radius/squared));
            }else{
                ring(path,{},{1,0,0},{0,1,0},radius);ring(path,{},{1,0,0},{0,0,1},radius);ring(path,{},{0,1,0},{0,0,1},radius);
            }
        }
    };
    geometry(g.outline,1);geometry(g.inner,std::max(0.f,1-w.feather));geometry(g.outer,1+w.featherOut);
    if(w.shape==WindowShape::Ellipsoid){
        ring(g.context,{},{1,0,0},{0,1,0},1);ring(g.context,{},{1,0,0},{0,0,1},1);ring(g.context,{},{0,1,0},{0,0,1},1);
    }
    g.bounds=g.outline.boundingRect();
    if(g.outline.isEmpty() || g.bounds.width()<6 || g.bounds.height()<6)return g;
    g.valid=true;
    for(auto point:{g.bounds.topLeft(),g.bounds.topRight(),g.bounds.bottomLeft(),g.bounds.bottomRight()})
        g.handles.push_back({point,GizmoAction::Scale,-1,{}});
    // Positive local-axis handles change one half-extent at a time. X/Y/Z remain
    // meaningful when the camera or Window rotates; blue corners scale uniformly.
    for(int axis=0;axis<3;++axis){QVector3D local;local[axis]=1;QPointF p;
        if(project(transform.map(local),p) && (p-g.center).manhattanLength()>14)g.handles.push_back({p,GizmoAction::Axis,axis,{}});}
    g.handles.push_back({QPointF(g.bounds.center().x(),g.bounds.top()-25),GizmoAction::Rotate,-1,{}});
    for(auto direction:{QPointF(-1,0),QPointF(1,0),QPointF(0,-1),QPointF(0,1)}){
        auto p=g.bounds.center()+QPointF(direction.x()*(g.bounds.width()/2+15),direction.y()*(g.bounds.height()/2+15));
        g.handles.push_back({p,GizmoAction::Feather,-1,direction});
    }
    const auto outerBounds=g.outer.boundingRect();
    for(auto direction:{QPointF(-1,0),QPointF(1,0),QPointF(0,-1),QPointF(0,1)}){
        auto p=outerBounds.center()+QPointF(direction.x()*(outerBounds.width()/2+33),direction.y()*(outerBounds.height()/2+33));
        // Offset outer tabs tangentially so top tab cannot obscure Rotate.
        p+=QPointF(direction.y()!=0?26:0,direction.x()!=0?26:0);
        g.handles.push_back({p,GizmoAction::FeatherOuter,-1,direction});
    }
    // Translation axes are world aligned and remain a usable screen size when
    // the selection volume changes size/rotation. Hide view-parallel axes.
    const auto forward=(camera.target-camera.eye).normalized();
    const float depth=QVector3D::dotProduct(w.center-camera.eye,forward);
    const float unit=2*depth*std::tan(qDegreesToRadians(camera.fov*.5f))/std::max(1,size.height());
    for(int axis=0;axis<3;++axis){
        QVector3D direction;direction[axis]=1;
        const float perpendicular=std::sqrt(std::max(0.f,1-forward[axis]*forward[axis]));
        if(perpendicular<.08f)continue;
        float length=unit*65/perpendicular;QPointF p;
        bool usable=true;
        for(int i=0;i<3;++i){
            if(!project(w.center+direction*length,p)){usable=false;break;}
            const double pixels=std::hypot(p.x()-g.center.x(),p.y()-g.center.y());
            if(pixels<14){usable=false;break;}length*=65/pixels;
        }
        if(usable && project(w.center+direction*length,p))g.handles.push_back({p,GizmoAction::MoveAxis,axis,{}});
    }
    g.handles.push_back({g.center,GizmoAction::Move,-1,{}});
    return g;
}
}
