#pragma once
#include "model.h"
#include "project.h"
#include <QMainWindow>
#include <QTimer>
#include <QElapsedTimer>
#include <vector>
#include <atomic>
#include <array>
#include <optional>
class ParameterControl;class Viewport;class ColorWheel;class NodeGraph;class QLabel;class QDoubleSpinBox;class QCheckBox;
class QPushButton;class QAbstractButton;class QCloseEvent;class QStackedWidget;
class QProcess;
class QAction;class QComboBox;class QLineEdit;class QListWidget;
class ScopesWidget;class ClipTimeline;class TrackerGraph;class ViewerScrubber;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    void openAsset(QString path);
    void runSmokeTest(QString directory);
    void runSelectionSmokeTest(QString directory,bool automatic=false);
protected:
    void closeEvent(QCloseEvent *) override;
private:
    void buildUi();
    void buildSelectionUi();
    void refreshSelection();
    void loadFeatures(QString path,bool authored=true);
    void pickSelection(quint32 gaussian,int mode);
    void strokeSelection(const std::vector<quint32> &,int mode,const QJsonObject &stroke);
    void analyzeSelection();
    void cancelAnalysis();
    void applyPendingSelections();
    QString analysisCachePath() const;
    struct PendingSelection {std::vector<quint32> ids;int mode;QString nodeId;QJsonObject selection,stroke;};
    std::vector<PendingSelection> pendingSelections;
    quint64 analysisGeneration=0;
    QString analysisPath,analysisError,analysisProgress;
    bool analysisLoading=false;
    QPushButton *selectionAdd=nullptr,*selectionSubtract=nullptr,*selectionHighlight=nullptr;
    QProcess *analysisProcess=nullptr;
    QPushButton *analyzeButton=nullptr,*cancelAnalysisButton=nullptr;
    QLabel *selectionLabel=nullptr;
    int selectionMode=1;
    QComboBox *alphaOperation=nullptr,*alphaInputList=nullptr;
    QDoubleSpinBox *selectionThreshold=nullptr,*selectionSoftness=nullptr,*selectionScale=nullptr;
    QCheckBox *alphaInvert=nullptr,*maskOnly=nullptr;
    void refresh();
    void refreshWindow();
    void refreshEffects();
    void attachCst(int index);
    void addWindow(sl::WindowShape shape);
    void selectWindow(int index);
    void deleteWindow();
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
    void loadScene(QString path, std::optional<sl::Project> project = {}, QString projectFile = {});
    sl::Node &node(){return doc.nodes[doc.selected];}
    sl::Document doc,trackingDocument;
    Viewport *view;
    QDoubleSpinBox *screenLimit;
    NodeGraph *graph;
    ScopesWidget *scopes;
    ClipTimeline *clipTimeline;
    TrackerGraph *trackerGraph;
    QStackedWidget *paletteStack;
    QLabel *paletteTitle,*projectLabel,*trackerLabel;
    QWidget *windowToolbar,*windowList;
    std::array<QWidget*,sl::MaxWindows> windowRows{};
    std::array<QPushButton*,sl::MaxWindows> windowSelectButtons{};
    std::array<QAbstractButton*,sl::MaxWindows> windowRowEnabled{},windowRowInverted{};
    QCheckBox *autoKey;
    std::array<QCheckBox*,3> trackAxes{};
    QCheckBox *trackRotate,*trackZoom;
    QWidget *windowParams,*trackFrameTools;
    std::vector<QPushButton*> paletteButtons;
    std::array<QPushButton*,3> windowShapeButtons{};
    std::shared_ptr<std::atomic<bool>> trackCancel;
    bool tracking=false,scopeDirty=true;
    quint64 revision=0,trackingSession=0;
    QLabel *assetLabel,*statsLabel,*timeLabel,*nodeLabel,*statusLabel;
    ViewerScrubber *scrubber;
    QPushButton *playButton,*bypassButton,*saveButton;
    std::vector<QDoubleSpinBox*> primary,windowControls,masters,channels;
    std::vector<ColorWheel*> wheels;
    std::vector<ParameterControl*> primaryControls;
    bool parameterEditing=false;
    QCheckBox *nodeEnabled;
    QWidget *effectsPane,*cstSettings;
    QPushButton *effectsToggle,*cstReset,*cstRemove;
    QCheckBox *cstEnabled,*cstAdaptation;
    std::array<QComboBox*,4> cstCombos{};
    QLabel *cstStatus;
    QAbstractButton *mask,*guides;
    QTimer playback,historyTimer;
    QElapsedTimer playbackClock;
    float playStart=0;
    std::vector<QJsonObject> history;
    std::vector<QAction*> nodeActions;
    int historyIndex=0;
    bool updating=false,dirty=false,loading=false,exporting=false;
    QString projectPath,smokeDirectory;
};
