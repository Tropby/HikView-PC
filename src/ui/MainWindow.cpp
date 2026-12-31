#include "ui/MainWindow.h"

#include "isapi/MotionWatch.h"
#include "system/SingleInstance.h"
#include "system/TaskbarPreview.h"
#include "ui/BackupDialog.h"
#include "ui/DevicePanel.h"
#include "ui/ExportList.h"
#include "ui/GridView.h"
#include "ui/LiveView.h"
#include "ui/LoadPanel.h"
#include "ui/LockDialog.h"
#include "ui/PlaybackView.h"
#include "ui/PtzPanel.h"
#include "ui/SceneBar.h"
#include "ui/Screenshot.h"
#include "ui/SettingsDialog.h"
#include "ui/Theme.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QShortcut>
#include <QSplitter>
#include <QStandardPaths>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <qt_windows.h>

#include <dwmapi.h>

using Glyph = Theme::Glyph;

namespace {

GridView::AccessLookup accessLookup(const DevicePanel *devices)
{
    return [devices](const Device &device) -> std::optional<GridView::Access> {
        const auto account = devices->account(device);
        if (!account || !account->credentials)
            return std::nullopt;
        return GridView::Access{account->device, *account->credentials, account->channels};
    };
}

WINDOWPLACEMENT placementOf(HWND window)
{
    WINDOWPLACEMENT placement{};
    placement.length = sizeof(placement);
    GetWindowPlacement(window, &placement);
    return placement;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_scenes(m_store.load())
    , m_settings(Settings::load())
    , m_devices(new DevicePanel(this))
    , m_grid(new GridView(accessLookup(m_devices), this))
    , m_playback(new PlaybackView(accessLookup(m_devices), this))
    , m_exports(new ExportList(accessLookup(m_devices), this))
    , m_ptz(new PtzPanel(accessLookup(m_devices), this))
    , m_motion(new MotionWatch([devices = m_devices](const Device &device) -> std::optional<MotionWatch::Access> {
        const auto account = devices->account(device);
        if (!account || !account->credentials)
            return std::nullopt;
        return MotionWatch::Access{account->device, *account->credentials};
    }, this))
    , m_bar(new QToolBar(this))
    , m_splitter(new QSplitter(this))
    , m_stateDot(new QLabel(this))
    , m_title(new QLabel(this))
{
    resize(1280, 760);
    m_cycleTimer.setObjectName(QStringLiteral("cycle"));
    m_cycleTimer.setInterval(1000);
    createActions();
    createToolBar();
    m_sceneBar = new SceneBar(m_cycle, this);
    m_sceneBar->setInterval(m_settings.cycleInterval);

    m_load = new LoadPanel([this] {
        GridView::StreamCount count = m_grid->streamCount();
        if (isPlayback()) {
            count.background += count.visible;
            count.visible = 0;
            for (int i = 0; i < tileCount(m_playback->layoutKind()); ++i) {
                const auto state = m_playback->view(i)->player().state();
                count.visible += state == VlcPlayer::State::Playing;
                count.pending += state == VlcPlayer::State::Connecting
                    || state == VlcPlayer::State::Reconnecting;
            }
        }
        return count;
    }, m_devices);
    connect(m_playback, &PlaybackView::stateChanged, m_load, &LoadPanel::updateStreams);
    m_devices->layout()->addWidget(m_exports);
    m_devices->layout()->addWidget(m_ptz);
    m_ptz->setSpeed(m_settings.ptzSpeed);
    m_ptz->takeKeysFrom(m_grid);
    m_devices->layout()->addWidget(m_load);
    connect(m_grid, &GridView::streamsChanged, m_load, &LoadPanel::updateStreams);
    m_grid->setMotionLookup([this](const Camera &camera) { return m_motion->isMoving(camera); });
    connect(m_motion, &MotionWatch::changed, m_grid, &GridView::updateMotion);
    connect(m_grid, &GridView::streamsChanged, this, &MainWindow::updateMotion);

    auto *right = new QWidget(this);
    auto *column = new QVBoxLayout(right);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    column->addWidget(m_sceneBar);
    column->addWidget(m_grid, 1);
    column->addWidget(m_playback, 1);
    m_playback->hide();
    m_sceneBar->setContentsMargins(4, 8, 4, 4);
    m_splitter->addWidget(m_devices);
    m_splitter->addWidget(right);
    m_splitter->setSizes({300, 980});
    m_splitter->restoreState(m_settings.splitter);
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setStretchFactor(1, 1);
    setCentralWidget(m_splitter);
    restoreGeometry(m_settings.window); // also looks after screens that are gone

    connectParts();
    updateLock();
    showScene(m_scenes.current, false);
    setCycling(m_settings.cycleScenes);
    m_awakeTimer.setInterval(2000);
    connect(&m_awakeTimer, &QTimer::timeout, this, &MainWindow::updateAwake);
    // libVLC does not tell when it has changed the preview.
    connect(&m_awakeTimer, &QTimer::timeout, this, [this] {
        if (isVisible())
            TaskbarPreview::showWholeWindow(winId());
    });
    m_awakeTimer.start();
    m_grid->setFocus();
}

// The grids wait for their streams to end and process events meanwhile. Nothing may ask them
// anything any more.
MainWindow::~MainWindow()
{
    m_awakeTimer.stop();
    m_cycleTimer.stop();
    delete m_load;
    m_grid->setMotionLookup({});
    delete m_motion;
    m_grid->disconnect(this);
    m_playback->disconnect(this);
    delete m_playback;
    delete m_grid;
}

void MainWindow::start()
{
    // Without any device there is nothing to see yet, only something to set up.
    if (m_settings.startFullScreen && !m_devices->accounts().isEmpty()) {
        m_fullScreen->setChecked(true);
        showNotice(tr("Esc beendet das Vollbild"));
    } else {
        show();
    }
}

void MainWindow::connectParts()
{
    connect(m_devices, &DevicePanel::cameraChosen, this,
            [this](const Camera &camera) {
        if (isPlayback()) {
            m_playback->setCamera(camera);
            selectionChanged();
        } else if (!m_settings.isLocked()) { // the keys for a channel number still work
            m_grid->setCamera(m_grid->selected(), camera);
        }
    });
    connect(m_devices, &DevicePanel::fillRequested, this, [this](const QList<Camera> &cameras) {
        if (isPlayback())
            m_playback->fill(cameras);
        else
            m_grid->fill(cameras);
    });
    connect(m_devices, &DevicePanel::deviceChanged, this, [this](const Device &device) {
        const auto account = m_devices->account(device);
        if (!account)
            return;
        updateOtherScenes([&](GridContent &content) {
            return content.updateDevice(account->device, account->channels);
        });
        m_ptz->refreshDevice(device);
        m_motion->refreshDevice(device);
        m_grid->refreshDevice(device);
        m_playback->refreshDevice(device);
        updatePtz();
    });
    connect(m_devices, &DevicePanel::deviceReplaced, this,
            [this](const Device &before, const Device &now) {
        updateOtherScenes([&](GridContent &content) { return content.replaceDevice(before, now); });
        m_ptz->refreshDevice(before);
        m_grid->replaceDevice(before, now);
        m_playback->replaceDevice(before, now);
    });
    connect(m_devices, &DevicePanel::deviceRemoved, this, [this](const Device &device) {
        updateOtherScenes([&](GridContent &content) { return content.removeDevice(device); });
        m_grid->removeDevice(device);
        m_playback->removeDevice(device);
        m_ptz->refreshDevice(device);
    });
    // Without the panel its messages would go unnoticed.
    connect(m_devices, &DevicePanel::messageShown, this, [this](const QString &text) {
        if (!m_devices->isVisible())
            showNotice(text);
    });

    connect(m_grid, &GridView::selectionChanged, this, &MainWindow::selectionChanged);
    connect(m_grid, &GridView::selectedStateChanged, this, &MainWindow::updateState);
    connect(m_grid, &GridView::activated, this, &MainWindow::toggleEnlarged);
    connect(m_grid, &GridView::menuRequested, this, &MainWindow::showTileMenu);
    connect(m_grid, &GridView::loginRejected, m_devices, &DevicePanel::rejectLogin);
    connect(m_ptz, &PtzPanel::loginRejected, m_devices, &DevicePanel::rejectLogin);
    connect(m_ptz, &PtzPanel::used, this, &MainWindow::restartCountdown);
    connect(m_ptz, &PtzPanel::speedChanged, this, [this](int percent) {
        m_settings.ptzSpeed = percent;
        saveSettings();
    });
    connect(m_playback, &PlaybackView::stateChanged, this, &MainWindow::updateState);
    connect(m_playback, &PlaybackView::selectionChanged, this, &MainWindow::selectionChanged);
    connect(m_playback, &PlaybackView::activated, this, &MainWindow::toggleEnlarged);
    connect(m_playback, &PlaybackView::exportRequested, m_exports, &ExportList::add);
    connect(m_exports, &ExportList::loginRejected, m_devices, &DevicePanel::rejectLogin);
    connect(m_exports, &ExportList::messageShown, this, [this](const QString &text) {
        if (!m_exports->isVisible())
            showNotice(text);
    });
    connect(m_playback, &PlaybackView::loginRejected, m_devices, &DevicePanel::rejectLogin);
    connect(m_grid, &GridView::contentChanged, this, [this] {
        m_scenes.scenes[m_scenes.current].content = m_grid->content();
        restartCountdown();
        saveScenes();
    });

    connect(m_sceneBar, &SceneBar::sceneChosen, this, [this](int index) { showScene(index, true); });
    connect(m_sceneBar, &SceneBar::sceneMoved, this, &MainWindow::moveScene);
    connect(m_sceneBar, &SceneBar::addRequested, this,
            [this] { addScene({.layout = m_grid->layoutKind()}); });
    connect(m_sceneBar, &SceneBar::duplicateRequested, this,
            [this](int index) { addScene(m_scenes.scenes.at(index).content); });
    connect(m_sceneBar, &SceneBar::renameRequested, this, &MainWindow::renameScene);
    connect(m_sceneBar, &SceneBar::removeRequested, this, &MainWindow::removeScene);
    connect(m_sceneBar, &SceneBar::intervalChanged, this, [this](int seconds) {
        setCycleInterval(seconds);
        saveSettings();
    });
    connect(&m_cycleTimer, &QTimer::timeout, this, &MainWindow::cycleTick);
}

void MainWindow::createActions()
{
    const auto add = [this](const QString &text, const QString &toolTip, const QKeySequence &key) {
        auto *action = new QAction(text, this);
        action->setToolTip(toolTip);
        action->setShortcut(key);
        action->setAutoRepeat(false);
        // Registered on the window, so shortcuts keep working while the toolbar is hidden.
        addAction(action);
        return action;
    };

    m_showDevices = add(tr("Geräteliste"), tr("Geräteliste ein- und ausblenden (G)"), Qt::Key_G);
    m_showDevices->setIcon(Theme::icon(Glyph::Menu));
    m_showDevices->setCheckable(true);
    m_showDevices->setChecked(m_settings.showDevices);
    connect(m_showDevices, &QAction::toggled, this, [this](bool on) {
        m_settings.showDevices = on;
        updateDevicesVisible();
        activeArea()->setFocus();
        saveSettings();
    });

    auto *modes = new QActionGroup(this);
    m_showLive = add(tr("Live"), tr("Livebilder (L)"), Qt::Key_L);
    m_showPlayback = add(tr("Wiedergabe"), tr("Aufzeichnungen vom Rekorder ansehen (W)"), Qt::Key_W);
    for (QAction *action : {m_showLive, m_showPlayback}) {
        action->setCheckable(true);
        modes->addAction(action);
    }
    m_showLive->setChecked(true);
    connect(m_showPlayback, &QAction::toggled, this, &MainWindow::setPlayback);
    m_showRecordings = new QAction(tr("Aufzeichnungen ansehen"), this);
    connect(m_showRecordings, &QAction::triggered, this, [this] {
        const auto camera = m_grid->selectedCamera();
        m_showPlayback->setChecked(true);
        if (camera)
            m_playback->showCamera(*camera);
    });

    m_layouts = new QActionGroup(this);
    const std::pair<GridLayout, QString> layouts[] = {
        {GridLayout::Single, tr("1×1")}, {GridLayout::Four, tr("2×2")},
        {GridLayout::Nine, tr("3×3")},   {GridLayout::Sixteen, tr("4×4")},
        {GridLayout::OnePlusSeven, tr("1+7")}, {GridLayout::OnePlusFive, tr("1+5")},
    };
    int number = 1;
    for (const auto &[layout, title] : layouts) {
        QAction *action = add(title, tr("Raster %1 (Strg+%2)").arg(title).arg(number),
                              Qt::CTRL | Qt::Key(Qt::Key_0 + number));
        ++number;
        action->setCheckable(true);
        action->setData(int(layout));
        m_layouts->addAction(action);
        connect(action, &QAction::triggered, this, [this, layout] {
            if (!isPlayback())
                return m_grid->setLayout(layout);
            QList<Camera> suggestions;
            for (const auto &camera : m_grid->content().cameras) {
                if (camera)
                    suggestions.append(*camera);
            }
            m_playback->setLayout(layout, suggestions);
        });
    }

    m_previous = add(tr("Vorherige Kamera"), tr("Vorherige Kamera im gewählten Feld (Bild auf)"),
                     Qt::Key_PageUp);
    m_previous->setIcon(Theme::icon(Glyph::Left));
    connect(m_previous, &QAction::triggered, this, [this] { m_devices->step(-1); });
    m_next = add(tr("Nächste Kamera"), tr("Nächste Kamera im gewählten Feld (Bild ab)"),
                 Qt::Key_PageDown);
    m_next->setIcon(Theme::icon(Glyph::Right));
    connect(m_next, &QAction::triggered, this, [this] { m_devices->step(+1); });

    for (int digit = 0; digit <= 9; ++digit) {
        auto *shortcut = new QShortcut(Qt::Key(Qt::Key_0 + digit), this);
        shortcut->setAutoRepeat(false);
        connect(shortcut, &QShortcut::activated, this,
                [this, digit] { m_devices->enterDigit(digit); });
    }

    m_subStream = add(tr("Substream"), tr("Kleineres Bild mit weniger Datenverkehr (S)"), Qt::Key_S);
    m_subStream->setCheckable(true);
    connect(m_subStream, &QAction::triggered, m_grid, &GridView::setSubStream);

    m_sound = add(tr("Ton"), tr("Ton des gewählten Feldes (M)"), Qt::Key_M);
    m_sound->setIcon(Theme::icon(Glyph::Mute, Glyph::Volume));
    m_sound->setCheckable(true);
    connect(m_sound, &QAction::toggled, this, &MainWindow::updateSound);

    m_screenshot = add(tr("Screenshot der gewählten Kamera"), {}, Qt::Key_B);
    connect(m_screenshot, &QAction::triggered, this, [this] { takeScreenshots(false); });
    m_screenshotOfAll = add(tr("Screenshot aller sichtbaren Kameras"), {}, Qt::SHIFT | Qt::Key_B);
    connect(m_screenshotOfAll, &QAction::triggered, this, [this] { takeScreenshots(true); });
    m_openScreenshots = new QAction(tr("Ordner mit den Screenshots öffnen"), this);
    connect(m_openScreenshots, &QAction::triggered, this, [] {
        QDir().mkpath(Screenshot::defaultFolder());
        QDesktopServices::openUrl(QUrl::fromLocalFile(Screenshot::defaultFolder()));
    });

    m_fullScreen = add(tr("Vollbild"), tr("Vollbild (F), Esc zurück"), {});
    m_fullScreen->setIcon(Theme::icon(Glyph::FullScreen));
    m_fullScreen->setCheckable(true);
    m_fullScreen->setShortcuts({Qt::Key_F, Qt::Key_F11});
    connect(m_fullScreen, &QAction::toggled, this, &MainWindow::setFullScreen);

    m_editSettings = add({}, {}, Qt::CTRL | Qt::Key_Comma); // see updateLock()
    connect(m_editSettings, &QAction::triggered, this, &MainWindow::editSettings);

    m_reconnect = add(tr("Neu verbinden"), {}, Qt::Key_F5);
    m_reconnect->setIcon(Theme::icon(Glyph::Refresh));
    connect(m_reconnect, &QAction::triggered, m_grid, &GridView::reconnect);
    m_search = add(tr("Geräte suchen"), {}, Qt::CTRL | Qt::Key_F);
    connect(m_search, &QAction::triggered, m_devices, &DevicePanel::search);
    m_add = add(tr("Gerät hinzufügen"), {}, Qt::CTRL | Qt::Key_N);
    connect(m_add, &QAction::triggered, m_devices, &DevicePanel::addDevice);

    m_cycle = add(tr("Szenen automatisch wechseln"), {}, Qt::Key_A);
    m_cycle->setCheckable(true);
    m_cycle->setChecked(m_settings.cycleScenes);
    connect(m_cycle, &QAction::toggled, this, [this](bool on) {
        setCycling(on);
        saveSettings();
        if (m_fullScreen->isChecked())
            showNotice(on ? tr("Automatischer Szenenwechsel an") : tr("Automatischer Szenenwechsel aus"));
    });
    m_previousScene = add(tr("Vorherige Szene"), {}, Qt::CTRL | Qt::Key_PageUp);
    m_previousScene->setShortcuts({Qt::CTRL | Qt::Key_PageUp, Qt::CTRL | Qt::SHIFT | Qt::Key_Tab});
    connect(m_previousScene, &QAction::triggered, this, [this] { stepScene(-1, true); });
    m_nextScene = add(tr("Nächste Szene"), {}, Qt::CTRL | Qt::Key_PageDown);
    m_nextScene->setShortcuts({Qt::CTRL | Qt::Key_PageDown, Qt::CTRL | Qt::Key_Tab});
    connect(m_nextScene, &QAction::triggered, this, [this] { stepScene(+1, true); });

    m_clear = new QAction(tr("Feld leeren (Entf)"), this);
    connect(m_clear, &QAction::triggered, this,
            [this] { m_grid->setCamera(m_grid->selected(), std::nullopt); });

    auto *leave = new QShortcut(Qt::Key_Escape, this);
    connect(leave, &QShortcut::activated, this, &MainWindow::leaveFullScreen);
}

void MainWindow::createToolBar()
{
    m_bar->setMovable(false);
    m_bar->toggleViewAction()->setEnabled(false);
    m_bar->setContextMenuPolicy(Qt::PreventContextMenu);
    m_bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_bar->setIconSize(Theme::iconSize);
    addToolBar(m_bar);

    m_stateDot->setFixedSize(10, 10);
    m_title->setObjectName(QStringLiteral("title"));
    m_title->setTextFormat(Qt::PlainText);
    // Takes the free space and is cut off if there is none.
    constexpr auto freeSpace = QSizePolicy::ExpandFlag | QSizePolicy::GrowFlag | QSizePolicy::ShrinkFlag
        | QSizePolicy::IgnoreFlag; // whatever the length of the text
    m_title->setSizePolicy(static_cast<QSizePolicy::Policy>(freeSpace), QSizePolicy::Preferred);
    m_title->setMinimumWidth(80);
    auto *spacer = new QWidget(this);
    spacer->setFixedWidth(4);

    m_bar->addAction(m_showDevices);
    m_bar->addActions({m_showLive, m_showPlayback});
    m_bar->addWidget(spacer);
    m_bar->addWidget(m_stateDot);
    m_bar->addWidget(m_title);
    m_bar->addActions(m_layouts->actions());
    m_bar->addSeparator();
    m_bar->addActions({m_previous, m_next, m_subStream, m_sound});
    auto *screenshots = new QToolButton(this);
    screenshots->setObjectName(QStringLiteral("screenshots"));
    screenshots->setIcon(Theme::icon(Glyph::Camera));
    screenshots->setToolTip(tr("Screenshot (B), von allen sichtbaren Kameras (Umschalt+B)"));
    screenshots->setAccessibleName(tr("Screenshot"));
    screenshots->setFocusPolicy(Qt::NoFocus);
    screenshots->setPopupMode(QToolButton::InstantPopup);
    auto *choices = new QMenu(screenshots);
    choices->addActions({m_screenshot, m_screenshotOfAll});
    choices->addSeparator();
    choices->addAction(m_openScreenshots);
    screenshots->setMenu(choices);
    m_bar->addWidget(screenshots);
    m_bar->addActions({m_fullScreen, m_editSettings});
    for (QAction *action : {m_showDevices, m_previous, m_next}) {
        if (auto *button = qobject_cast<QToolButton *>(m_bar->widgetForAction(action)))
            button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    }
    // Everything has to fit into a window of the usual size.
    for (QAction *action : m_layouts->actions() + QList<QAction *>{m_previous, m_next})
        m_bar->widgetForAction(action)->setObjectName(QStringLiteral("narrow"));
}

void MainWindow::takeScreenshots(bool all)
{
    QList<Screenshot::Picture> pictures;
    const bool playback = isPlayback();
    const int selected = playback ? m_playback->selected() : m_grid->selected();
    const int tiles = tileCount(playback ? m_playback->layoutKind() : m_grid->layoutKind());
    const bool single = !all || (playback ? m_playback->isEnlarged() : m_grid->isEnlarged());
    for (int i = 0; i < tiles; ++i) {
        const auto camera = playback ? m_playback->camera(i) : m_grid->shownCamera(i);
        LiveView *view = playback ? m_playback->view(i) : m_grid->view(i);
        if ((single && i != selected) || !camera || !view->hasPicture())
            continue;
        Screenshot::Picture picture{view, *camera,
                                    playback ? m_playback->player().position()
                                             : QDateTime::currentDateTime()};
        // A running stream proves that the login works.
        if (!playback && view->player().state() == VlcPlayer::State::Playing)
            picture.access = accessLookup(m_devices)(camera->device);
        pictures.append(picture);
    }
    if (pictures.isEmpty())
        return showNotice(tr("Für einen Screenshot fehlt das Bild"));
    auto *screenshot = new Screenshot(pictures, Screenshot::defaultFolder(), this);
    connect(screenshot, &Screenshot::finished, this, [this](const QStringList &files, int failed) {
        if (failed > 0)
            showNotice(tr("%1 von %2 Screenshots nicht gespeichert").arg(failed).arg(files.size() + failed));
        else if (files.size() == 1)
            showNotice(tr("Screenshot gespeichert"));
        else
            showNotice(tr("%1 Screenshots gespeichert").arg(files.size()));
    });
    screenshot->start();
}

void MainWindow::showNotice(const QString &text)
{
    if (!text.isEmpty())
        activeView()->showBanner(text);
}

void MainWindow::showScene(int index, bool byUser)
{
    if (index < 0 || index >= m_scenes.scenes.size())
        return;
    if (m_grid->isEnlarged())
        leaveFullScreen();
    m_scenes.current = index;
    const Scene &scene = m_scenes.scenes.at(index);
    m_grid->setContent(scene.content, otherScenes());
    for (QAction *action : m_layouts->actions())
        action->setChecked(action->data().toInt() == int(scene.content.layout));
    updateSceneBar();
    restartCountdown();
    if (!byUser)
        return;
    if (m_fullScreen->isChecked())
        showNotice(scene.name);
    if (!m_settings.isLocked())
        saveScenes(); // the automatic change would write to the disk all day long
}

void MainWindow::stepScene(int direction, bool byUser)
{
    const int count = int(m_scenes.scenes.size());
    if (count > 1)
        showScene((m_scenes.current + direction + count) % count, byUser);
}

void MainWindow::addScene(const GridContent &content)
{
    m_scenes.scenes.append({m_scenes.freeName(), content});
    showScene(int(m_scenes.scenes.size()) - 1, true);
}

void MainWindow::renameScene(int index)
{
    auto *dialog = new QInputDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(tr("Szene umbenennen"));
    dialog->setLabelText(tr("Name der Szene"));
    dialog->setTextValue(m_scenes.scenes.at(index).name);
    dialog->setOkButtonText(tr("Übernehmen"));
    dialog->setCancelButtonText(tr("Abbrechen"));
    connect(dialog, &QInputDialog::textValueSelected, this, [this, index](const QString &text) {
        const QString name = text.simplified().left(40);
        if (name.isEmpty())
            return;
        m_scenes.scenes[index].name = name;
        updateSceneBar();
        saveScenes();
    });
    dialog->open();
}

void MainWindow::removeScene(int index)
{
    auto *question = new QMessageBox(
        QMessageBox::Question, tr("Szene löschen"),
        tr("Szene „%1“ löschen? Die Geräte bleiben erhalten.").arg(m_scenes.scenes.at(index).name),
        QMessageBox::Yes | QMessageBox::Cancel, this);
    question->button(QMessageBox::Yes)->setText(tr("Löschen"));
    question->button(QMessageBox::Cancel)->setText(tr("Abbrechen"));
    question->setAttribute(Qt::WA_DeleteOnClose);
    connect(question, &QMessageBox::accepted, this, [this, index] {
        if (m_scenes.scenes.size() < 2)
            return;
        m_scenes.scenes.removeAt(index);
        const int current = m_scenes.current;
        if (index == current) {
            showScene(std::min(index, int(m_scenes.scenes.size()) - 1), true);
        } else {
            m_scenes.current = index < current ? current - 1 : current;
            m_grid->setBackground(otherScenes());
            updateSceneBar();
            saveScenes();
        }
    });
    question->open();
}

// The tab bar has already moved the tab; the visible scene stays the same.
void MainWindow::moveScene(int from, int to)
{
    m_scenes.scenes.move(from, to);
    int &current = m_scenes.current;
    if (current == from)
        current = to;
    else if (from < current && to >= current)
        --current;
    else if (from > current && to <= current)
        ++current;
    m_grid->setBackground(otherScenes());
    saveScenes();
}

// In the order in which they would follow.
QList<GridContent> MainWindow::otherScenes() const
{
    QList<GridContent> result;
    const int count = int(m_scenes.scenes.size());
    for (int i = 1; m_settings.keepConnected && i < count; ++i)
        result.append(m_scenes.scenes.at((m_scenes.current + i) % count).content);
    return result;
}

void MainWindow::updateSceneBar()
{
    QStringList names;
    for (const Scene &scene : std::as_const(m_scenes.scenes))
        names.append(scene.name);
    m_sceneBar->setScenes(names, m_scenes.current);
}

void MainWindow::saveScenes()
{
    if (!m_store.save(m_scenes))
        showNotice(tr("Die Szenen konnten nicht gespeichert werden: %1").arg(m_store.path()));
}

// The current scene is changed through the grid.
void MainWindow::updateOtherScenes(const std::function<bool(GridContent &)> &change)
{
    bool changed = false;
    for (int i = 0; i < m_scenes.scenes.size(); ++i) {
        if (i != m_scenes.current && change(m_scenes.scenes[i].content))
            changed = true;
    }
    if (changed) {
        m_grid->setBackground(otherScenes());
        saveScenes();
    }
}

void MainWindow::setCycling(bool on)
{
    m_settings.cycleScenes = on;
    if (on)
        m_cycleTimer.start();
    else
        m_cycleTimer.stop();
    restartCountdown();
}

void MainWindow::setCycleInterval(int seconds)
{
    m_settings.cycleInterval = seconds;
    m_sceneBar->setInterval(seconds);
    restartCountdown();
}

void MainWindow::restartCountdown()
{
    m_secondsLeft = m_settings.cycleInterval;
    const bool cycling = m_settings.cycleScenes && m_scenes.scenes.size() > 1;
    m_sceneBar->setCountdown(cycling ? tr("noch %1 s").arg(m_secondsLeft) : QString());
}

void MainWindow::cycleTick()
{
    if (m_scenes.scenes.size() < 2)
        return;
    // Do not take the scene away from under the user's hands.
    if (isPlayback() || m_grid->isEnlarged() || m_grid->isZoomed() || isMinimized()
        || QApplication::activeModalWidget()
        || QApplication::activePopupWidget() || QApplication::mouseButtons() != Qt::NoButton) {
        m_sceneBar->setCountdown(tr("angehalten"));
        return;
    }
    if (--m_secondsLeft <= 0)
        stepScene(+1, false);
    else
        m_sceneBar->setCountdown(tr("noch %1 s").arg(m_secondsLeft));
}

// While the program is locked this is the way to unlock it.
void MainWindow::editSettings()
{
    if (m_settings.isLocked())
        return askToUnlock();
    auto *dialog = new SettingsDialog(m_settings, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog] { applySettings(dialog->settings()); });
    connect(dialog, &SettingsDialog::backupRequested, this, [this, dialog] {
        auto *backup = new BackupDialog(dialog);
        backup->setAttribute(Qt::WA_DeleteOnClose);
        connect(backup, &BackupDialog::saved, this, [this](const QString &file) {
            showNotice(tr("Gesichert: %1").arg(QFileInfo(file).fileName()));
        });
        backup->open();
    });
    connect(dialog, &SettingsDialog::restoreRequested, this, [this, dialog] { chooseBackup(dialog); });
    connect(dialog, &SettingsDialog::lockRequested, this, [this, dialog] { askToLock(dialog); });
    dialog->open();
}

void MainWindow::askToLock(SettingsDialog *settings)
{
    auto *dialog = new LockDialog(LockDialog::Purpose::Lock, m_settings.lock, settings);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog, settings] {
        settings->accept(); // what has been changed there counts
        m_settings.lock = dialog->lock();
        m_settings.locked = true;
        saveScenes(); // comes back with the scene that is visible now
        saveSettings();
        updateLock();
        showNotice(tr("Gesperrt"));
    });
    dialog->open();
}

