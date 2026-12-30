#pragma once

#include "storage/SceneStore.h"
#include "storage/Settings.h"
#include "system/KeepAwake.h"
#include "ui/CursorHider.h"

#include <QMainWindow>
#include <QTimer>

#include <functional>

class DevicePanel;
class ExportList;
class GridView;
class LiveView;
class LoadPanel;
class PlaybackView;
class PtzPanel;
class SceneBar;
class SettingsDialog;
class QActionGroup;
class QLabel;
class QSplitter;
class QToolBar;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // The program ends with this code if it has to be started again.
    static constexpr int restartCode = 1000;

    // Shows the window, in full screen if the user prefers that.
    void start();

protected:
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    bool nativeEvent(const QByteArray &type, void *message, qintptr *result) override;

private:
    void createActions();
    void createToolBar();
    void connectParts();
    void showTileMenu(const QPoint &globalPosition);
    void toggleEnlarged();
    void leaveFullScreen();
    void setFullScreen(bool on);
    void maximizeFromFullScreen();
    void selectionChanged();
    void updateState();
    void showNotice(const QString &text);
    void setPlayback(bool on);
    bool isPlayback() const;
    void updateSound();
    void takeScreenshots(bool all);
    void updatePtz();
    LiveView *activeView() const;
    QWidget *activeArea() const;
    void updateLayoutActions();
    void updateActions();
    void updateDevicesVisible();

    // Scenes
    void showScene(int index, bool byUser);
    void stepScene(int direction, bool byUser);
    void addScene(const GridContent &content);
    void renameScene(int index);
    void removeScene(int index);
    void moveScene(int from, int to);
    QList<GridContent> otherScenes() const;
    void updateSceneBar();
    void saveScenes();
    void updateOtherScenes(const std::function<bool(GridContent &)> &change);
    void setCycling(bool on);
    void setCycleInterval(int seconds);
    void restartCountdown();
    void cycleTick();

    void editSettings();
    void chooseBackup(SettingsDialog *settings);
    void askToRestore(const QString &file, SettingsDialog *settings);
    void askToLock(SettingsDialog *settings);
    void askToUnlock();
    void updateLock();
    void applySettings(const Settings &settings);
    void saveSettings();
    void showAgain();
    void updateAwake();
    bool isVideoVisible() const;

    SceneStore m_store;
    SceneList m_scenes;
    Settings m_settings;
    QTimer m_cycleTimer{this}; // ticks once per second
    int m_secondsLeft = 0;
    bool m_controlsNeeded = false; // while locked: there is something to show beside the pictures
    CursorHider m_cursorHider;
    KeepAwake m_keepAwake;
    QTimer m_awakeTimer{this};

    DevicePanel *m_devices;
    GridView *m_grid;
    PlaybackView *m_playback;
    ExportList *m_exports;
    PtzPanel *m_ptz;
    LoadPanel *m_load;
    SceneBar *m_sceneBar = nullptr;
    QToolBar *m_bar;
    QSplitter *m_splitter;
    QLabel *m_stateDot;
    QLabel *m_title;
    QActionGroup *m_layouts = nullptr;
    QAction *m_showDevices = nullptr;
    QAction *m_showLive = nullptr;
    QAction *m_showPlayback = nullptr;
    QAction *m_showRecordings = nullptr;
    QAction *m_clear = nullptr;
    QAction *m_reconnect = nullptr;
    QAction *m_sound = nullptr;
    QAction *m_screenshot = nullptr;
    QAction *m_screenshotOfAll = nullptr;
    QAction *m_openScreenshots = nullptr;
    QAction *m_search = nullptr;
    QAction *m_add = nullptr;
    QAction *m_previous = nullptr;
    QAction *m_next = nullptr;
    QAction *m_subStream = nullptr;
    QAction *m_fullScreen = nullptr;
    QAction *m_cycle = nullptr;
    QAction *m_previousScene = nullptr;
    QAction *m_nextScene = nullptr;
    QAction *m_editSettings = nullptr;
    bool m_wasMaximized = false;
    bool m_skipNormalSize = false;
    QByteArray m_placeBefore; // full screen; see Settings::window
    QRect m_normalPlace; // of the maximized window, as Windows counts it
    bool m_fullScreenByEnlarging = false;
};
