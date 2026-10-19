#include <array>
#pragma once
#include "model.h"
#include <QWidget>
#include <QListWidget>
#include <QImage>
#include <QHash>
#include <QDoubleSpinBox>
#include <array>
class QToolButton;
class QLabel;
class QLineEdit;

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

// A label and number act as one scrub target. A click enters numeric editing.
class ParameterControl : public QWidget {
    Q_OBJECT
public:
    explicit ParameterControl(QString text,double minimum,double maximum,double step,
                              int decimals=2,QWidget *parent=nullptr);
    double value() const;
    void setValue(double value);
    // Reset is opt-in: Window geometry has no universal neutral value.
    void setDefaultValue(double value);
    void setCompactLayout();
    LadderSpinBox *spinBox() const {return number;}
    QLabel *label() const {return caption;}
signals:
    void valueChanged(double value);
    void editStarted();
    void editFinished();
protected:
    bool eventFilter(QObject *object,QEvent *event) override;
private:
    void beginEdit();
    void finishEdit();
    LadderSpinBox *number;
    QLabel *caption;
    QLineEdit *editor;
    QPointF pressGlobal;
    double pressValue=0;
    double defaultValue=0;
    bool hasDefaultValue=false;
    bool pressed=false,scrubbing=false,transaction=false;
};

class ColorWheel : public QWidget {
    Q_OBJECT
public:
    explicit ColorWheel(QString title,float sensitivity,QWidget *parent=nullptr);
    void setValue(const sl::Wheel &w);
signals:
    void valueChanged(float x,float y);
    void masterDragged(float delta);
    void resetRequested();
protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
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
    QToolButton *resetButton;
    QPointF last;
    bool rolling=false, dragging=false;
};

class EffectLibrary : public QListWidget {
public:
    explicit EffectLibrary(QWidget *parent=nullptr);
protected:
    void startDrag(Qt::DropActions actions) override;
};

class NodeGraph : public QWidget {
    Q_OBJECT
public:
    explicit NodeGraph(QWidget *parent=nullptr);
    sl::Document *document=nullptr;
    void setThumbnail(const QImage &image);
    void resetLayout();
    QPoint nodeCenter(int index) const;
    QPointF alphaPort(int index,bool output) const;
signals:
    void selected(int index);
    void effectDropped(int index);
    void alphaConnected(int source,int target);
    void alphaDisconnected(int target);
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
    void dragEnterEvent(QDragEnterEvent *) override;
    void dragMoveEvent(QDragMoveEvent *) override;
    void dropEvent(QDropEvent *) override;
    float scale() const;
    QPointF scenePoint(QPointF point) const;
    QRectF card(int i) const;
    int hit(QPointF p) const;
    QImage thumbnail;
    QHash<int,QPointF> positions;
    int dragging=-1,alphaDragging=-1;
    QPointF alphaEnd;
    QPointF dragOffset, pan, panLast;
    float zoom=1;
    bool panning=false;
};

struct ScopeFrame;
class ScopesWidget : public QWidget {
    Q_OBJECT
public:
    explicit ScopesWidget(QWidget *parent=nullptr);
    void setFrame(const ScopeFrame &frame);
    void setImage(const QImage &image); // Legacy callers do not feed scopes.
    void setMode(int mode=0);
    void setLayoutCount(int count);
    void setCellMode(int cell,int type);
    int cellMode(int cell) const;
    QSize requestedPlotSize() const;
signals:
    void modeChanged(int type);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
private:
    std::array<QImage,5> plots;
    QSize sourceSize;
    int mode=0,layoutCount=1;
    std::array<int,4> cellModes{0,1,2,3};
    quint32 negative=0,overrange=0,nonfinite=0;
    double latencyMs=0;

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
    bool tracking=false;
    float progressStart=0,progressTime=0,progressMin=0,progressMax=0;
    int completedFrames=0,totalFrames=0;
signals:
    void seek(float time);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
private:
    void seekAt(float x);
};
