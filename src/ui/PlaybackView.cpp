#include "ui/PlaybackView.h"

#include "ui/LiveView.h"
#include "ui/PlaybackGrid.h"
#include "ui/Theme.h"
#include "ui/TimeField.h"
#include "ui/Timeline.h"

#include <QCalendarWidget>
#include <QComboBox>
#include <QDateEdit>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimeEdit>
#include <QTimeZone>
#include <QVBoxLayout>

#include <algorithm>

using Error = RecordingSearch::Error;

namespace {

QDateTime midnight(const QDate &day) { return QDateTime(day, QTime(0, 0), QTimeZone::UTC); }

} // namespace

PlaybackView::PlaybackView(GridView::AccessLookup lookup, QWidget *parent)
    : QWidget(parent)
    , m_lookup(std::move(lookup))
    , m_grid(new PlaybackGrid(this))
    , m_player(new PlaybackGroup(m_grid->views(), m_lookup, this))
    , m_timeline(new Timeline(this))
    , m_loaded(PlaybackGrid::maxTiles, false)
{
    setFocusPolicy(Qt::StrongFocus);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 8, 0, 10);
    layout->setSpacing(8);
    layout->addWidget(m_grid, 1);
    layout->addWidget(m_timeline);
    layout->addWidget(createControls());
    layout->addWidget(createExportBar());

    connect(m_grid, &PlaybackGrid::selectionChanged, this, [this] {
        m_player->setLeader(m_grid->selected());
        setSound(m_sound);
        showRecordings();
        updateControls();
        emit selectionChanged();
    });
    connect(m_grid, &PlaybackGrid::activated, this, &PlaybackView::activated);
    connect(m_grid, &PlaybackGrid::cameraDropped, this, [this](int tile, const Camera &camera) {
        m_grid->select(tile);
        setCamera(camera);
        setFocus();
        emit selectionChanged();
    });
    connect(m_grid, &PlaybackGrid::tileDropped, this, [this](int from, int to) {
        const auto first = m_grid->camera(from);
        const auto second = m_grid->camera(to);
        assign(from, second);
        assign(to, first);
        m_grid->select(to);
        searchNext();
    });
    connect(m_timeline, &Timeline::timeChosen, this, [this](const QDateTime &time) {
        m_player->seek(time);
        m_player->play();
        setFocus();
    });
    connect(m_timeline, &Timeline::rangeChanged, this, &PlaybackView::setRange);
    connect(m_player, &PlaybackGroup::positionChanged, this, [this] {
        m_timeline->setPosition(m_player->position());
        updateControls();
    });
    connect(m_player, &PlaybackGroup::stateChanged, this, [this] {
        updateControls();
        emit stateChanged();
    });
    connect(m_player, &PlaybackGroup::rateRejected, this, [this] {
        view()->showBanner(tr("Der Rekorder liefert nur normale Geschwindigkeit"));
    });
    connect(m_player, &PlaybackGroup::finished, this, &PlaybackView::reachedEnd);
    connect(m_player, &PlaybackGroup::loginRejected, this, &PlaybackView::loginRejected);
    m_refreshTimer.setInterval(60'000);
    connect(&m_refreshTimer, &QTimer::timeout, this, [this] {
        if (day() < QDate::currentDate() || m_search || !m_queue.isEmpty())
            return;
        for (int i = 0; i < m_grid->count(); ++i) {
            if (m_loaded[i] && !m_player->track(i).recordings().isEmpty())
                m_queue.append({i, true});
        }
        searchNext();
    });

    m_timeline->setDay(midnight(day()));
    for (int i = 0; i < PlaybackGrid::maxTiles; ++i)
        assign(i, std::nullopt);
    updateControls();
}

// While a view waits for its stream to end, events are processed. Nothing may start a new one.
PlaybackView::~PlaybackView()
{
    m_queue.clear();
    delete m_search;
    m_player->disconnect(this);
    delete m_player;
}

