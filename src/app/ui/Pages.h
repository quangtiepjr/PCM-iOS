// UI Module: the main areas of easyMirror (seven work pages + About & Credits).
#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QListWidget>
#include <QPair>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QToolButton>
#include <QWidget>

#include "core/KeyMap.h"
#include "perf/PerfMonitor.h"

namespace pcm {

class AppController;
class VideoWidget;

namespace ui {

class MetricTile;
class KeyCaptureButton;
class AutoApply;

class DashboardPage : public QWidget {
    Q_OBJECT
public:
    explicit DashboardPage(AppController* c, QWidget* parent = nullptr);
signals:
    void navigate(int page);

private:
    void refreshDevice();
    void refreshApple();
    AppController* c_;
    QLabel *devName_, *devDetail_, *streamState_, *backendState_, *appleState_;
    QPushButton* mirrorBtn_;
};

class DevicesPage : public QWidget {
    Q_OBJECT
public:
    explicit DevicesPage(AppController* c, QWidget* parent = nullptr);

private:
    void rebuild();
    void showDetails();
    AppController* c_;
    QTableWidget* table_;
    QLabel* details_;
    QPushButton *pairBtn_, *activeBtn_, *refreshBtn_;
    bool revealUdid_ = false;
};

class MirrorPage : public QWidget {
    Q_OBJECT
public:
    explicit MirrorPage(AppController* c, QWidget* parent = nullptr);
    VideoWidget* video() const { return video_; }
    QWidget* controlStrip() const { return strip_; }
    void refreshProfiles();
    void focusVideo();
    void retheme();  // icons are drawn in the theme's text colour

signals:
    void fullscreenRequested();
    void sendTextRequested();

protected:
    void showEvent(QShowEvent* e) override;

private:
    AppController* c_;
    VideoWidget* video_;
    QWidget* strip_;
    QToolButton *startBtn_, *gamingBtn_, *lockBtn_, *mapBtn_, *hintsBtn_;
    QList<QPair<QToolButton*, int>> icons_;  // button, Glyph (toggles get on/off icons)
    QComboBox* profiles_;
    QLabel* overlay_;
    QLabel* hint_;
};

class InputPage : public QWidget {
    Q_OBJECT
public:
    explicit InputPage(AppController* c, QWidget* parent = nullptr);

private:
    void load();
    void apply();
    void refreshPorts();
    AppController* c_;
    QRadioButton *rNone_, *rBridge_, *rWinBle_, *rWda_;
    QComboBox *port_, *bridgeMode_, *rightClick_;
    QSpinBox *wdaPort_, *maxStep_, *rehome_;
    QDoubleSpinBox *cpp_, *lookSens_, *lookSensY_;
    QCheckBox *ctrlCmd_, *hover_;
    QLabel* status_;
    AutoApply* auto_ = nullptr;
};

class MapCanvas;

class KeyMappingPage : public QWidget {
    Q_OBJECT
public:
    explicit KeyMappingPage(AppController* c, QWidget* parent = nullptr);
    void refreshList();
    // BlueStacks .cfg, LDPlayer .kmp, QtScrcpy or easyMirror .json; empty = ask for a file.
    void importProfile(QString path = {});

protected:
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dropEvent(QDropEvent* e) override;

private:
    double targetAspect() const;
    void loadProfile(const QString& name);
    void saveProfile();
    void scheduleSave();
    void addMapping(mapping::MappingType t, control::NormPoint p);
    void selectMapping(int index);
    void syncEditorFromMapping();
    void syncMappingFromEditor();
    void updateFieldVisibility(mapping::MappingType t);
    QString stepsText(const mapping::Mapping& m) const;
    void parseSteps(const QString& text, mapping::Mapping& m) const;
    AppController* c_;
    QListWidget* list_;
    MapCanvas* canvas_;
    mapping::Profile profile_;
    int selected_ = -1;
    bool loading_ = false;
    QFormLayout* form_;
    QComboBox* type_;
    QLineEdit* label_;
    KeyCaptureButton *key_, *key2_, *up_, *down_, *left_, *right_, *lockKey_;
    QDoubleSpinBox *radius_, *sens_, *sensY_;
    QCheckBox *invertY_, *hold_, *exitShooting_;
    QComboBox* mode_;
    QSpinBox *duration_, *interval_;
    QLineEdit* steps_;
    QPushButton *pickEnd_, *pickOrigin_, *recordMacro_;
    QLineEdit* appHint_;
    QCheckBox* landscape_;
    QCheckBox* showHints_;
    QSlider* hintOpacity_;
    QLabel* hint_;
    QLabel* saved_ = nullptr;
    QTimer* saveTimer_ = nullptr;
};

class AboutPage : public QWidget {
    Q_OBJECT
public:
    explicit AboutPage(QWidget* parent = nullptr);
};

// Every easyMirror shortcut by purpose, plus the keys of the active game profile.
class ShortcutsPage : public QWidget {
    Q_OBJECT
public:
    explicit ShortcutsPage(AppController* c, QWidget* parent = nullptr);

protected:
    void showEvent(QShowEvent* e) override;

private:
    void refreshProfileKeys();
    AppController* c_;
    QVBoxLayout* profileBody_ = nullptr;
    QWidget* profileKeys_ = nullptr;
};

class PerformancePage : public QWidget {
    Q_OBJECT
public:
    explicit PerformancePage(AppController* c, QWidget* parent = nullptr);

private:
    void update(const PerfSnapshot& s);
    AppController* c_;
    MetricTile *fps_, *bitrate_, *glass_, *decode_, *render_, *rtt_, *input_, *cpu_, *ram_;
    QLabel *pipeline_, *counters_, *latencyResult_;
    QPushButton* latencyBtn_;
};

class SettingsPage : public QWidget {
    Q_OBJECT
public:
    explicit SettingsPage(AppController* c, QWidget* parent = nullptr);
signals:
    void themeChanged();

private:
    void load();
    void apply();
    AppController* c_;
    QComboBox *codec_, *fps_, *res_, *theme_;
    QSlider* bitrate_;
    QLabel* bitrateLabel_;
    QSpinBox *keyInterval_, *devicePort_;
    QCheckBox *lowLatency_, *hwDecode_, *autoQuality_, *autoStart_, *tray_, *notify_, *verbose_;
    QLineEdit* debugTcp_;
    QPlainTextEdit* log_;
    AutoApply* auto_ = nullptr;
};

}  // namespace ui
}  // namespace pcm
