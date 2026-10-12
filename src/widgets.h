#pragma once
#include "model.h"
#include <QWidget>
#include <QImage>
#include <QHash>
#include <QDoubleSpinBox>
#include <array>

// Resolve-style value field: drag horizontally to change, click without dragging to type.
class LadderSpinBox : public QDoubleSpinBox {
    Q_OBJECT
public:
    explicit LadderSpinBox(QWidget *parent=nullptr);
protected:
    bool eventFilter(QObject *object,QEvent *event) override;
private:
    QPointF pressPosition;
    double pressValue=0;
    bool pressed=false, scrubbing=false;
};

class ColorWheel : public QWidget {
    Q_OBJECT
public:
    explicit ColorWheel(QString title,float sensitivity,QWidget *parent=nullptr);
    void setValue(const sl::Wheel &w);
signals:
    void valueChanged(float x,float y);
    void masterDragged(float delta);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
private:
    QRectF discRect() const;
    QRectF rollerRect() const;
    void move(QPointF,Qt::KeyboardModifiers);
    QString title;
    float sensitivity;
    sl::Wheel value;
    QImage disc;
    QPointF last;
    bool rolling=false, dragging=false;
};

class NodeGraph : public QWidget {
    Q_OBJECT
public:
    explicit NodeGraph(QWidget *parent=nullptr);
    sl::Document *document=nullptr;
    void setThumbnail(const QImage &image);
    void resetLayout();
signals:
    void selected(int index);
    void rename(int index);
    void contextRequested(QPoint globalPosition);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
private:
    float scale() const;
    QPointF scenePoint(QPointF point) const;
    QRectF card(int i) const;
    int hit(QPointF p) const;
    QImage thumbnail;
    QHash<int,QPointF> positions;
    int dragging=-1;
    QPointF dragOffset, pan, panLast;
    float zoom=1;
    bool panning=false;
};

class ScopesWidget : public QWidget {
    Q_OBJECT
public:
    explicit ScopesWidget(QWidget *parent=nullptr);
    void setImage(const QImage &image);
    void setMode(int mode=0);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    void rebuild();
    QImage source, trace;
    int mode=0;
};

class ClipTimeline : public QWidget {
    Q_OBJECT
public:
    explicit ClipTimeline(QWidget *parent=nullptr);
    float duration=10, time=0, fps=30;
signals:
    void seek(float time);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
private:
    void seekAt(float x);
};

class ViewerScrubber : public QWidget {
    Q_OBJECT
public:
    explicit ViewerScrubber(QWidget *parent=nullptr);
    float duration=10, time=0;
signals:
    void seek(float time);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
private:
    QRectF track() const;
    void seekAt(float x);
};

class TrackerGraph : public QWidget {
    Q_OBJECT
public:
    explicit TrackerGraph(QWidget *parent=nullptr);
    sl::Document *document=nullptr;
    float duration=10, fps=30;
    std::array<bool,3> visible{true,true,true};
signals:
    void seek(float time);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
private:
    void seekAt(float x);
};
