#pragma once
#include "model.h"
#include <QMainWindow>
#include <QTimer>
#include <QElapsedTimer>
#include <vector>
#include <atomic>
#include <array>
class Viewport;class ColorWheel;class NodeGraph;class QLabel;class QDoubleSpinBox;class QCheckBox;
class QPushButton;class QAbstractButton;class QCloseEvent;class QStackedWidget;
class QAction;
class ScopesWidget;class ClipTimeline;class TrackerGraph;class ViewerScrubber;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    void openAsset(QString path);
    void runSmokeTest(QString directory);
protected:
    void closeEvent(QCloseEvent *) override;
private:
    void buildUi();
    void refresh();
    void refreshWindow();
    void setPalette(int index);
    void recordWindowEdit();
    void startTracking(int direction,bool singleFrame=false,bool bothWays=false);
    void edited();
    void flushHistory();
    void undo(int direction);
    void selectNode(int index);
    void addNode(int placement=0);
    void deleteNode();
    void moveNode(int direction);
    void renameNode();
    void duplicateNode();
    void copyNode();
    void pasteNode(bool colorsOnly=false);
    void resetGrade(bool all=false);
    void toggleNode();
    void toggleAllNodes();
    void buildNodeActions();
    void refreshNodeActions();
    bool confirmDiscard();
    bool saveProject(bool choose=false);
    void loadProject(QString path);
    void bakePly();
    void setTime(float t);
    void setPlaying(bool playing);
    void updateTitle();
    void applyScene(std::shared_ptr<sl::Scene> scene);
    sl::Node &node(){return doc.nodes[doc.selected];}
    sl::Document doc;
    Viewport *view;
    NodeGraph *graph;
    ScopesWidget *scopes;
    ClipTimeline *clipTimeline;
    TrackerGraph *trackerGraph;
    QStackedWidget *paletteStack;
    QLabel *paletteTitle,*projectLabel,*trackerLabel;
    QCheckBox *autoKey;
    std::array<QCheckBox*,3> trackAxes{};
    QCheckBox *trackRotate,*trackZoom;
    QWidget *windowParams;
    std::vector<QPushButton*> paletteButtons;
    std::shared_ptr<std::atomic<bool>> trackCancel;
    bool tracking=false,scopeDirty=true;
    quint64 revision=0;
    QLabel *assetLabel,*statsLabel,*timeLabel,*nodeLabel,*statusLabel;
    ViewerScrubber *scrubber;
    QPushButton *playButton,*bypassButton,*saveButton;
    std::vector<QDoubleSpinBox*> primary,windowControls,masters,channels;
    std::vector<ColorWheel*> wheels;
    QCheckBox *nodeEnabled;
    QAbstractButton *windowEnabled,*windowInvert,*mask,*guides;
    QTimer playback,historyTimer;
    QElapsedTimer playbackClock;
    float playStart=0;
    std::vector<QJsonObject> history;
    std::vector<QAction*> nodeActions;
    int historyIndex=0;
    bool updating=false,dirty=false,loading=false;
    QString projectPath,smokeDirectory;
    QJsonObject pendingProject;
};