void MainWindow::askToUnlock()
{
    auto *dialog = new LockDialog(LockDialog::Purpose::Unlock, m_settings.lock, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this] {
        m_settings.locked = false;
        saveSettings();
        updateLock();
        showNotice(tr("Entsperrt"));
    });
    dialog->open();
}

void MainWindow::updateLock()
{
    const bool locked = m_settings.isLocked();
    m_editSettings->setText(locked ? tr("Entsperren") : tr("Einstellungen"));
    m_editSettings->setToolTip(locked ? tr("Entsperren, um etwas zu ändern (Strg+Komma)")
                                      : tr("Einstellungen (Strg+Komma)"));
    m_editSettings->setIcon(Theme::icon(locked ? Glyph::Lock : Glyph::Settings));
    m_devices->setEditable(!locked);
    m_grid->setEditable(!locked);
    m_sceneBar->setEditable(!locked);
    updateActions();
    updateDevicesVisible();
    updatePtz();
    activeArea()->setFocus();
}

// While locked it is only needed to choose what to play, and then it has to be there.
void MainWindow::updateDevicesVisible()
{
    const bool wanted = m_settings.isLocked() ? isPlayback() : m_settings.showDevices;
    m_devices->setVisible(wanted && !m_fullScreen->isChecked());
}

