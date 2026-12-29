#include "ui/PlaybackView.h"

#include "ui/LiveView.h"
#include "ui/Theme.h"
#include "ui/Timeline.h"

#include <QCalendarWidget>
#include <QComboBox>
#include <QDateEdit>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QTimeZone>
#include <QVBoxLayout>

#include <algorithm>

using Error = RecordingSearch::Error;

namespace {

QDateTime midnight(const QDate &day) { return QDateTime(day, QTime(0, 0), QTimeZone::UTC); }

} // namespace

PlaybackView::PlaybackView(GridView::AccessLookup lookup, QWidget *parent)
    : QWidget(parent)
    , m_lookup(lookup)
    , m_view(new LiveView(this))
    , m_player(new RecordingPlayer(m_view, std::move(lookup), this))
    , m_timeline(new Timeline(this))
    , m_date(new QDateEdit(QDate::currentDate(), this))
    , m_previousDay(new QPushButton(this))
    , m_nextDay(new QPushButton(this))
    , m_play(new QPushButton(this))
    , m_back(new QPushButton(tr("−10 s"), this))
    , m_forward(new QPushButton(tr("+10 s"), this))
    , m_rate(new QComboBox(this))
    , m_time(new QLabel(this))
{
    setFocusPolicy(Qt::StrongFocus);
    m_view->setIdleColor(QColor::fromRgba(Theme::tile));

    m_date->setCalendarPopup(true);
    m_date->setDisplayFormat(QStringLiteral("ddd dd.MM.yyyy"));
    m_date->setMaximumDate(QDate::currentDate().addDays(1)); // the recorder's clock may be ahead
    m_date->setAccessibleName(tr("Tag"));
    m_date->calendarWidget()->setFirstDayOfWeek(Qt::Monday);
    m_date->calendarWidget()->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    m_previousDay->setIcon(Theme::icon(Theme::Glyph::Left));
    m_previousDay->setToolTip(tr("Vorheriger Tag (Strg+←)"));
    m_nextDay->setIcon(Theme::icon(Theme::Glyph::Right));
    m_nextDay->setToolTip(tr("Nächster Tag (Strg+→)"));
    m_play->setObjectName(QStringLiteral("play"));
    m_play->setToolTip(tr("Abspielen und Pause (Leertaste)"));
    m_back->setToolTip(tr("10 Sekunden zurück (←), eine Minute zurück (Umschalt+←)"));
    m_forward->setToolTip(tr("10 Sekunden vor (→), eine Minute vor (Umschalt+→)"));
    for (const int rate : {1, 2, 4, 8})
        m_rate->addItem(QStringLiteral("%1×").arg(rate), rate);
    m_rate->setToolTip(tr("Geschwindigkeit (+ und −)"));
    m_rate->setAccessibleName(tr("Geschwindigkeit"));
    m_time->setObjectName(QStringLiteral("title"));
    m_time->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    // The keys are meant for the player.
    for (QWidget *widget : std::initializer_list<QWidget *>{m_previousDay, m_nextDay, m_play, m_back,
                                                            m_forward, m_rate})
        widget->setFocusPolicy(Qt::NoFocus);
    m_date->setFocusPolicy(Qt::ClickFocus);

    auto *controls = new QHBoxLayout;
    controls->setContentsMargins(10, 0, 10, 0);
    controls->setSpacing(6);
    controls->addWidget(m_previousDay);
    controls->addWidget(m_date);
    controls->addWidget(m_nextDay);
    controls->addStretch(1);
    controls->addWidget(m_back);
    controls->addWidget(m_play);
    controls->addWidget(m_forward);
    controls->addWidget(m_rate);
    controls->addStretch(1);
    controls->addWidget(m_time);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 8, 0, 10);
    layout->setSpacing(8);
    layout->addWidget(m_view, 1);
    layout->addWidget(m_timeline);
    layout->addLayout(controls);

    connect(m_previousDay, &QPushButton::clicked, this, [this] { stepDay(-1); });
    connect(m_nextDay, &QPushButton::clicked, this, [this] { stepDay(+1); });
    connect(m_date, &QDateEdit::dateChanged, this, &PlaybackView::showDay);
    connect(m_play, &QPushButton::clicked, this, &PlaybackView::togglePlaying);
    connect(m_back, &QPushButton::clicked, this, [this] { jump(-10); });
    connect(m_forward, &QPushButton::clicked, this, [this] { jump(10); });
    connect(m_rate, &QComboBox::currentIndexChanged, this,
            [this] { m_player->setRate(m_rate->currentData().toInt()); });
    connect(m_timeline, &Timeline::timeChosen, this, [this](const QDateTime &time) {
        m_player->seek(time);
        m_player->play();
        setFocus();
    });
    connect(m_player, &RecordingPlayer::positionChanged, this, [this] {
        m_timeline->setPosition(m_player->position());
        updateControls();
    });
    connect(m_player, &RecordingPlayer::stateChanged, this, [this] {
        updateControls();
        emit stateChanged();
    });
    connect(m_player, &RecordingPlayer::rateRejected, this, [this] {
        m_view->showBanner(tr("Der Rekorder liefert nur normale Geschwindigkeit"));
    });
    connect(m_player, &RecordingPlayer::finished, this, &PlaybackView::reachedEnd);
    connect(m_player, &RecordingPlayer::loginRejected, this, &PlaybackView::loginRejected);
    m_refreshTimer.setInterval(60'000);
    connect(&m_refreshTimer, &QTimer::timeout, this, [this] {
        if (day() >= QDate::currentDate() && !m_search && !m_player->recordings().isEmpty())
            search(true);
    });

    m_timeline->setDay(midnight(day()));
    setCamera(std::nullopt);
}