QWidget *PlaybackView::createControls()
{
    m_date = new QDateEdit(QDate::currentDate(), this);
    m_date->setCalendarPopup(true);
    m_date->setDisplayFormat(tr("ddd dd.MM.yyyy", "date format"));
    m_date->setMaximumDate(QDate::currentDate().addDays(1)); // the recorder's clock may be ahead
    m_date->setAccessibleName(tr("Tag"));
    m_date->calendarWidget()->setFirstDayOfWeek(Qt::Monday);
    m_date->calendarWidget()->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    m_date->setFocusPolicy(Qt::ClickFocus);
    connect(m_date, &QDateEdit::dateChanged, this, &PlaybackView::showDay);

    // The keys are meant for the player, so the buttons do not take the focus.
    const auto button = [this](const QString &text, const QString &toolTip) {
        auto *result = new QPushButton(text, this);
        result->setToolTip(toolTip);
        result->setFocusPolicy(Qt::NoFocus);
        return result;
    };
    m_previousDay = button({}, tr("Vorheriger Tag (Strg+←)"));
    m_previousDay->setIcon(Theme::icon(Theme::Glyph::Left));
    m_nextDay = button({}, tr("Nächster Tag (Strg+→)"));
    m_nextDay->setIcon(Theme::icon(Theme::Glyph::Right));
    m_play = button({}, tr("Abspielen und Pause (Leertaste)"));
    m_play->setObjectName(QStringLiteral("play"));
    m_back = button(tr("−10 s"), tr("10 Sekunden zurück (←), eine Minute zurück (Umschalt+←)"));
    m_forward = button(tr("+10 s"), tr("10 Sekunden vor (→), eine Minute vor (Umschalt+→)"));
    m_export = button(tr("Export"), tr("Einen Zeitraum als Datei speichern (E)"));
    m_export->setObjectName(QStringLiteral("export"));
    m_export->setCheckable(true);
    m_rate = new QComboBox(this);
    m_previousFrame = button({}, tr("Pause und ein Bild zurück (,)"));
    m_previousFrame->setIcon(Theme::icon(Theme::Glyph::PreviousFrame));
    m_previousFrame->setAccessibleName(tr("Ein Bild zurück"));
    m_nextFrame = button({}, tr("Pause und ein Bild vor (.)"));
    m_nextFrame->setIcon(Theme::icon(Theme::Glyph::NextFrame));
    m_nextFrame->setAccessibleName(tr("Ein Bild vor"));
    for (QPushButton *step : {m_previousFrame, m_nextFrame})
        step->setAutoRepeat(true);
    m_rate->addItem(QStringLiteral("¼×"), 0.25);
    m_rate->addItem(QStringLiteral("½×"), 0.5);
    for (const double rate : {1.0, 2.0, 4.0, 8.0})
        m_rate->addItem(QStringLiteral("%1×").arg(rate), rate);
    m_rate->setCurrentIndex(m_rate->findData(1.0));
    m_rate->setToolTip(tr("Geschwindigkeit (+ und −)"));
    m_rate->setAccessibleName(tr("Geschwindigkeit"));
    m_rate->setFocusPolicy(Qt::NoFocus);
    m_time = new TimeField(this);
    m_time->setFixedWidth(fontMetrics().horizontalAdvance(QStringLiteral("00:00:00")) + 24);
    m_time->setToolTip(tr("Uhrzeit; anklicken oder T, um zu einer anderen zu springen, z. B. 14:35"));
    m_time->setAccessibleName(tr("Uhrzeit"));

    connect(m_previousDay, &QPushButton::clicked, this, [this] { stepDay(-1); });
    connect(m_nextDay, &QPushButton::clicked, this, [this] { stepDay(+1); });
    connect(m_play, &QPushButton::clicked, this, &PlaybackView::togglePlaying);
    connect(m_back, &QPushButton::clicked, this, [this] { jump(-10); });
    connect(m_forward, &QPushButton::clicked, this, [this] { jump(10); });
    connect(m_time, &TimeField::cancelled, this, [this] { setFocus(); });
    connect(m_time, &TimeField::chosen, this, [this](const QTime &time) {
        if (!time.isValid()) {
            view()->showBanner(tr("Bitte eine Uhrzeit eingeben, z. B. 14:35"));
            m_time->selectAll();
            return;
        }
        setFocus();
        jumpTo(time);
    });
    connect(m_export, &QPushButton::toggled, this, &PlaybackView::setExporting);
    connect(m_rate, &QComboBox::currentIndexChanged, this,
            [this] { m_player->setRate(m_rate->currentData().toDouble()); });
    connect(m_previousFrame, &QPushButton::clicked, this, [this] { m_player->step(-1); });
    connect(m_nextFrame, &QPushButton::clicked, this, [this] { m_player->step(+1); });

    auto *controls = new QWidget(this);
    auto *row = new QHBoxLayout(controls);
    row->setContentsMargins(10, 0, 10, 0);
    row->setSpacing(6);
    for (QWidget *widget : std::initializer_list<QWidget *>{m_previousDay, m_date, m_nextDay})
        row->addWidget(widget);
    row->addStretch(1);
    for (QWidget *widget : std::initializer_list<QWidget *>{m_back, m_previousFrame, m_play, m_nextFrame, m_forward,
                                                          m_rate})
        row->addWidget(widget);
    row->addStretch(1);
    row->addWidget(m_export);
    row->addWidget(m_time);
    return controls;
}

