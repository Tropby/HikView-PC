#include "ui/PtzPanel.h"

#include "ui/Theme.h"

#include <QElapsedTimer>
#include <QEventLoop>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <utility>

using Error = PtzControl::Error;
using Speed = PtzControl::Speed;

PtzPanel::PtzPanel(GridView::AccessLookup lookup, QWidget *parent)
    : QWidget(parent)
    , m_lookup(std::move(lookup))
    , m_arrows(new QWidget(this))
    , m_zoom(new QWidget(this))
    , m_speed(new QSlider(Qt::Horizontal, this))
    , m_problem(new QLabel(this))
{
    setObjectName(QStringLiteral("ptz"));
    auto *arrows = new QGridLayout(m_arrows);
    arrows->setContentsMargins(0, 0, 0, 0);
    arrows->setSpacing(4);
    const struct { const char *text; const char *name; int x; int y; QString tip; } directions[] = {
        {"↖", "upLeft", -1, 1, tr("Nach links oben")}, {"↑", "up", 0, 1, tr("Nach oben (Umschalt+↑)")},
        {"↗", "upRight", 1, 1, tr("Nach rechts oben")}, {"←", "left", -1, 0, tr("Nach links (Umschalt+←)")},
        {"→", "right", 1, 0, tr("Nach rechts (Umschalt+→)")}, {"↙", "downLeft", -1, -1, tr("Nach links unten")},
        {"↓", "down", 0, -1, tr("Nach unten (Umschalt+↓)")}, {"↘", "downRight", 1, -1, tr("Nach rechts unten")},
    };
    for (const auto &direction : directions) {
        QToolButton *button = addButton(QString::fromUtf8(direction.text),
                                        QString::fromLatin1(direction.name),
                                        {.pan = direction.x, .tilt = direction.y});
        button->setToolTip(direction.tip);
        button->setAccessibleName(direction.tip);
        arrows->addWidget(button, 1 - direction.y, 1 + direction.x);
    }

    auto *zoom = new QGridLayout(m_zoom);
    zoom->setContentsMargins(0, 0, 0, 0);
    zoom->setSpacing(4);
    QToolButton *closer = addButton(QStringLiteral("+"), QStringLiteral("closer"), {.zoom = 1});
    closer->setToolTip(tr("Näher heran (+)"));
    QToolButton *wider = addButton(QStringLiteral("−"), QStringLiteral("wider"), {.zoom = -1});
    wider->setToolTip(tr("Weiter weg (−)"));
    auto *zoomLabel = new QLabel(tr("Zoom"), m_zoom);
    zoomLabel->setObjectName(QStringLiteral("status"));
    zoomLabel->setAlignment(Qt::AlignCenter);
    zoom->addWidget(closer, 0, 0, Qt::AlignHCenter);
    zoom->addWidget(zoomLabel, 1, 0);
    zoom->addWidget(wider, 2, 0, Qt::AlignHCenter);

    auto *speedLabel = new QLabel(tr("Tempo"), this);
    speedLabel->setObjectName(QStringLiteral("status"));
    m_speed->setObjectName(QStringLiteral("speed"));
    m_speed->setAccessibleName(tr("Tempo der Kamerabewegung"));
    m_speed->setToolTip(m_speed->accessibleName());
    m_speed->setRange(10, 100);
    m_speed->setValue(50);
    m_speed->setFocusPolicy(Qt::NoFocus);
    connect(m_speed, &QSlider::valueChanged, this, &PtzPanel::speedChanged);
    m_problem->setObjectName(QStringLiteral("problem"));
    m_problem->setWordWrap(true);
    m_problem->hide();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 0, 4, 4);
    layout->setSpacing(8);
    auto *pads = new QHBoxLayout;
    pads->setSpacing(20);
    pads->addStretch();
    pads->addWidget(m_arrows);
    pads->addWidget(m_zoom);
    pads->addStretch();
    layout->addLayout(pads);
    auto *speed = new QHBoxLayout;
    speed->setSpacing(12);
    speed->addWidget(speedLabel);
    speed->addWidget(m_speed, 1);
    layout->addLayout(speed);
    layout->addWidget(m_problem);
    hide();
}

PtzPanel::~PtzPanel()
{
    dropControl();
    // Without waiting the camera would turn on after the program has ended.
    QElapsedTimer waited;
    waited.start();
    while (!m_stopping.isEmpty() && waited.elapsed() < 3000) {
        QEventLoop loop;
        QTimer::singleShot(100, &loop, &QEventLoop::quit);
        connect(m_stopping.first(), &PtzControl::idle, &loop, &QEventLoop::quit);
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    }
    for (PtzControl *control : std::as_const(m_stopping))
        control->disconnect(this);
}

QToolButton *PtzPanel::addButton(const QString &text, const QString &name, const Speed &direction)
{
    auto *button = new QToolButton(this);
    button->setText(text);
    button->setObjectName(name);
    button->setFixedSize(38, 32);
    button->setFocusPolicy(Qt::NoFocus); // the arrow keys belong to the grid
    connect(button, &QToolButton::pressed, this, [this, direction] {
        m_held = direction;
        applyHeld();
    });
    connect(button, &QToolButton::released, this, [this] {
        m_held = {};
        applyHeld();
    });
    return button;
}