QDate PlaybackView::day() const { return m_date->date(); }

void PlaybackView::setCamera(const std::optional<Camera> &camera)
{
    if (camera && m_camera && camera->isSameAs(*m_camera) && !m_player->recordings().isEmpty())
        return;
    m_camera = camera;
    search(false);
}

void PlaybackView::showDay(const QDate &day)
{
    const QSignalBlocker blocker(m_date);
    m_date->setDate(day);
    search(false);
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
        if (m_player->recordings().isEmpty())
            search(false);
        else if (m_resume)
            m_player->play();
    } else {
        m_refreshTimer.stop();
        m_resume = m_player->isPlaying();
        m_player->pause();
    }
}

void PlaybackView::search(bool quiet)
{
    delete m_search;
    if (!quiet) {
        // The time of day is kept, to compare cameras or days.
        const QDateTime position = m_player->position();
        if (position.isValid() && !m_player->recordings().isEmpty())
            m_wanted = position.time();
        m_player->setCamera(m_camera);
        m_timeline->setDay(midnight(day()));
        updateControls();
    }
    if (!m_camera)
        return showText(tr("Links eine Kamera doppelt anklicken,\num ihre Aufnahmen zu sehen."));
    if (!m_active)
        return;
    const auto access = m_lookup(m_camera->device);
    if (!access)
        return showText(tr("Anmeldung nötig.\nBitte links das Gerät öffnen."));
    if (!quiet)
        showText(tr("Suche Aufnahmen …"));

    const QDateTime start = midnight(day());
    m_search = new RecordingSearch(access->device, access->credentials, m_camera->channel, start,
                                   start.addDays(1), this);
    connect(m_search, &RecordingSearch::finished, this,
            [this, quiet](Error error, const QList<Recording> &recordings) {
                m_search->deleteLater();
                m_search.clear();
                searchFinished(error, recordings, quiet);
            });
    m_search->start();
}

void PlaybackView::searchFinished(Error error, const QList<Recording> &recordings, bool quiet)
{
    if (error == Error::LoginRejected) {
        const Device device = m_camera->device;
        showText(tr("Anmeldung abgelehnt. Bitte Benutzer und Passwort prüfen."));
        emit loginRejected(device);
        return;
    }
    if (quiet) {
        if (error == Error::None && !recordings.isEmpty()) {
            m_player->setRecordings(recordings);
            m_timeline->setRecordings(recordings);
        }
        return;
    }
    switch (error) {
    case Error::None: break;
    case Error::Unreachable:
        return showText(tr("Das Gerät antwortet nicht. Stimmt die Adresse?"));
    case Error::NotAllowed:
        return showText(tr("Dieses Benutzerkonto darf keine Aufnahmen ansehen.\n"
                           "Das Recht „Wiedergabe“ wird am Gerät vergeben."));
    case Error::NotSupported:
        return showText(tr("Dieses Gerät bietet keine Aufnahmen an."));
    case Error::LoginRejected:
    case Error::UnexpectedReply:
        return showText(tr("Das Gerät hat auf die Suche nach Aufnahmen unerwartet geantwortet."));
    }
    if (recordings.isEmpty())
        return showText(tr("An diesem Tag gibt es keine Aufnahmen."));

    m_player->setRecordings(recordings);
    m_timeline->setRecordings(recordings);
    showText({});
    const QDateTime last = recordings.last().end;
    QDateTime from = m_wanted.isValid() ? QDateTime(day(), m_wanted, QTimeZone::UTC) : last;
    if (from >= last)
        from = std::max(recordings.first().start, last.addSecs(-300));
    m_player->seek(from);
    m_player->play();
    updateControls();
}