QWidget *PlaybackView::createExportBar()
{
    m_exportBar = new QWidget(this);
    m_exportBar->setObjectName(QStringLiteral("exportBar"));
    const auto edit = [this](const QString &name) {
        auto *result = new QTimeEdit(m_exportBar);
        result->setDisplayFormat(QStringLiteral("HH:mm:ss"));
        result->setAccessibleName(name);
        result->setFocusPolicy(Qt::ClickFocus);
        connect(result, &QTimeEdit::timeChanged, this, &PlaybackView::updateRange);
        return result;
    };
    m_from = edit(tr("Anfang"));
    m_from->setToolTip(tr("Anfang; I setzt ihn auf die aktuelle Stelle"));
    m_to = edit(tr("Ende"));
    m_to->setToolTip(tr("Ende; O setzt es auf die aktuelle Stelle"));
    m_length = new QLabel(m_exportBar);
    m_length->setObjectName(QStringLiteral("hint"));
    auto *save = new QPushButton(tr("Speichern …"), m_exportBar);
    save->setObjectName(QStringLiteral("primary"));
    auto *cancel = new QPushButton(tr("Abbrechen"), m_exportBar);
    for (QPushButton *button : {save, cancel})
        button->setFocusPolicy(Qt::NoFocus);
    connect(save, &QPushButton::clicked, this, &PlaybackView::saveRange);
    connect(cancel, &QPushButton::clicked, this, [this] { m_export->setChecked(false); });

    auto *row = new QHBoxLayout(m_exportBar);
    row->setContentsMargins(10, 0, 10, 0);
    row->setSpacing(6);
    row->addWidget(new QLabel(tr("Zeitraum von"), m_exportBar));
    row->addWidget(m_from);
    row->addWidget(new QLabel(tr("bis"), m_exportBar));
    row->addWidget(m_to);
    row->addWidget(m_length, 1);
    row->addWidget(save);
    row->addWidget(cancel);
    m_exportBar->hide();
    return m_exportBar;
}

QDate PlaybackView::day() const { return m_date->date(); }
LiveView *PlaybackView::view() const { return m_grid->view(m_grid->selected()); }
LiveView *PlaybackView::view(int tile) const { return m_grid->view(tile); }
std::optional<Camera> PlaybackView::camera() const { return m_grid->camera(m_grid->selected()); }
std::optional<Camera> PlaybackView::camera(int tile) const { return m_grid->camera(tile); }
int PlaybackView::selected() const { return m_grid->selected(); }
GridLayout PlaybackView::layoutKind() const { return m_grid->layoutKind(); }
bool PlaybackView::isEnlarged() const { return m_grid->isEnlarged(); }
void PlaybackView::setEnlarged(bool on) { m_grid->setEnlarged(on); }