void MainWindow::chooseBackup(SettingsDialog *settings)
{
    const QString file = QFileDialog::getOpenFileName(
        settings, tr("Sicherung öffnen"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation), tr("Sicherung (*.hikview)"));
    if (!file.isEmpty())
        askToRestore(file, settings);
}

void MainWindow::askToRestore(const QString &file, SettingsDialog *settings)
{
    const auto refuse = [settings](const QString &text) {
        auto *message = new QMessageBox(QMessageBox::Warning, tr("Wiederherstellen"), text,
                                        QMessageBox::Ok, settings);
        message->setAttribute(Qt::WA_DeleteOnClose);
        message->open();
    };
    if (m_exports->isBusy())
        return refuse(tr("Es läuft noch ein Export. Bitte warten, bis er fertig ist."));
    Backup backup;
    if (backup.open(file) != Backup::Result::Ok)
        return refuse(tr("Das ist keine lesbare Sicherung von HikView-PC."));
    auto *dialog = new BackupDialog(backup, settings);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    // Without closing the window, which would save its own settings over the restored ones.
    connect(dialog, &BackupDialog::restored, this, [] { QApplication::exit(restartCode); });
    dialog->open();
}

void MainWindow::applySettings(const Settings &settings)
{
    if (settings.design != m_settings.design || settings.accent != m_settings.accent)
        Theme::apply(settings.design, settings.accent);
    m_settings.design = settings.design;
    m_settings.accent = settings.accent;
    m_settings.language = settings.language;
    m_settings.showPtz = settings.showPtz;
    updatePtz();
    m_settings.showMotion = settings.showMotion;
    updateMotion();
    m_grid->updateMotion();
    m_settings.keepAwake = settings.keepAwake;
    updateAwake();
    m_settings.startFullScreen = settings.startFullScreen;
    setCycleInterval(settings.cycleInterval);
    m_cycle->setChecked(settings.cycleScenes);
    m_showDevices->setChecked(settings.showDevices);
    if (settings.keepConnected != m_settings.keepConnected) {
        m_settings.keepConnected = settings.keepConnected;
        m_grid->setSuspended(isPlayback() && !m_settings.keepConnected);
        m_grid->setBackground(otherScenes());
    }
    saveSettings();
}

