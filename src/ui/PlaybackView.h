#pragma once

#include "isapi/RecordingSearch.h"
#include "ui/GridView.h"
#include "ui/RecordingPlayer.h"

#include <QPointer>
#include <QTimer>
#include <QWidget>

class LiveView;
class QComboBox;
class QDateEdit;
class QLabel;
class QPushButton;
class Timeline;

// The playback mode: picture, day with its recordings and controls.
class PlaybackView : public QWidget
{
    Q_OBJECT

public:
    explicit PlaybackView(GridView::AccessLookup lookup, QWidget *parent = nullptr);

    // Looks for the recordings of the chosen day and plays them, at the same time of day as
    // before or otherwise the latest ones.
    void setCamera(const std::optional<Camera> &camera);
    std::optional<Camera> camera() const { return m_camera; }
    void showDay(const QDate &day);
    QDate day() const;
    // Playback stops when the mode is left, and goes on from there later.
    void setActive(bool on);

    LiveView *view() const { return m_view; }
    const RecordingPlayer &player() const { return *m_player; }
    void togglePlaying();
    void jump(int seconds);
    void setSound(bool on);

    // Address or login has changed.
    void refreshDevice(const Device &device);
    void removeDevice(const Device &device);

signals:
    void stateChanged();
    void activated(); // double click on the picture
    void loginRejected(const Device &device);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    void search(bool quiet);
    void searchFinished(RecordingSearch::Error error, const QList<Recording> &recordings, bool quiet);
    void stepDay(int direction, bool fromStart = false);
    void reachedEnd();
    void changeRate(int direction);
    void updateControls();
    void showText(const QString &text);

    GridView::AccessLookup m_lookup;
    std::optional<Camera> m_camera;
    LiveView *m_view;
    RecordingPlayer *m_player;
    Timeline *m_timeline;
    QDateEdit *m_date;
    QPushButton *m_previousDay;
    QPushButton *m_nextDay;
    QPushButton *m_play;
    QPushButton *m_back;
    QPushButton *m_forward;
    QComboBox *m_rate;
    QLabel *m_time;
    QPointer<RecordingSearch> m_search;
    QTimer m_refreshTimer; // today's recordings keep growing
    QTime m_wanted;        // where to start once the recordings are known; invalid: the latest
    bool m_active = false;
    bool m_resume = false; // was playing when the mode was left
};