// Gives a tile its camera. The recordings are looked for by searchNext().
void PlaybackView::assign(int tile, const std::optional<Camera> &camera)
{
    m_grid->setCamera(tile, camera);
    load(tile);
}

void PlaybackView::load(int tile)
{
    const auto camera = tile < m_grid->count() ? m_grid->camera(tile) : std::nullopt;
    RecordingTrack &track = m_player->track(tile);
    m_queue.removeIf([&](const Search &search) { return search.tile == tile; });
    track.setCamera(camera);
    m_loaded[tile] = false;
    if (camera) {
        m_queue.append({tile, false});
        track.setMessage(tr("Suche Aufnahmen …"));
    } else {
        track.setMessage(m_grid->count() == 1
                             ? tr("Links eine Kamera doppelt anklicken,\num ihre Aufnahmen zu sehen.")
                             : tr("Kamera hierher ziehen oder\nlinks doppelklicken"));
    }
    showRecordings();
}

void PlaybackView::loadAll()
{
    // The time of day is kept, to compare days.
    if (m_player->position().isValid())
        m_wanted = m_player->position().time();
    m_player->pause();
    delete m_search;
    m_queue.clear();
    for (int i = 0; i < PlaybackGrid::maxTiles; ++i)
        load(i);
    m_startWhenLoaded = true;
}

void PlaybackView::setCamera(const std::optional<Camera> &camera)
{
    const int tile = m_grid->selected();
    const auto current = m_grid->camera(tile);
    if (camera && current && camera->isSameAs(*current) && !m_player->track(tile).recordings().isEmpty())
        return;
    assign(tile, camera);
    // It joins the others, or starts at the same time of day as its predecessor.
    if (!m_player->isPlaying() || m_player->blocks().isEmpty()) {
        if (m_player->position().isValid())
            m_wanted = m_player->position().time();
        m_player->pause();
        m_startWhenLoaded = camera.has_value();
    }
    updateControls();
    searchNext();
}

void PlaybackView::showCamera(const Camera &camera)
{
    for (int i = 0; i < m_grid->count(); ++i) {
        if (m_grid->camera(i) && m_grid->camera(i)->isSameAs(camera)) {
            m_grid->select(i);
            return;
        }
    }
    setCamera(camera);
}

void PlaybackView::fill(const QList<Camera> &cameras)
{
    for (int i = 0; i < std::min(m_grid->count(), int(cameras.size())); ++i)
        m_grid->setCamera(i, cameras.at(i));
    loadAll();
    searchNext();
    emit selectionChanged();
}

void PlaybackView::setLayout(GridLayout layout, const QList<Camera> &suggestions)
{
    if (tileCount(layout) > PlaybackGrid::maxTiles || layout == m_grid->layoutKind())
        return;
    const int before = m_grid->count();
    // The camera the user is looking at must not get lost in a smaller grid.
    const auto selected = camera();
    const bool lost = m_grid->selected() >= tileCount(layout);
    m_grid->setLayout(layout);
    if (lost)
        assign(m_grid->selected(), selected);

    QList<Camera> unused = suggestions;
    for (int i = 0; i < m_grid->count(); ++i) {
        if (const auto &shown = m_grid->camera(i))
            unused.removeIf([&](const Camera &camera) { return camera.isSameAs(*shown); });
    }
    for (int i = 0; i < PlaybackGrid::maxTiles; ++i) {
        if (i < m_grid->count() && !m_grid->camera(i) && !unused.isEmpty())
            m_grid->setCamera(i, unused.takeFirst());
        if ((i < before) != (i < m_grid->count()) || !m_grid->camera(i))
            load(i);
    }
    if (m_player->blocks().isEmpty())
        m_startWhenLoaded = true;
    searchNext();
    emit selectionChanged();
}

void PlaybackView::showDay(const QDate &day)
{
    const QSignalBlocker blocker(m_date);
    m_date->setDate(day);
    m_export->setChecked(false);
    m_timeline->setDay(midnight(day));
    loadAll();
    updateControls();
    searchNext();
}