void MainWindow::saveSettings()
{
    if (!m_settings.save())
        showNotice(tr("Die Einstellungen konnten nicht gespeichert werden: %1")
                       .arg(Settings::defaultPath()));
}

void MainWindow::showTileMenu(const QPoint &globalPosition)
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    const bool locked = m_settings.isLocked();
    QMenu *choose = menu->addMenu(tr("Kamera wählen"));
    choose->menuAction()->setVisible(!locked);
    const auto current = m_grid->selectedCamera();
    const auto accounts = m_devices->accounts();
    for (const DevicePanel::Account &account : accounts) {
        const QString title = account.device.displayName() + QStringLiteral("  ") + account.device.host;
        QMenu *target = account.channels.size() > 1 ? choose->addMenu(title) : choose;
        for (const Channel &channel : account.channels) {
            const Camera camera{account.device, channel.number, channel.name};
            QAction *action = target->addAction(
                account.channels.size() > 1
                    ? QStringLiteral("%1  %2").arg(channel.number).arg(channel.name)
                    : title);
            action->setCheckable(true);
            action->setChecked(current && current->isSameAs(camera));
            connect(action, &QAction::triggered, this,
                    [this, camera] { m_grid->setCamera(m_grid->selected(), camera); });
        }
    }
    choose->setEnabled(!choose->isEmpty());
    menu->addActions({m_showRecordings, m_previous, m_next, m_clear});
    menu->addSeparator();
    QMenu *scenes = menu->addMenu(tr("Szene"));
    for (int i = 0; i < m_scenes.scenes.size(); ++i) {
        QAction *action = scenes->addAction(
            QString(m_scenes.scenes.at(i).name).replace(u'&', QStringLiteral("&&")));
        action->setCheckable(true);
        action->setChecked(i == m_scenes.current);
        connect(action, &QAction::triggered, this, [this, i] { showScene(i, true); });
    }
    scenes->addSeparator();
    scenes->addActions({m_previousScene, m_nextScene, m_cycle});
    QMenu *layouts = menu->addMenu(tr("Raster"));
    layouts->addActions(m_layouts->actions());
    layouts->menuAction()->setVisible(!locked);
    menu->addActions({m_subStream, m_sound, m_reconnect, m_fullScreen});
    menu->addSeparator();
    menu->addActions({m_screenshot, m_screenshotOfAll});
    menu->addSeparator();
    menu->addAction(m_editSettings);
    menu->popup(globalPosition);
}

