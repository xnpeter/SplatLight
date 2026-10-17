#pragma once
#include "model.h"
#include <QPainterPath>
#include <QRectF>
#include <QSize>
#include <vector>

namespace sl {
enum class GizmoAction { Move, Scale, Axis, Rotate, Feather, MoveAxis, FeatherOuter };
struct GizmoHandle {
    QPointF point;
    GizmoAction action;
    int axis=-1;
    QPointF direction;
};
struct WindowGizmo {
    QPainterPath outline, inner, outer, context;
    QRectF bounds;
    QPointF center;
    std::vector<GizmoHandle> handles;
    bool valid=false;
};
// All geometry is projected from the real 3D selection volume. The ellipsoid
// boundary uses the perspective silhouette, rather than a screen-space circle.
WindowGizmo windowGizmo(const Window &, const Camera &, const QMatrix4x4 &projection, QSize viewport);
}