void PlaybackView::stepDay(int direction, bool fromStart)
{
    const QDate wanted = day().addDays(direction);
    if (wanted > m_date->maximumDate())
        return;
    showDay(wanted);
    if (fromStart)
        m_wanted = QTime(0, 0);
}

void PlaybackView::setActive(bool on)
{
    if (on == m_active)
        return;
    m_active = on;
    if (on) {
        m_date->setMaximumDate(QDate::currentDate().addDays(1)); // it may be running for days
        m_refreshTimer.start();
        if (m_resume)
            m_player->play();
        searchNext();
    } else {
        m_refreshTimer.stop();
        m_resume = m_player->isPlaying();
        m_player->pause();
        // What was not found yet is looked for next time.
        if (m_search) {
            delete m_search;
            for (int i = 0; i < m_grid->count(); ++i) {
                if (m_grid->camera(i) && !m_loaded[i])
                    load(i);
            }
        }
    }
}

void PlaybackView::searchNext()
{
    if (!m_active || m_search)
        return;
    while (!m_queue.isEmpty()) {
        const Search next = m_queue.takeFirst();
        const auto &camera = m_grid->camera(next.tile);
        if (!camera)
            continue;
        const auto access = m_lookup(camera->device);
        if (!access) {
            if (!next.quiet)
                m_player->track(next.tile).setMessage(tr("Anmeldung nötig.\nBitte links das Gerät öffnen."));
            continue;
        }
        const QDateTime start = midnight(day());
        m_search = new RecordingSearch(access->device, access->credentials, camera->channel, start,
                                       start.addDays(1), this);
        connect(m_search, &RecordingSearch::finished, this,
                [this, next](Error error, const QList<Recording> &recordings) {
                    m_search->deleteLater();
                    m_search.clear();
                    searchFinished(next.tile, error, recordings, next.quiet);
                    searchNext();
                });
        m_search->start();
        return;
    }
    if (std::exchange(m_startWhenLoaded, false))
        startPlaying();
}

void PlaybackView::searchFinished(int tile, Error error, const QList<Recording> &recordings, bool quiet)
{
    RecordingTrack &track = m_player->track(tile);
    if (quiet) {
        if (error == Error::None && !recordings.isEmpty()) {
            track.setRecordings(recordings);
            showRecordings();
        }
        return;
    }
    m_loaded[tile] = error == Error::None;
    switch (error) {
    case Error::None:
        track.setMessage(recordings.isEmpty() ? tr("An diesem Tag gibt es keine Aufnahmen.") : QString());
        break;
    case Error::Unreachable:
        track.setMessage(tr("Das Gerät antwortet nicht. Stimmt die Adresse?"));
        break;
    case Error::Untrusted:
        track.setMessage(tr("Das Zertifikat des Geräts hat sich geändert.\n"
                            "Bitte das Gerät links mit „Kanäle neu laden“ prüfen."));
        break;
    case Error::NotAllowed:
        track.setMessage(tr("Dieses Benutzerkonto darf keine Aufnahmen ansehen.\n"
                            "Das Recht „Wiedergabe“ wird am Gerät vergeben."));
        break;
    case Error::NotSupported:
        track.setMessage(tr("Dieses Gerät bietet keine Aufnahmen an."));
        break;
    case Error::UnexpectedReply:
        track.setMessage(tr("Das Gerät hat auf die Suche nach Aufnahmen unerwartet geantwortet."));
        break;
    case Error::LoginRejected:
        track.setMessage(tr("Anmeldung abgelehnt. Bitte Benutzer und Passwort prüfen."));
        // From now on the lookup finds no login, so the other tiles do not try it.
        emit loginRejected(Device(m_grid->camera(tile)->device));
        break;
    }
    track.setRecordings(recordings);
    showRecordings();
    updateControls();
}