// Double click: the camera fills the screen, and the next double click brings back the grid.
void MainWindow::toggleEnlarged()
{
    if (isPlayback()) {
        if (m_playback->isEnlarged()) {
            leaveFullScreen();
        } else if (m_playback->layoutKind() == GridLayout::Single) {
            m_fullScreen->toggle();
        } else if (m_playback->camera()) {
            m_playback->setEnlarged(true);
            m_fullScreenByEnlarging = !m_fullScreen->isChecked();
            m_fullScreen->setChecked(true);
        }
        return;
    }
    if (m_grid->layoutKind() == GridLayout::Single) {
        m_fullScreen->toggle();
    } else if (m_grid->isEnlarged()) {
        leaveFullScreen();
    } else if (m_grid->selectedCamera()) {
        m_grid->setEnlarged(true);
        m_fullScreenByEnlarging = !m_fullScreen->isChecked();
        m_fullScreen->setChecked(true);
    }
}

void MainWindow::leaveFullScreen()
{
    if (m_grid->isEnlarged() || m_playback->isEnlarged()) {
        m_grid->setEnlarged(false);
        m_playback->setEnlarged(false);
        if (m_fullScreenByEnlarging)
            m_fullScreen->setChecked(false);
    } else {
        m_fullScreen->setChecked(false);
    }
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    // The design has changed.
    if (event->type() == QEvent::PaletteChange && m_sceneBar) {
        m_grid->setDark(m_fullScreen->isChecked());
        updateState();
    }
}

