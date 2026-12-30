#pragma once

#include "core/Camera.h"
#include "isapi/PtzControl.h"
#include "ui/GridView.h"

#include <QSet>
#include <QWidget>

class QLabel;
class QScrollArea;
class QSlider;
class QToolButton;

// Turns, zooms and focuses the selected camera while a button or key is held, and moves it to its presets.
// Hidden for cameras that
// cannot do that.
class PtzPanel : public QWidget
{
    Q_OBJECT

public:
    explicit PtzPanel(GridView::AccessLookup lookup, QWidget *parent = nullptr);
    ~PtzPanel() override; // makes sure that the camera stands still

    // Only to be called for a camera whose login is known to work.
    void setCamera(const std::optional<Camera> &camera);
    bool isFor(const Camera &camera) const { return m_camera && m_camera->isSameAs(camera); }
    // Forgets what is known about the device, for example because its login has changed.
    void refreshDevice(const Device &device);
    // Shift with the arrow keys turns, + and - zoom, with Ctrl they focus, and P lists
    // the presets while this widget has the focus.
    void takeKeysFrom(QWidget *widget);
    void setSpeed(int percent);

signals:
    void speedChanged(int percent);
    void used();
    void loginRejected(const Device &device);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    struct Known
    {
        Camera camera;
        PtzControl::Support support;
        bool loginRejected = false;
    };

    QToolButton *addButton(const QString &text, const QString &name, const PtzControl::Speed &direction);
    void probed(PtzControl::Error error);
    void showSupport(const PtzControl::Support &support);
    void showPresets(const QList<PtzControl::Preset> &presets);
    void listPresets();
    QList<PtzControl::Preset> visiblePresets() const;
    void callPreset(int id);
    void openPresetMenu(QWidget *over);
    void showProblem(PtzControl::Error error);
    void applyHeld();
    void stop();
    void dropControl();

    GridView::AccessLookup m_lookup;
    std::optional<Camera> m_camera;
    PtzControl *m_control = nullptr;
    QList<PtzControl *> m_stopping; // of cameras chosen before
    QList<Known> m_known;
    PtzControl::Support m_support;
    PtzControl::Speed m_held; // by the mouse
    QSet<int> m_keys;
    QWidget *m_arrows;
    QWidget *m_zoom;
    QWidget *m_focus;
    QSlider *m_speed;
    QLabel *m_presetTitle;
    QToolButton *m_allPresets; // also those that were probably never set
    QScrollArea *m_presetArea;
    QList<PtzControl::Preset> m_presets;
    QLabel *m_problem;
};
