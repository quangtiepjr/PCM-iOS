// UI Module: the main areas of PCM-iOS (seven work pages + About & Credits).
#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QWidget>

#include "core/KeyMap.h"
#include "perf/PerfMonitor.h"

namespace pcm {

class AppController;
class VideoWidget;

namespace ui {

class MetricTile;
class KeyCaptureButton;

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

signals:
    void fullscreenRequested();
    void sendTextRequested();

protected:
    void showEvent(QShowEvent* e) override;

private:
    AppController* c_;
    VideoWidget* video_;
    QWidget* strip_;
    QPushButton *startBtn_, *gamingBtn_, *lockBtn_, *mapBtn_, *hintsBtn_;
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
    QDoubleSpinBox *cpp_, *lookSens_;
    QCheckBox *ctrlCmd_, *hover_;
    QLabel* status_;
};

class MapCanvas;

class KeyMappingPage : public QWidget {
    Q_OBJECT
public:
    explicit KeyMappingPage(AppController* c, QWidget* parent = nullptr);
    void refreshList();

private:
    void loadProfile(const QString& name);
    void saveProfile();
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
    QDoubleSpinBox *radius_, *sens_;
    QSpinBox *duration_, *interval_;
    QLineEdit* steps_;
    QPushButton *pickEnd_, *pickOrigin_, *recordMacro_;
    QLineEdit* appHint_;
    QCheckBox* landscape_;
    QCheckBox* showHints_;
    QSlider* hintOpacity_;
    QLabel* hint_;
};

class AboutPage : public QWidget {
    Q_OBJECT
public:
    explicit AboutPage(QWidget* parent = nullptr);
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
};

}  // namespace ui
}  // namespace pcm