// Goes on with the next day, as long as there is one.
void PlaybackView::reachedEnd()
{
    if (day() < QDate::currentDate()) {
        stepDay(+1, true);
    } else {
        m_view->showBanner(tr("Ende der Aufnahmen"));
    }
}

void PlaybackView::togglePlaying()
{
    if (m_player->isPlaying())
        m_player->pause();
    else if (!m_player->recordings().isEmpty())
        m_player->play();
}

void PlaybackView::jump(int seconds)
{
    if (m_player->recordings().isEmpty())
        return;
    QDateTime target = m_player->position().addSecs(seconds);
    // Backwards across a gap: otherwise it would end up where it started.
    if (seconds < 0) {
        const auto blocks = Recordings::joined(m_player->recordings());
        for (qsizetype i = 1; i < blocks.size(); ++i) {
            if (target >= blocks.at(i - 1).end && target < blocks.at(i).start)
                target = std::max(blocks.at(i - 1).start, blocks.at(i - 1).end.addSecs(seconds));
        }
    }
    m_player->seek(target);
}

void PlaybackView::changeRate(int direction)
{
    m_rate->setCurrentIndex(std::clamp(m_rate->currentIndex() + direction, 0, m_rate->count() - 1));
}

void PlaybackView::setSound(bool on) { m_view->player().setMuted(!on); }

void PlaybackView::refreshDevice(const Device &device)
{
    if (!m_camera || !m_camera->device.isSameAs(device))
        return;
    if (const auto access = m_lookup(device)) {
        m_camera->device = access->device;
        for (const Channel &channel : access->channels) {
            if (channel.number == m_camera->channel)
                m_camera->name = channel.name;
        }
    }
    if (m_player->recordings().isEmpty() || !m_player->isPlaying())
        search(false);
    emit stateChanged();
}

void PlaybackView::removeDevice(const Device &device)
{
    if (m_camera && m_camera->device.isSameAs(device)) {
        setCamera(std::nullopt);
        emit stateChanged();
    }
}

void PlaybackView::showText(const QString &text) { m_view->setIdleText(text); }

void PlaybackView::updateControls()
{
    const bool any = !m_player->recordings().isEmpty();
    m_play->setIcon(Theme::icon(m_player->isPlaying() ? Theme::Glyph::Pause : Theme::Glyph::Play));
    for (QWidget *widget : std::initializer_list<QWidget *>{m_play, m_back, m_forward, m_rate})
        widget->setEnabled(any);
    m_nextDay->setEnabled(day() < m_date->maximumDate());
    m_time->setText(any ? m_player->position().toString(QStringLiteral("HH:mm:ss")) : QString());
    if (m_rate->currentData().toDouble() != m_player->rate()) {
        const QSignalBlocker blocker(m_rate);
        m_rate->setCurrentIndex(m_rate->findData(int(m_player->rate())));
    }
}

void PlaybackView::keyPressEvent(QKeyEvent *event)
{
    const int step = event->modifiers() & Qt::ShiftModifier ? 60 : 10;
    const bool byDay = event->modifiers() & Qt::ControlModifier;
    switch (event->key()) {
    case Qt::Key_Space:
        if (!event->isAutoRepeat())
            togglePlaying();
        break;
    case Qt::Key_Left: byDay ? stepDay(-1) : jump(-step); break;
    case Qt::Key_Right: byDay ? stepDay(+1) : jump(step); break;
    case Qt::Key_Plus: changeRate(+1); break;
    case Qt::Key_Minus: changeRate(-1); break;
    case Qt::Key_Return:
    case Qt::Key_Enter: emit activated(); break;
    default: QWidget::keyPressEvent(event);
    }
}

void PlaybackView::mousePressEvent(QMouseEvent *) { setFocus(); }

void PlaybackView::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_view->geometry().contains(event->position().toPoint()))
        emit activated();
}