void PtzPanel::setSpeed(int percent)
{
    const QSignalBlocker blocker(m_speed);
    m_speed->setValue(percent);
}

void PtzPanel::setCamera(const std::optional<Camera> &camera)
{
    if (camera && m_camera && camera->isSameAs(*m_camera) && camera->device.host == m_camera->device.host)
        return;
    if (!camera && !m_camera)
        return;
    dropControl();
    m_camera = camera;
    showSupport({});
    const auto access = camera ? m_lookup(camera->device) : std::nullopt;
    if (!access)
        return;
    const auto known = std::ranges::find_if(m_known, [&](const Known &entry) {
        return entry.camera.isSameAs(*camera)
            || (entry.loginRejected && entry.camera.device.isSameAs(camera->device));
    });
    if (known != m_known.end() && !known->support.any())
        return;
    m_control = new PtzControl(access->device, access->credentials, camera->channel);
    connect(m_control, &PtzControl::probed, this, &PtzPanel::probed);
    connect(m_control, &PtzControl::failed, this, &PtzPanel::showProblem);
    m_control->probe();
}

void PtzPanel::refreshDevice(const Device &device)
{
    m_known.removeIf([&](const Known &entry) { return entry.camera.device.isSameAs(device); });
    if (m_camera && m_camera->device.isSameAs(device))
        setCamera(std::nullopt);
}

void PtzPanel::probed(Error error)
{
    const auto support = m_control->support();
    // An unreachable device is asked again when the camera is chosen the next time.
    if (error != Error::Unreachable) {
        m_known.removeIf([&](const Known &entry) { return entry.camera.isSameAs(*m_camera); });
        m_known.append({*m_camera, support, error == Error::LoginRejected});
    }
    showSupport(support);
    if (error == Error::LoginRejected)
        emit loginRejected(m_camera->device);
}

void PtzPanel::showSupport(const PtzControl::Support &support)
{
    m_support = support;
    m_problem->hide();
    m_arrows->setVisible(support.panTilt);
    m_zoom->setVisible(support.zoom);
    setVisible(support.any());
}

void PtzPanel::showProblem(Error error)
{
    m_held = {};
    m_keys.clear();
    m_problem->setText(error == Error::NotAllowed
                           ? tr("Dieses Benutzerkonto darf die Kamera nicht steuern.")
                       : error == Error::LoginRejected ? tr("Anmeldung abgelehnt.")
                       : error == Error::Unreachable   ? tr("Die Kamera reagiert nicht.")
                                                       : tr("Die Kamera führt das nicht aus."));
    m_problem->show();
    if (error == Error::LoginRejected)
        emit loginRejected(m_camera->device);
}

void PtzPanel::applyHeld()
{
    if (!m_control)
        return;
    const auto axis = [this](int less, int more) {
        return int(m_keys.contains(more)) - int(m_keys.contains(less));
    };
    const int speed = m_speed->value();
    const auto scaled = [speed](int mouse, int keys) { return std::clamp(mouse + keys, -1, 1) * speed; };
    Speed wanted;
    if (m_support.panTilt) {
        wanted.pan = scaled(m_held.pan, axis(Qt::Key_Left, Qt::Key_Right));
        wanted.tilt = scaled(m_held.tilt, axis(Qt::Key_Down, Qt::Key_Up));
    }
    if (m_support.zoom)
        wanted.zoom = scaled(m_held.zoom, axis(Qt::Key_Minus, Qt::Key_Plus));
    if (wanted != Speed()) {
        m_problem->hide();
        emit used();
    }
    m_control->move(wanted);
}

void PtzPanel::stop()
{
    m_held = {};
    m_keys.clear();
    applyHeld();
}

void PtzPanel::dropControl()
{
    m_held = {};
    m_keys.clear();
    if (!m_control)
        return;
    PtzControl *control = std::exchange(m_control, nullptr);
    control->disconnect(this);
    m_stopping.append(control);
    connect(control, &PtzControl::idle, this, [this, control] { m_stopping.removeAll(control); });
    control->release();
}

void PtzPanel::takeKeysFrom(QWidget *widget) { widget->installEventFilter(this); }

bool PtzPanel::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::FocusOut: // also when another window comes to the front
    case QEvent::Hide:
        stop();
        break;
    case QEvent::KeyPress:
    case QEvent::KeyRelease: {
        const auto *key = static_cast<QKeyEvent *>(event);
        const bool press = event->type() == QEvent::KeyPress;
        const bool arrow = key->key() >= Qt::Key_Left && key->key() <= Qt::Key_Down;
        const bool zoom = key->key() == Qt::Key_Plus || key->key() == Qt::Key_Minus;
        // Letting go counts even if the shift key was released first.
        const bool ours = press ? (arrow && m_support.panTilt && key->modifiers() & Qt::ShiftModifier)
                    || (zoom && m_support.zoom && !(key->modifiers() & Qt::ControlModifier))
                                : m_keys.contains(key->key());
        if (!ours)
            break;
        if (!key->isAutoRepeat()) {
            press ? void(m_keys.insert(key->key())) : void(m_keys.remove(key->key()));
            applyHeld();
        }
        return true;
    }
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void PtzPanel::hideEvent(QHideEvent *)
{
    // A button does not report that it was released when it disappears.
    m_held = {};
    applyHeld();
}