void MainWindow::setFullScreen(bool on)
{
    updateDevicesVisible();
    m_bar->setVisible(!on);
    m_sceneBar->setVisible(!on && !isPlayback());
    m_grid->setDark(on);
    m_cursorHider.setActive(on);
    if (on) {
        m_placeBefore = saveGeometry();
        m_wasMaximized = isMaximized();
        if (m_wasMaximized) {
            const RECT place = placementOf(reinterpret_cast<HWND>(winId())).rcNormalPosition;
            m_normalPlace.setCoords(place.left, place.top, place.right, place.bottom);
        }
        activeArea()->setFocus();
        showFullScreen();
    } else {
        m_fullScreenByEnlarging = false;
        m_grid->setEnlarged(false);
        m_playback->setEnlarged(false);
        if (m_wasMaximized)
            maximizeFromFullScreen();
        else
            showNormal();
    }
}

// Qt gives the window its normal size first and maximizes it after that, which flickers. Here it
// keeps the size of the screen until it is maximized.
void MainWindow::maximizeFromFullScreen()
{
    const auto window = reinterpret_cast<HWND>(winId());
    const auto setAnimated = [window](bool on) {
        const BOOL disabled = !on;
        DwmSetWindowAttribute(window, DWMWA_TRANSITIONS_FORCEDISABLED, &disabled, sizeof(disabled));
    };
    setAnimated(false);
    m_skipNormalSize = true;
    showMaximized();
    m_skipNormalSize = false;
    setAnimated(true);

    // Windows now takes the size of the screen for the normal one.
    WINDOWPLACEMENT placement = placementOf(window);
    placement.rcNormalPosition = {m_normalPlace.left(), m_normalPlace.top(),
                                  m_normalPlace.right(), m_normalPlace.bottom()};
    SetWindowPlacement(window, &placement);
}