void PlaybackView::startPlaying()
{
    const auto blocks = m_player->blocks();
    if (blocks.isEmpty())
        return;
    const QDateTime last = blocks.last().end;
    QDateTime from = m_wanted.isValid() ? QDateTime(day(), m_wanted, QTimeZone::UTC) : last;
    if (from.addSecs(1) >= last)
        from = std::max(blocks.first().start, last.addSecs(-300));
    m_player->seek(from);
    m_player->play();
    updateControls();
}

// The timeline shows the selected camera, and the others in the background.
void PlaybackView::showRecordings()
{
    m_timeline->setRecordings(m_player->track(m_grid->selected()).recordings());
    m_timeline->setOthers(m_grid->count() > 1 ? m_player->blocks() : QList<Recording>());
}

// Goes on with the next day, as long as there is one.
void PlaybackView::reachedEnd()
{
    if (day() < QDate::currentDate())
        stepDay(+1, true);
    else
        view()->showBanner(tr("Ende der Aufnahmen"));
}

void PlaybackView::togglePlaying()
{
    if (m_player->isPlaying())
        m_player->pause();
    else if (!m_player->blocks().isEmpty())
        m_player->play();
}

void PlaybackView::jump(int seconds)
{
    const auto blocks = m_player->blocks();
    if (blocks.isEmpty())
        return;
    QDateTime target = m_player->position().addSecs(seconds);
    // Backwards across a gap: otherwise it would end up where it started.
    if (seconds < 0) {
        for (qsizetype i = 1; i < blocks.size(); ++i) {
            if (target >= blocks.at(i - 1).end && target < blocks.at(i).start)
                target = std::max(blocks.at(i - 1).start, blocks.at(i - 1).end.addSecs(seconds));
        }
    }
    m_player->seek(target);
}

void PlaybackView::jumpTo(const QTime &time)
{
    const auto blocks = m_player->blocks();
    if (blocks.isEmpty())
        return;
    const QDateTime wanted(day(), time, QTimeZone::UTC);
    const QString format = QStringLiteral("HH:mm:ss");
    // Not even a jump to the next day, which is what happens at the end of the recordings.
    if (wanted >= blocks.last().end) {
        view()->showBanner(tr("Die Aufnahmen enden um %1").arg(blocks.last().end.toString(format)));
        return;
    }
    m_player->seek(wanted);
    m_player->play();
    if (m_player->position() > wanted)
        view()->showBanner(tr("Keine Aufnahme um %1, weiter ab %2")
                               .arg(time.toString(format), m_player->position().toString(format)));
}

void PlaybackView::changeRate(int direction)
{
    m_rate->setCurrentIndex(std::clamp(m_rate->currentIndex() + direction, 0, m_rate->count() - 1));
}

void PlaybackView::setSound(bool on)
{
    m_sound = on;
    for (int i = 0; i < PlaybackGrid::maxTiles; ++i)
        m_grid->view(i)->player().setMuted(!on || i != m_grid->selected());
}

void PlaybackView::setExporting(bool on)
{
    m_export->setChecked(on);
    m_exportBar->setVisible(on);
    if (on && m_player->position().isValid())
        setRange(m_player->position().addSecs(-30), m_player->position().addSecs(30));
    else
        m_timeline->setRange({}, {});
}

void PlaybackView::setRange(const QDateTime &from, const QDateTime &to)
{
    const QDateTime start = midnight(day());
    const QDateTime end = start.addDays(1).addSecs(-1);
    const QSignalBlocker blockFrom(m_from);
    const QSignalBlocker blockTo(m_to);
    m_from->setTime(std::clamp(from, start, end).time());
    m_to->setTime(std::clamp(to, start, end).time());
    updateRange();
}

void PlaybackView::updateRange()
{
    const QDateTime from(day(), m_from->time(), QTimeZone::UTC);
    const QDateTime to(day(), m_to->time(), QTimeZone::UTC);
    const bool valid = from < to;
    if (valid)
        m_timeline->setRange(from, to);
    const qint64 seconds = from.secsTo(to);
    m_length->setText(valid ? tr("%1:%2 min")
                                  .arg(seconds / 60).arg(seconds % 60, 2, 10, QChar(u'0'))
                            : tr("Das Ende muss nach dem Anfang liegen."));
}

