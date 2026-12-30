#pragma once

#include "isapi/RecordingSearch.h"
#include "ui/ExportList.h"
#include "ui/GridView.h"
#include "ui/PlaybackGroup.h"

#include <QPointer>
#include <QTimer>
#include <QWidget>

class LiveView;
class PlaybackGrid;
class QComboBox;
class QDateEdit;
class QLabel;
class QPushButton;
class QTimeEdit;
class TimeField;
class Timeline;

// The playback mode: pictures, day with its recordings, controls and the choice of a period
// to export.
class PlaybackView : public QWidget
{
    Q_OBJECT

public:
    explicit PlaybackView(GridView::AccessLookup lookup, QWidget *parent = nullptr);
    ~PlaybackView() override;

    // Puts the camera into the selected tile, looks for its recordings of the chosen day and
    // plays them. The first time it starts with the latest ones, later the time of day is kept.
    void setCamera(const std::optional<Camera> &camera);
    std::optional<Camera> camera() const; // of the selected tile
    std::optional<Camera> camera(int tile) const;
    int selected() const;
    // Selects the tile that shows this camera already, or puts it into the selected one.
    void showCamera(const Camera &camera);
    void fill(const QList<Camera> &cameras);

    // One, four or nine cameras side by side. New tiles are filled with the suggested cameras.
    void setLayout(GridLayout layout, const QList<Camera> &suggestions = {});
    GridLayout layoutKind() const;
    bool isEnlarged() const;
    void setEnlarged(bool on);

    void showDay(const QDate &day);
    QDate day() const;
    // Playback stops when the mode is left, and goes on from there later.
    void setActive(bool on);

    LiveView *view() const; // of the selected tile
    LiveView *view(int tile) const;
    const PlaybackGroup &player() const { return *m_player; }
    void togglePlaying();
    void jump(int seconds);
    // On the shown day. In a gap it goes on with the next recording.
    void jumpTo(const QTime &time);
    void setSound(bool on);

    // The period to export.
    void setExporting(bool on);
    void setRange(const QDateTime &from, const QDateTime &to);
    // One file for each recording in the period. Empty: there is none.
    QList<ExportJob> exportJobs(const QString &file) const;
    static QString fileName(const Camera &camera); // its name, without forbidden characters
    static QString exportName(const Camera &camera, const QDateTime &from, const QDateTime &to);

    // Address or login has changed.
    void refreshDevice(const Device &device);
    void replaceDevice(const Device &before, const Device &now); // refreshDevice() has to follow
    void removeDevice(const Device &device);

signals:
    void stateChanged();
    void selectionChanged();
    void activated(); // double click on a picture
    void loginRejected(const Device &device);
    void exportRequested(const ExportJob &job);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    bool focusNextPrevChild(bool next) override;

private:
    QWidget *createControls();
    QWidget *createExportBar();
    void assign(int tile, const std::optional<Camera> &camera);
    void load(int tile);
    void loadAll();
    void searchNext();
    void searchFinished(int tile, RecordingSearch::Error error, const QList<Recording> &recordings,
                        bool quiet);
    void startPlaying();
    void stepDay(int direction, bool fromStart = false);
    void reachedEnd();
    void changeRate(int direction);
    void showRecordings();
    void updateControls();
    void updateRange();
    void saveRange();

    GridView::AccessLookup m_lookup;
    PlaybackGrid *m_grid;
    PlaybackGroup *m_player;
    Timeline *m_timeline;
    QDateEdit *m_date;
    QPushButton *m_previousDay;
    QPushButton *m_nextDay;
    QPushButton *m_play;
    QPushButton *m_back;
    QPushButton *m_forward;
    QPushButton *m_previousFrame;
    QPushButton *m_nextFrame;
    QComboBox *m_rate;
    TimeField *m_time;
    QPushButton *m_export;
    QWidget *m_exportBar;
    QTimeEdit *m_from;
    QTimeEdit *m_to;
    QLabel *m_length;

    struct Search
    {
        int tile = 0;
        bool quiet = false; // only looks for new ones
    };
    QList<Search> m_queue; // one at a time: a wrong password must be tried only once
    QPointer<RecordingSearch> m_search;
    QTimer m_refreshTimer; // today's recordings keep growing
    QList<bool> m_loaded;  // tiles whose recordings are known
    QTime m_wanted;        // where to start once the recordings are known; invalid: the latest
    bool m_startWhenLoaded = false;
    bool m_active = false;
    bool m_resume = false; // was playing when the mode was left
    bool m_sound = false;
};