bool MainWindow::isVideoVisible() const
{
    if (isMinimized() || !isVisible())
        return false;
    if (!isPlayback())
        return m_grid->streamCount().visible > 0;
    for (int i = 0; i < tileCount(m_playback->layoutKind()); ++i) {
        if (m_playback->view(i)->player().state() == VlcPlayer::State::Playing)
            return true;
    }
    return false;
}

void MainWindow::updateAwake() { m_keepAwake.set(m_settings.keepAwake && isVideoVisible()); }

// The program was started again.
void MainWindow::showAgain()
{
    if (isMinimized())
        ShowWindow(reinterpret_cast<HWND>(winId()), SW_RESTORE); // full screen or maximized as before
    raise();
    activateWindow();
    SingleInstance::answer();
}

bool MainWindow::nativeEvent(const QByteArray &type, void *message, qintptr *result)
{
    const auto *msg = static_cast<MSG *>(message);
    if (msg->message == SingleInstance::request() && isVisible())
        QMetaObject::invokeMethod(this, &MainWindow::showAgain, Qt::QueuedConnection);
    // The screen saver does not follow KeepAwake everywhere.
    if (msg->message == WM_SYSCOMMAND && (msg->wParam & 0xFFF0) == SC_SCREENSAVE && m_keepAwake.isOn()) {
        *result = 0;
        return true;
    }
    if (m_skipNormalSize && msg->message == WM_WINDOWPOSCHANGING && !IsZoomed(msg->hwnd))
        reinterpret_cast<WINDOWPOS *>(msg->lParam)->flags |= SWP_NOMOVE | SWP_NOSIZE;
    return QMainWindow::nativeEvent(type, message, result);
}