QString PlaybackView::fileName(const Camera &camera)
{
    static const QRegularExpression forbidden(QStringLiteral("[\\\\/:*?\"<>|\\x00-\\x1f]"));
    const QString name = camera.name.trimmed().isEmpty() ? tr("Kanal %1").arg(camera.channel)
                                                         : camera.name.trimmed();
    return QString(name).replace(forbidden, QStringLiteral("_"));
}

// Camera and period in ISO 8601, for example "Hof 2026-12-28T08-30-00--08-31-00.mp4". Windows does
// not allow colons in file names; the standard provides "--" in place of the slash.
QString PlaybackView::exportName(const Camera &camera, const QDateTime &from, const QDateTime &to)
{
    return fileName(camera)
        + from.toString(QStringLiteral(" yyyy-MM-ddTHH-mm-ss")) + QStringLiteral("--")
        + to.toString(QStringLiteral("HH-mm-ss")) + QStringLiteral(".mp4");
}

QList<ExportJob> PlaybackView::exportJobs(const QString &file) const
{
    QList<ExportJob> jobs;
    const auto &recordings = m_player->track(m_grid->selected()).recordings();
    const QDateTime from(day(), m_from->time(), QTimeZone::UTC);
    const QDateTime to(day(), m_to->time(), QTimeZone::UTC);
    if (!camera() || from >= to)
        return jobs;
    const QFileInfo info(file);
    const auto parts = Recordings::joined(Recordings::within(recordings, from, to));
    // If the suggested name was kept, every part is named after its own time.
    const bool suggested = !parts.isEmpty()
        && info.fileName() == exportName(*camera(), parts.first().start, parts.first().end);
    for (const Recording &part : parts) {
        QString name = file;
        if (!jobs.isEmpty()) {
            // Only the first name was confirmed by the user, so the others must be free.
            const QFileInfo own(suggested ? info.dir().filePath(exportName(*camera(), part.start, part.end))
                                          : file);
            const auto taken = [&](const QString &candidate) {
                return QFileInfo::exists(candidate)
                    || std::ranges::any_of(jobs, [&](const ExportJob &job) { return job.file == candidate; });
            };
            name = own.filePath();
            for (int number = 2; taken(name); ++number) {
                name = info.dir().filePath(QStringLiteral("%1 (%2).%3").arg(own.completeBaseName())
                                               .arg(number).arg(own.suffix()));
            }
        }
        jobs.append({*camera(), part.start, part.end,
                     Recordings::within(recordings, part.start, part.end), name});
    }
    return jobs;
}

void PlaybackView::saveRange()
{
    const auto jobs = exportJobs({});
    if (jobs.isEmpty()) {
        m_length->setText(tr("In diesem Zeitraum gibt es keine Aufnahme dieser Kamera."));
        return;
    }
    static QString folder = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    const QString suggestion = exportName(*camera(), jobs.first().from, jobs.first().to);
    const QString file = QFileDialog::getSaveFileName(
        this, tr("Aufzeichnung speichern"), QDir(folder).filePath(suggestion), tr("MP4-Video (*.mp4)"));
    if (file.isEmpty())
        return;
    folder = QFileInfo(file).path();
    for (const ExportJob &job : exportJobs(file))
        emit exportRequested(job);
    m_export->setChecked(false);
    setFocus();
}

void PlaybackView::refreshDevice(const Device &device)
{
    const auto access = m_lookup(device);
    bool changed = false;
    for (int i = 0; i < PlaybackGrid::maxTiles; ++i) {
        auto camera = m_grid->camera(i);
        if (!camera || !camera->device.isSameAs(device))
            continue;
        if (access) {
            camera->device = access->device;
            for (const Channel &channel : access->channels) {
                if (channel.number == camera->channel)
                    camera->name = channel.name;
            }
            m_grid->setCamera(i, camera);
        }
        // What is known already stays, the new address is looked up for every stream.
        if (access && i < m_grid->count() && m_player->track(i).recordings().isEmpty()) {
            load(i);
            changed = true;
        }
    }
    if (changed) {
        m_startWhenLoaded = m_startWhenLoaded || !m_player->isPlaying();
        searchNext();
    }
    emit stateChanged();
}

void PlaybackView::replaceDevice(const Device &before, const Device &now)
{
    for (int i = 0; i < PlaybackGrid::maxTiles; ++i) {
        auto camera = m_grid->camera(i);
        if (camera && camera->device.isSameAs(before)) {
            camera->device = now;
            m_grid->setCamera(i, camera);
        }
    }
}

void PlaybackView::removeDevice(const Device &device)
{
    for (int i = 0; i < PlaybackGrid::maxTiles; ++i) {
        if (m_grid->camera(i) && m_grid->camera(i)->device.isSameAs(device))
            assign(i, std::nullopt);
    }
    if (m_player->blocks().isEmpty())
        m_player->pause();
    updateControls();
    emit stateChanged();
}

void PlaybackView::updateControls()
{
    const bool any = !m_player->blocks().isEmpty();
    m_play->setIcon(Theme::icon(m_player->isPlaying() ? Theme::Glyph::Pause : Theme::Glyph::Play));
    for (QWidget *widget : std::initializer_list<QWidget *>{m_play, m_back, m_forward, m_previousFrame,
                                                          m_nextFrame, m_rate, m_export})
        widget->setEnabled(any);
    if (!any && m_time->hasFocus())
        setFocus();
    m_time->setEnabled(any);
    m_nextDay->setEnabled(day() < m_date->maximumDate());
    m_time->setTime(any ? m_player->position().time() : QTime());
    if (m_rate->currentData().toDouble() != m_player->rate()) {
        const QSignalBlocker blocker(m_rate);
        m_rate->setCurrentIndex(m_rate->findData(m_player->rate()));
    }
}

void PlaybackView::keyPressEvent(QKeyEvent *event)
{
    if (view()->handleZoomKey(event))
        return;
    const int step = event->modifiers() & Qt::ShiftModifier ? 60 : 10;
    const bool byDay = event->modifiers() & Qt::ControlModifier;
    const QDateTime from(day(), m_from->time(), QTimeZone::UTC);
    const QDateTime to(day(), m_to->time(), QTimeZone::UTC);
    const QDateTime position = m_player->position();
    switch (event->key()) {
    case Qt::Key_Space:
        if (!event->isAutoRepeat())
            togglePlaying();
        break;
    case Qt::Key_Left: byDay ? stepDay(-1) : jump(-step); break;
    case Qt::Key_Right: byDay ? stepDay(+1) : jump(step); break;
    case Qt::Key_Comma: m_player->step(-1); break;
    case Qt::Key_Period: m_player->step(+1); break;
    case Qt::Key_Plus: changeRate(+1); break;
    case Qt::Key_Minus: changeRate(-1); break;
    case Qt::Key_E: m_export->isEnabled() ? m_export->toggle() : void(); break;
    case Qt::Key_T: m_time->setFocus(Qt::ShortcutFocusReason); break;
    case Qt::Key_I:
    case Qt::Key_O:
        if (!position.isValid() || m_player->blocks().isEmpty())
            break;
        if (!m_export->isChecked())
            m_export->setChecked(true);
        if (event->key() == Qt::Key_I)
            setRange(position, to > position ? to : position.addSecs(30));
        else
            setRange(from < position ? from : position.addSecs(-30), position);
        break;
    case Qt::Key_Delete:
        setCamera(std::nullopt);
        emit selectionChanged();
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter: emit activated(); break;
    default: QWidget::keyPressEvent(event);
    }
}

void PlaybackView::mousePressEvent(QMouseEvent *) { setFocus(); }

// Tab goes through the tiles, because the arrow keys move in time.
bool PlaybackView::focusNextPrevChild(bool next)
{
    if (m_grid->count() == 1 || !hasFocus())
        return QWidget::focusNextPrevChild(next);
    m_grid->select((m_grid->selected() + (next ? 1 : m_grid->count() - 1)) % m_grid->count());
    return true;
}