void MainWindow::selectionChanged()
{
    m_devices->setCurrentCamera(isPlayback() ? m_playback->camera() : m_grid->selectedCamera());
    m_subStream->setChecked(m_grid->usesSubStream());
    restartCountdown();
    updateState();
}

void MainWindow::updateState()
{
    const auto camera = isPlayback() ? m_playback->camera() : m_grid->selectedCamera();
    const QString title = camera ? camera->title() : QString();
    setWindowTitle(title.isEmpty() ? QStringLiteral("HikView-PC")
                                   : title + QStringLiteral(" – HikView-PC"));
    LiveView *view = activeView();
    const auto state = view->player().state();
    const QColor color = !camera                             ? Theme::colors().strongBorder
        : state == VlcPlayer::State::Playing                 ? QColor::fromRgba(Theme::good)
        : view->player().error() != VlcPlayer::Error::None ? QColor::fromRgba(Theme::bad)
                                                             : QColor::fromRgba(Theme::busy);
    m_stateDot->setStyleSheet(QStringLiteral("background: %1; border-radius: 5px")
                                  .arg(color.name()));
    m_title->setText(title.isEmpty() ? QStringLiteral("HikView-PC")
                                      : title + QStringLiteral("  ·  ")
                                            + (isPlayback() ? tr("Aufzeichnung")
                                                            : m_grid->qualityText(m_grid->selected())));
    m_title->setToolTip(camera ? view->statusText() : QString());
    updatePtz();
}

void MainWindow::updatePtz()
{
    const auto camera = m_grid->selectedCamera();
    if (isPlayback() || !m_settings.showPtz || m_settings.isLocked() || !camera) {
        m_ptz->setCamera(std::nullopt);
        return;
    }
    // A picture proves that the login works. After that the camera stays steerable, even if the
    // picture stops for a moment.
    const bool playing = activeView()->player().state() == VlcPlayer::State::Playing;
    if (playing || !m_ptz->isFor(*camera))
        m_ptz->setCamera(playing ? camera : std::nullopt);
}

// A device is asked once its picture proves that the login works, and as long as it is used.
void MainWindow::updateMotion()
{
    QList<Device> devices;
    if (m_settings.showMotion) {
        for (const auto &used : m_grid->usedDevices()) {
            if (used.playing || m_motion->isWatching(used.device))
                devices.append(used.device);
        }
    }
    m_motion->setDevices(devices);
}

bool MainWindow::isPlayback() const { return m_showPlayback->isChecked(); }

LiveView *MainWindow::activeView() const
{
    return isPlayback() ? m_playback->view() : m_grid->view(m_grid->selected());
}

void MainWindow::setPlayback(bool on)
{
    // Leave an enlarged tile first, its picture is about to disappear.
    if (m_grid->isEnlarged() || m_playback->isEnlarged())
        leaveFullScreen();
    const auto camera = m_grid->selectedCamera();
    m_grid->setVisible(!on);
    m_playback->setVisible(on);
    m_sceneBar->setVisible(!on && !m_fullScreen->isChecked());
    m_grid->setSuspended(on && !m_settings.keepConnected);
    m_playback->setActive(on);
    // A grid the user has put together stays as it is.
    if (on && camera && (m_playback->layoutKind() == GridLayout::Single || !m_playback->camera()))
        m_playback->showCamera(*camera);
    updateActions();
    updateDevicesVisible();
    m_devices->setCurrentCamera(on ? m_playback->camera() : camera);
    updateSound();
    updateState();
    activeArea()->setFocus();
}

void MainWindow::updateSound()
{
    m_grid->setSound(m_sound->isChecked() && !isPlayback());
    m_playback->setSound(m_sound->isChecked() && isPlayback());
}

QWidget *MainWindow::activeArea() const
{
    if (isPlayback())
        return m_playback;
    return m_grid;
}

void MainWindow::updateActions()
{
    const auto offer = [](std::initializer_list<QAction *> actions, bool on) {
        for (QAction *action : actions) {
            action->setEnabled(on);
            action->setVisible(on);
        }
    };
    const bool live = !isPlayback();
    const bool locked = m_settings.isLocked();
    offer({m_reconnect, m_previousScene, m_nextScene}, live);
    offer({m_subStream, m_cycle, m_clear}, live && !locked);
    offer({m_previous, m_next}, !live || !locked); // in playback this is not saved
    offer({m_showDevices, m_search, m_add}, !locked);
    updateLayoutActions();
}

// Recorders can hardly play more than nine recordings at once, so there are fewer grids.
void MainWindow::updateLayoutActions()
{
    const GridLayout current = isPlayback() ? m_playback->layoutKind() : m_grid->layoutKind();
    for (QAction *action : m_layouts->actions()) {
        const auto layout = GridLayout(action->data().toInt());
        const bool offered = isPlayback() ? layout == GridLayout::Single || layout == GridLayout::Four
                                                || layout == GridLayout::Nine
                                          : !m_settings.isLocked();
        action->setEnabled(offered);
        action->setVisible(offered);
        action->setChecked(layout == current);
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_exports->isBusy()
        && QMessageBox::question(this, tr("Export läuft"),
                                 tr("Eine Aufzeichnung wird noch gespeichert. Trotzdem beenden?\n"
                                    "Die unfertige Datei wird dann gelöscht."))
            != QMessageBox::Yes) {
        event->ignore();
        return;
    }
    // Full screen has a setting of its own.
    m_settings.window = m_fullScreen->isChecked() ? m_placeBefore : saveGeometry();
    m_settings.splitter = m_splitter->saveState();
    m_settings.save();
    QMainWindow::closeEvent(event);
}
