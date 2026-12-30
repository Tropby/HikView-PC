#include "ui/DevicePanel.h"

#include "storage/Json.h"
#include "ui/DeviceDialog.h"
#include "ui/GridView.h"
#include "ui/LoginDialog.h"
#include "ui/Theme.h"

#include <QAction>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {

enum ItemType { GroupType = QTreeWidgetItem::UserType, DeviceType, ChannelType };

QString loginProblem(const DeviceLogin::Result &result)
{
    using Error = DeviceLogin::Error;
    switch (result.error) {
    case Error::LoginRejected:
        return result.attemptsLeft >= 0
            ? DevicePanel::tr("Benutzer oder Passwort ist falsch. Verbleibende Versuche, bevor "
                              "das Gerät den Zugang sperrt: %1").arg(result.attemptsLeft)
            : DevicePanel::tr("Benutzer oder Passwort ist falsch. Nach mehreren Fehlversuchen "
                              "sperrt das Gerät den Zugang.");
    case Error::AccountLocked:
        return result.lockedSeconds > 0
            ? DevicePanel::tr("Das Gerät hat den Zugang nach zu vielen Fehlversuchen gesperrt. "
                              "Wieder möglich in etwa %1 Minute(n).")
                  .arg((result.lockedSeconds + 59) / 60)
            : DevicePanel::tr("Das Gerät hat den Zugang nach zu vielen Fehlversuchen gesperrt. "
                              "Bitte später erneut versuchen.");
    case Error::Unreachable:
        return DevicePanel::tr("Das Gerät antwortet nicht auf seinem Web-Port.");
    case Error::HttpsElsewhere:
        return DevicePanel::tr("Das Gerät verlangt HTTPS unter einer anderen Adresse. Bitte die "
                               "Adresse mit https:// eintragen.");
    case Error::UntrustedCertificate:
        return DevicePanel::tr("Das Zertifikat des Geräts wurde noch nicht bestätigt.");
    case Error::ChangedCertificate:
        return DevicePanel::tr("Das Gerät hat ein anderes Zertifikat als bisher. Die Anmeldedaten "
                               "wurden nicht gesendet.");
    case Error::NotHikvision:
        return DevicePanel::tr("Unter dieser Adresse antwortet kein Hikvision-Gerät.");
    case Error::UnexpectedReply:
        return DevicePanel::tr("Das Gerät meldet einen Fehler (HTTP %1).").arg(result.httpStatus);
    case Error::None:
        break;
    }
    return {};
}

class SortedItem : public QTreeWidgetItem
{
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    virtual std::pair<quint32, QString> sortKey() const = 0;
    bool operator<(const QTreeWidgetItem &other) const override
    {
        return sortKey() < static_cast<const SortedItem &>(other).sortKey();
    }
};

class ChannelItem : public SortedItem
{
public:
    ChannelItem(QTreeWidgetItem *parent, const Channel &channel)
        : SortedItem(parent, ChannelType), channel(channel)
    {
        QString text = QStringLiteral("%1  %2").arg(channel.number).arg(channel.name);
        if (!channel.online)
            text += DevicePanel::tr(" – offline");
        setText(0, text);
        setToolTip(0, channel.name);
    }
    std::pair<quint32, QString> sortKey() const override { return {quint32(channel.number), {}}; }

    const Channel channel;
};

} // namespace

class DeviceItem : public SortedItem
{
public:
    DeviceItem(QTreeWidgetItem *group, const Device &device, bool own)
        : SortedItem(group, DeviceType), device(device), own(own)
    {
        refresh();
    }
    std::pair<quint32, QString> sortKey() const override
    {
        return {QHostAddress(device.host).toIPv4Address(), device.host};
    }

    void refresh()
    {
        QString details = device.host;
        for (const QHostAddress &address : std::as_const(otherAddresses))
            details += QStringLiteral(", ") + address.toString();
        if (busy)
            details += DevicePanel::tr(" – Anmeldung …");
        else if (!activated)
            details += DevicePanel::tr(" – nicht aktiviert");
        else if (own && !credentials)
            details += DevicePanel::tr(" – Anmeldung nötig");
        else if (missing)
            details += DevicePanel::tr(" – nicht gefunden");
        setText(0, device.displayName() + u'\n' + details);
    }

    void setChannels(const QList<Channel> &list)
    {
        channels = list;
        qDeleteAll(takeChildren());
        if (channels.size() > 1) {
            for (const Channel &channel : channels)
                new ChannelItem(this, channel);
        }
    }

    Camera camera(const Channel &channel) const
    {
        return {device, channel.number, channel.name};
    }
    QList<Camera> cameras() const
    {
        QList<Camera> result;
        for (const Channel &channel : channels)
            result.append(camera(channel));
        return result;
    }

    Device device;
    bool own; // added by the user, as opposed to merely found
    QList<QHostAddress> otherAddresses;
    std::optional<Credentials> credentials;
    bool remember = true; // whether the password may be saved
    QList<Channel> channels;
    bool activated = true;
    bool found = false;
    bool missing = false; // the last search did not find it
    bool busy = false;
};

namespace {

// Lets cameras be dragged into the grid.
class CameraTree : public QTreeWidget
{
public:
    using QTreeWidget::QTreeWidget;

protected:
    QStringList mimeTypes() const override { return {GridView::cameraMimeType()}; }
    QMimeData *mimeData(const QList<QTreeWidgetItem *> &items) const override
    {
        if (items.size() != 1)
            return nullptr;
        std::optional<Camera> camera;
        if (items.first()->type() == ChannelType) {
            const auto *device = static_cast<DeviceItem *>(items.first()->parent());
            camera = device->camera(static_cast<ChannelItem *>(items.first())->channel);
        } else if (items.first()->type() == DeviceType) {
            const auto *device = static_cast<DeviceItem *>(items.first());
            if (device->channels.size() == 1)
                camera = device->camera(device->channels.first());
        }
        if (!camera)
            return nullptr;
        auto *data = new QMimeData;
        data->setData(GridView::cameraMimeType(),
                      QJsonDocument(Json::fromCamera(*camera)).toJson(QJsonDocument::Compact));
        return data;
    }
};

} // namespace

DevicePanel::DevicePanel(QWidget *parent)
    : QWidget(parent)
    , m_add(new QPushButton(tr("Hinzufügen"), this))
    , m_search(new QPushButton(this))
    , m_tree(new CameraTree(this))
    , m_status(new QLabel(this))
    , m_message(new QLabel(this))
{
    m_tree->setHeaderHidden(true);
    m_tree->setIndentation(14);
    m_tree->setExpandsOnDoubleClick(false);
    m_tree->setDragDropMode(QAbstractItemView::DragOnly);
    m_tree->setAccessibleName(tr("Geräte und Kanäle"));
    const auto addGroup = [this](const QString &title) {
        auto *group = new QTreeWidgetItem(m_tree, {title}, GroupType);
        group->setFlags(Qt::ItemIsEnabled);
        group->setExpanded(true);
        group->setHidden(true);
        return group;
    };
    m_ownGroup = addGroup(tr("Meine Geräte"));
    m_foundGroup = addGroup(tr("Im Netz gefunden"));

    for (QLabel *label : {m_status, m_message}) {
        label->setWordWrap(true);
        label->setTextFormat(Qt::PlainText);
    }
    m_status->setObjectName(QStringLiteral("status"));
    m_message->setObjectName(QStringLiteral("message"));
    m_message->hide();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 10, 4, 10);
    layout->setSpacing(8);
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_add, 1);
    buttons->addWidget(m_search, 1);
    layout->addLayout(buttons);
    layout->addWidget(m_tree, 1);
    layout->addWidget(m_message);
    layout->addWidget(m_status);

    m_add->setObjectName(QStringLiteral("primary"));
    m_add->setIcon(Theme::whiteIcon(Theme::Glyph::Add));
    m_add->setToolTip(tr("Gerät über seine IP-Adresse hinzufügen (Strg+N)"));
    m_search->setIcon(Theme::icon(Theme::Glyph::Search));
    m_add->setIconSize(Theme::iconSize);
    m_search->setIconSize(Theme::iconSize);
    m_search->setToolTip(tr("Hikvision-Geräte im Netz suchen (Strg+F)"));
    connect(m_add, &QPushButton::clicked, this, &DevicePanel::addDevice);
    connect(m_search, &QPushButton::clicked, this, &DevicePanel::search);
    connect(m_tree, &QTreeWidget::itemActivated, this, &DevicePanel::activate);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, &DevicePanel::updateActions);
    connect(&m_discovery, &DiscoveryService::started, this, &DevicePanel::updateStatus);
    connect(&m_discovery, &DiscoveryService::devicesChanged, this,
            [this] { showFound(m_discovery.devices(), false); });
    connect(&m_discovery, &DiscoveryService::finished, this,
            [this] { showFound(m_discovery.devices(), true); });
    m_numberTimer.setSingleShot(true);
    m_numberTimer.setInterval(1200);
    connect(&m_numberTimer, &QTimer::timeout, this,
            [this] { selectChannel(std::exchange(m_number, 0)); });

    createActions();
    loadStore();
    updateStatus();
}

void DevicePanel::setEditable(bool on)
{
    m_editable = on;
    for (QWidget *widget : std::initializer_list<QWidget *>{m_add, m_search, m_status})
        widget->setVisible(on);
    m_foundGroup->setHidden(!on || m_foundGroup->childCount() == 0);
    updateActions();
}

void DevicePanel::createActions()
{
    m_fill = new QAction(tr("Alle Kanäle ins Raster"), m_tree);
    connect(m_fill, &QAction::triggered, this, [this] {
        if (const DeviceItem *item = selectedDevice())
            emit fillRequested(item->cameras());
    });
    m_reload = new QAction(tr("Kanäle neu laden"), m_tree);
    connect(m_reload, &QAction::triggered, this, [this] {
        DeviceItem *item = selectedDevice();
        m_opening = nullptr;
        if (item && item->credentials)
            logIn(item, *item->credentials, item->remember);
    });
    m_edit = new QAction(tr("Bearbeiten …"), m_tree);
    m_edit->setShortcut(Qt::Key_F2);
    m_edit->setShortcutContext(Qt::WidgetShortcut);
    connect(m_edit, &QAction::triggered, this, &DevicePanel::editSelected);
    m_changeLogin = new QAction(tr("Andere Anmeldedaten …"), m_tree);
    connect(m_changeLogin, &QAction::triggered, this, [this] {
        m_opening = nullptr;
        if (DeviceItem *item = selectedDevice())
            askForLogin(item);
    });
    m_channelCount = new QAction(tr("Kanalanzahl festlegen …"), m_tree);
    connect(m_channelCount, &QAction::triggered, this, &DevicePanel::askForChannelCount);
    m_remove = new QAction(tr("Gerät entfernen …"), m_tree);
    m_remove->setShortcut(Qt::Key_Delete);
    m_remove->setShortcutContext(Qt::WidgetShortcut);
    connect(m_remove, &QAction::triggered, this, &DevicePanel::removeSelected);

    auto *separator = new QAction(m_tree);
    separator->setSeparator(true);
    m_tree->addActions(
        {m_fill, m_reload, m_edit, m_changeLogin, m_channelCount, separator, m_remove});
    m_tree->setContextMenuPolicy(Qt::ActionsContextMenu);
    updateActions();
}

void DevicePanel::loadStore()
{
    const auto result = m_store.load();
    for (const DeviceStore::Entry &entry : m_store.entries()) {
        DeviceItem *item = addItem(entry.device, true);
        item->remember = entry.password.has_value();
        if (entry.password)
            item->credentials = Credentials{entry.user, *entry.password};
        item->setChannels(entry.channels);
        item->refresh();
        // Files of the first version did not contain the channels yet.
        if (item->credentials && item->channels.isEmpty())
            logIn(item, *item->credentials, true, true);
    }
    if (result == DeviceStore::LoadResult::Damaged)
        showMessage(tr("Die gespeicherten Geräte waren nicht lesbar. Die beschädigte Datei wurde "
                       "als Sicherung aufgehoben: %1").arg(m_store.path()));
    else if (result == DeviceStore::LoadResult::PasswordsUnreadable)
        showMessage(tr("Gespeicherte Passwörter lassen sich mit diesem Windows-Benutzerkonto nicht "
                       "lesen. Bitte neu anmelden."));
}

QList<DeviceItem *> DevicePanel::items() const
{
    QList<DeviceItem *> result;
    for (const QTreeWidgetItem *group : {m_ownGroup, m_foundGroup}) {
        for (int i = 0; i < group->childCount(); ++i)
            result.append(static_cast<DeviceItem *>(group->child(i)));
    }
    return result;
}

DeviceItem *DevicePanel::itemFor(const Device &device) const
{
    for (DeviceItem *item : items()) {
        if (item->device.isSameAs(device))
            return item;
    }
    return nullptr;
}

DeviceItem *DevicePanel::addItem(const Device &device, bool own)
{
    auto *item = new DeviceItem(own ? m_ownGroup : m_foundGroup, device, own);
    sortDevices();
    return item;
}

void DevicePanel::sortDevices()
{
    for (QTreeWidgetItem *group : {m_ownGroup, m_foundGroup}) {
        group->sortChildren(0, Qt::AscendingOrder);
        group->setHidden(group->childCount() == 0);
    }
}

DeviceItem *DevicePanel::selectedDevice() const
{
    QTreeWidgetItem *item = m_tree->currentItem();
    if (item && item->type() == ChannelType)
        item = item->parent();
    return item && item->type() == DeviceType ? static_cast<DeviceItem *>(item) : nullptr;
}

std::optional<DevicePanel::Account> DevicePanel::account(const Device &device) const
{
    const DeviceItem *item = itemFor(device);
    if (!item || !item->own)
        return std::nullopt;
    return Account{item->device, item->credentials, item->channels};
}

QList<DevicePanel::Account> DevicePanel::accounts() const
{
    QList<Account> result;
    for (const DeviceItem *item : items()) {
        if (item->own)
            result.append({item->device, item->credentials, item->channels});
    }
    return result;
}

void DevicePanel::rejectLogin(const Device &device)
{
    DeviceItem *item = itemFor(device);
    if (!item)
        return;
    item->credentials.reset();
    item->refresh();
    updateActions();
}

void DevicePanel::search()
{
    m_searched = true;
    m_discovery.start();
}

void DevicePanel::showFound(const QList<DiscoveredDevice> &devices, bool searchFinished)
{
    if (searchFinished) {
        for (DeviceItem *item : items())
            item->found = false;
    }
    m_otherVendors = 0;
    for (const DiscoveredDevice &found : devices) {
        if (!found.hikvision)
            ++m_otherVendors;
        if (!found.hikvision || !found.hasVideo)
            continue;
        Device device{.serialNumber = found.serialNumber,
                      .host = found.address.toString(),
                      .httpPort = found.httpPort,
                      .title = !found.model.isEmpty() ? found.model : found.name};
        DeviceItem *item = itemFor(device);
        bool moved = false;
        if (item) {
            device.rtspPort = item->device.rtspPort;
            device.name = item->device.name;
            device.https = item->device.https;
            device.certificate = item->device.certificate;
            if (device.https) // the search only tells the port for HTTP
                device.httpPort = item->device.httpPort;
            if (device.serialNumber.isEmpty())
                device.serialNumber = item->device.serialNumber;
            if (device.title.isEmpty())
                device.title = item->device.title;
            // Keep an address that still works; otherwise the device got a new one.
            if (found.otherAddresses.contains(QHostAddress(item->device.host)))
                device.host = item->device.host;
            moved = item->own && (device.host != item->device.host
                                  || device.httpPort != item->device.httpPort);
            item->device = device;
        } else {
            item = addItem(device, false);
        }
        item->otherAddresses = found.otherAddresses;
        item->otherAddresses.removeAll(QHostAddress(item->device.host));
        item->activated = found.activated;
        item->found = true;
        item->missing = false;
        item->refresh();
        if (moved) {
            save(item);
            emit deviceChanged(item->device);
        }
    }
    if (searchFinished) {
        for (DeviceItem *item : items()) {
            if (item->found)
                continue;
            // The user's devices stay, for example those reached through a VPN.
            if (item->own || item->busy) {
                item->missing = true;
                item->refresh();
            } else {
                if (m_opening == item)
                    m_opening = nullptr;
                delete item;
            }
        }
    }
    sortDevices();
    updateStatus();
}

void DevicePanel::openDevice(const Device &device, const std::optional<Credentials> &credentials)
{
    DeviceItem *item = itemFor(device);
    if (!item)
        item = addItem(device, false);
    m_tree->setCurrentItem(item);
    if (credentials && !item->busy) {
        m_opening = item;
        logIn(item, *credentials, item->remember);
    } else {
        openItem(item);
    }
}

void DevicePanel::addDevice()
{
    auto *dialog = new LoginDialog({}, true, {}, true, {}, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog] {
        const Device device = dialog->device();
        DeviceItem *item = itemFor(device);
        if (!item)
            item = addItem(device, false);
        if (!item->busy) {
            item->device.httpPort = device.httpPort;
            item->device.https = device.https;
            item->device.rtspPort = device.rtspPort;
            if (!device.name.isEmpty())
                item->device.name = device.name;
            item->remember = dialog->remember();
        }
        openDevice(item->device, dialog->credentials());
    });
    dialog->open();
}

// The user's device other than item that would be mixed up with this one.
DeviceItem *DevicePanel::otherOwnItem(const Device &device, const DeviceItem *item) const
{
    for (DeviceItem *other : items()) {
        if (other != item && other->own
            && (other->device.isSameAs(device)
                || (other->device.host.compare(device.host, Qt::CaseInsensitive) == 0
                    && (other->device.httpPort == device.httpPort
                        || other->device.rtspPort == device.rtspPort))))
            return other;
    }
    return nullptr;
}

void DevicePanel::editSelected()
{
    const DeviceItem *selected = selectedDevice();
    if (!selected || !selected->own || selected->busy)
        return;
    const Device before = selected->device;
    const auto check = [this, before](const Device &now) {
        if (now.host == before.host && now.httpPort == before.httpPort && now.rtspPort == before.rtspPort)
            return QString(); // only another name
        const DeviceItem *other = otherOwnItem(now, itemFor(before));
        return other ? tr("Diese Adresse gehört schon zu „%1“.").arg(other->device.displayName())
                     : QString();
    };
    auto *dialog = new DeviceDialog(before, check, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog, before] {
        DeviceItem *item = itemFor(before);
        if (!item || !item->own || item->busy)
            return;
        m_opening = nullptr;
        showMessage({});
        const Device now = dialog->device();
        const bool moved = now.host != item->device.host || now.httpPort != item->device.httpPort
            || now.https != item->device.https;
        if (!moved || !item->credentials) {
            if (moved || now.rtspPort != item->device.rtspPort || now.name != item->device.name) {
                changeDevice(item, now);
                emit deviceChanged(item->device);
            }
            return;
        }

        checkAddress(item, now);
    });
    dialog->open();
}

// First of all one login, to see who answers there. If all cameras tried at once, a wrong password
// would lock the account.
void DevicePanel::checkAddress(DeviceItem *item, const Device &now)
{
    using Error = DeviceLogin::Error;
    item->busy = true;
    item->refresh();
    updateActions();
    const Credentials credentials = *item->credentials;
    auto *login = new DeviceLogin(now, credentials, this);
    connect(login, &DeviceLogin::finished, this,
            [this, login, item, now, credentials](const DeviceLogin::Result &result) {
        login->deleteLater();
        item->busy = false;
        if (result.error == Error::UntrustedCertificate || result.error == Error::ChangedCertificate) {
            item->refresh();
            updateActions();
            const Device before = item->device;
            askForTrust(now, result, [this, before](const Device &trusted) {
                DeviceItem *item = itemFor(before);
                if (item && item->own && !item->busy && item->credentials)
                    checkAddress(item, trusted);
            }, [this] { showMessage(tr("Nicht geändert: Das Zertifikat wurde nicht bestätigt.")); });
            return;
        }
        const bool ok = result.error == Error::None;
        Device checked = now;
        checked.https = result.device.https;
        checked.httpPort = result.device.httpPort;
        Device answered = now;
        answered.serialNumber = result.serialNumber;
        if (ok && !result.serialNumber.isEmpty()
            && (now.serialNumber.isEmpty() || !now.isSameAs(answered))) {
            if (const DeviceItem *other = otherOwnItem(answered, item)) {
                item->refresh();
                updateActions();
                showMessage(tr("Nicht geändert: Unter %1 antwortet das Gerät „%2“.")
                                .arg(now.host, other->device.displayName()));
                return;
            }
            // The camera has been replaced by another one.
            checked.serialNumber = result.serialNumber;
            checked.title = !result.model.isEmpty() ? result.model : result.name;
        }
        changeDevice(item, checked);
        // An unreachable device may just be switched off, so the change is kept.
        loginFinished(item, result, credentials, item->remember, false);
        if (!ok)
            emit deviceChanged(item->device);
    });
    login->start();
}

void DevicePanel::askForTrust(const Device &device, const DeviceLogin::Result &result,
                              const std::function<void(const Device &)> &trust,
                              const std::function<void()> &refuse)
{
    const bool changed = result.error == DeviceLogin::Error::ChangedCertificate;
    QString print = QString::fromLatin1(result.certificate).toUpper();
    for (qsizetype i = 4; i < print.size(); i += 5)
        print.insert(i, i == 39 ? u'\n' : u' ');
    auto *question = new QMessageBox(
        changed ? QMessageBox::Warning : QMessageBox::Question,
        changed ? tr("Zertifikat geändert") : tr("Zertifikat bestätigen"),
        (changed ? tr("%1 (%2) hat ein anderes Zertifikat als bisher.\n\nDas ist normal, wenn das Gerät "
                      "ausgetauscht, zurückgesetzt oder aktualisiert wurde. Sonst könnte sich jemand "
                      "dazwischengeschaltet haben. Benutzer und Passwort wurden nicht gesendet.")
                 : tr("%1 (%2) nutzt HTTPS, aber sein Zertifikat lässt sich nicht überprüfen. Bei Kameras und "
                      "Rekordern ist das üblich, weil sie es selbst ausstellen.\n\nMit „Vertrauen“ merkt sich "
                      "HikView-PC das Zertifikat und warnt, falls es sich ändert."))
                .arg(device.displayName(), device.host)
            + QStringLiteral("\n\n") + tr("Fingerabdruck (SHA-256):") + u'\n' + print,
        QMessageBox::Yes | QMessageBox::Cancel, this);
    question->setTextFormat(Qt::PlainText);
    question->button(QMessageBox::Yes)->setText(tr("Vertrauen"));
    question->button(QMessageBox::Cancel)->setText(tr("Abbrechen"));
    question->setDefaultButton(changed ? QMessageBox::Cancel : QMessageBox::Yes);
    question->setAttribute(Qt::WA_DeleteOnClose);
    Device trusted = device;
    trusted.https = true;
    trusted.httpPort = result.device.httpPort;
    trusted.certificate = result.certificate;
    connect(question, &QMessageBox::accepted, this, [trust, trusted] { trust(trusted); });
    connect(question, &QMessageBox::rejected, this, [refuse] {
        if (refuse)
            refuse();
    });
    question->open();
}

void DevicePanel::changeDevice(DeviceItem *item, const Device &now)
{
    const Device before = std::exchange(item->device, now);
    item->otherAddresses.clear();
    item->missing = false;
    item->refresh();
    if (m_current && m_current->device.isSameAs(before))
        m_current->device = now;
    // It may have been found at its new address already.
    for (DeviceItem *other : items()) {
        if (!other->own && !other->busy && other->device.isSameAs(now)) {
            item->found = true;
            delete other;
        }
    }
    sortDevices();
    updateActions();
    updateStatus();
    if (!save(item, before))
        showMessage(tr("Das Gerät konnte nicht gespeichert werden: %1").arg(m_store.path()));
    emit deviceReplaced(before, now);
}

// For accounts that may watch the cameras but not read the list of them.
void DevicePanel::askForChannelCount()
{
    const DeviceItem *selected = selectedDevice();
    if (!selected)
        return;
    const Device device = selected->device;
    auto *dialog = new QInputDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setInputMode(QInputDialog::IntInput);
    dialog->setWindowTitle(tr("Kanalanzahl"));
    dialog->setLabelText(tr("Wie viele Kanäle hat %1?").arg(device.host));
    dialog->setIntRange(1, 256);
    dialog->setIntValue(int(selected->channels.size()));
    dialog->setOkButtonText(tr("Übernehmen"));
    dialog->setCancelButtonText(tr("Abbrechen"));
    connect(dialog, &QInputDialog::intValueSelected, this, [this, device](int count) {
        DeviceItem *item = itemFor(device);
        if (!item || !item->own || item->busy)
            return;
        QList<Channel> channels;
        for (int number = 1; number <= count; ++number)
            channels.append(Channel{.number = number});
        item->setChannels(channels);
        item->setExpanded(true);
        showMessage({});
        if (!save(item))
            showMessage(tr("Das Gerät konnte nicht gespeichert werden: %1").arg(m_store.path()));
        markCurrent();
        updateActions();
        emit deviceChanged(item->device);
    });
    dialog->open();
}

void DevicePanel::activate(QTreeWidgetItem *item)
{
    if (item->type() == ChannelType) {
        m_opening = nullptr;
        showMessage({});
        emit cameraChosen(static_cast<DeviceItem *>(item->parent())
                              ->camera(static_cast<ChannelItem *>(item)->channel));
    } else if (item->type() == DeviceType) {
        openItem(static_cast<DeviceItem *>(item));
    }
}

void DevicePanel::openItem(DeviceItem *item)
{
    showMessage({});
    if (!m_editable && (!item->own || !item->credentials || item->channels.isEmpty())) {
        showMessage(tr("Dieses Gerät ist nicht angemeldet. Das geht erst nach dem Entsperren."));
        return;
    }
    m_opening = item;
    if (item->busy)
        return;
    if (!item->activated) {
        showMessage(tr("Dieses Gerät hat noch kein Passwort und liefert deshalb kein Bild. Bitte "
                       "zuerst mit dem SADP-Tool oder im Browser aktivieren. HikView-PC ändert "
                       "nichts an Geräten."));
    } else if (!item->credentials) {
        askForLogin(item);
    } else if (item->channels.isEmpty()) {
        logIn(item, *item->credentials, item->remember);
    } else if (item->channels.size() == 1) {
        m_opening = nullptr;
        emit cameraChosen(item->camera(item->channels.first()));
    } else {
        item->setExpanded(!item->isExpanded());
    }
}

void DevicePanel::askForLogin(DeviceItem *item)
{
    QString user = item->credentials ? item->credentials->user : QString();
    for (const DeviceStore::Entry &entry : m_store.entries()) {
        if (user.isEmpty() && entry.device.isSameAs(item->device))
            user = entry.user;
    }
    askForLogin(item, user, item->remember, {});
}

void DevicePanel::askForLogin(DeviceItem *item, const QString &user, bool remember,
                              const QString &problem)
{
    if (item->busy)
        return;
    const Device device = item->device;
    auto *dialog = new LoginDialog(device, !item->own, user, remember, problem, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    // The item may disappear while the dialog is open, so look it up again.
    connect(dialog, &QDialog::accepted, this, [this, dialog, device] {
        DeviceItem *item = itemFor(device);
        if (!item)
            item = addItem(device, false);
        if (!item->own)
            item->device.name = dialog->device().name;
        logIn(item, dialog->credentials(), dialog->remember());
    });
    dialog->open();
}

void DevicePanel::logIn(DeviceItem *item, const Credentials &credentials, bool remember, bool quiet)
{
    if (item->busy)
        return;
    item->busy = true; // also keeps the item from being removed
    item->refresh();
    updateActions();
    auto *login = new DeviceLogin(item->device, credentials, this);
    connect(login, &DeviceLogin::finished, this,
            [this, login, item, credentials, remember, quiet](const DeviceLogin::Result &result) {
                login->deleteLater();
                loginFinished(item, result, credentials, remember, quiet);
            });
    login->start();
}

void DevicePanel::loginFinished(DeviceItem *item, const DeviceLogin::Result &result,
                                const Credentials &credentials, bool remember, bool quiet)
{
    using Error = DeviceLogin::Error;
    item->busy = false;
    if (result.error != Error::None) {
        const QString problem = loginProblem(result);
        // Never try a refused login again without being told to.
        const bool wasKnown = item->credentials && item->credentials->user == credentials.user
            && item->credentials->password == credentials.password;
        if (result.error == Error::LoginRejected && wasKnown)
            item->credentials.reset();
        item->refresh();
        updateActions();
        showMessage(item->device.host + QStringLiteral(": ") + problem);
        if (result.error == Error::LoginRejected && !quiet)
            askForLogin(item, credentials.user, remember, problem);
        if ((result.error == Error::UntrustedCertificate || result.error == Error::ChangedCertificate)
            && !quiet) {
            // The item may disappear while the question is open, so look it up again.
            askForTrust(item->device, result, [this, credentials, remember](const Device &trusted) {
                DeviceItem *item = itemFor(trusted);
                if (!item)
                    item = addItem(trusted, false);
                if (item->busy)
                    return;
                item->device.https = true;
                item->device.httpPort = trusted.httpPort;
                item->device.certificate = trusted.certificate;
                logIn(item, credentials, remember);
            });
        }
        return;
    }

    item->device.https = result.device.https;
    item->device.httpPort = result.device.httpPort;
    item->device.certificate = result.device.certificate;

    if (item->device.serialNumber.isEmpty())
        item->device.serialNumber = result.serialNumber;
    if (item->device.title.isEmpty())
        item->device.title = !result.model.isEmpty() ? result.model : result.name;
    item->credentials = credentials;
    item->remember = remember;
    item->missing = false;
    // Every device has a channel 1, even if the account may not read the list. A list that was
    // readable before is worth more than that guess.
    if (!result.channels.isEmpty())
        item->setChannels(result.channels);
    else if (item->channels.isEmpty())
        item->setChannels({{.number = 1}});
    if (!item->own) {
        const bool current = m_tree->currentItem() == item;
        m_foundGroup->removeChild(item);
        m_ownGroup->addChild(item);
        item->own = true;
        sortDevices();
        if (current)
            m_tree->setCurrentItem(item);
    }
    item->setToolTip(0, tr("Name: %1\nModell: %2\nSeriennummer: %3")
                            .arg(result.name, result.model, item->device.serialNumber));
    item->refresh();
    markCurrent();
    updateActions();
    updateStatus();
    showMessage({});

    if (!save(item)) {
        showMessage(tr("Das Gerät konnte nicht gespeichert werden: %1").arg(m_store.path()));
    } else if (result.channels.isEmpty()) {
        showMessage(tr("Angemeldet, aber dieses Konto darf die Kanalliste nicht lesen. Hat das "
                       "Gerät mehrere Kanäle, lässt sich ihre Anzahl per Rechtsklick auf das Gerät "
                       "festlegen."));
    }
    emit deviceChanged(item->device);

    // The user may have moved on to something else in the meantime.
    if (m_opening != item)
        return;
    m_opening = nullptr;
    if (item->channels.size() == 1) {
        emit cameraChosen(item->camera(item->channels.first()));
    } else {
        item->setExpanded(true);
        if (m_tree->currentItem() == item)
            m_tree->setCurrentItem(item->child(0));
    }
}

bool DevicePanel::save(const DeviceItem *item, const std::optional<Device> &before)
{
    const Device stored = before.value_or(item->device);
    DeviceStore::Entry entry{item->device, {}, {}, item->channels};
    if (item->credentials) {
        entry.user = item->credentials->user;
        if (item->remember)
            entry.password = item->credentials->password;
    } else {
        // The login was refused or never saved: do not touch what is stored.
        for (const DeviceStore::Entry &old : m_store.entries()) {
            if (old.device.isSameAs(stored)) {
                entry.user = old.user;
                entry.password = old.password;
            }
        }
    }
    return m_store.replace(stored, entry);
}

void DevicePanel::removeSelected()
{
    DeviceItem *item = selectedDevice();
    if (!item || !item->own || item->busy)
        return;
    const Device device = item->device;
    auto *question = new QMessageBox(
        QMessageBox::Question, tr("Gerät entfernen"),
        tr("%1 (%2) aus HikView-PC entfernen?\n\nDie gespeicherten Anmeldedaten und ihre Kameras "
           "in allen Szenen werden gelöscht. Am Gerät selbst ändert sich nichts.")
            .arg(device.displayName(), device.host),
        QMessageBox::Yes | QMessageBox::Cancel, this);
    question->button(QMessageBox::Yes)->setText(tr("Entfernen"));
    question->button(QMessageBox::Cancel)->setText(tr("Abbrechen"));
    question->setAttribute(Qt::WA_DeleteOnClose);
    connect(question, &QMessageBox::accepted, this, [this, device] {
        DeviceItem *item = itemFor(device);
        if (!item || item->busy)
            return;
        if (!m_store.remove(device)) {
            showMessage(tr("Die Datei konnte nicht geändert werden: %1").arg(m_store.path()));
            return;
        }
        if (m_opening == item)
            m_opening = nullptr;
        // It is still in the network, so it goes back to the other list.
        const bool found = item->found;
        const bool activated = item->activated;
        const auto otherAddresses = item->otherAddresses;
        delete item;
        if (found) {
            Device unnamed = device;
            unnamed.name.clear();
            DeviceItem *again = addItem(unnamed, false);
            again->found = true;
            again->activated = activated;
            again->otherAddresses = otherAddresses;
            again->refresh();
        }
        sortDevices();
        updateActions();
        updateStatus();
        emit deviceRemoved(device);
    });
    question->open();
}

void DevicePanel::setCurrentCamera(const std::optional<Camera> &camera)
{
    const bool same = camera && m_current ? camera->isSameAs(*m_current)
                                          : camera.has_value() == m_current.has_value();
    m_current = camera;
    if (!same)
        markCurrent();
}

// Shows the camera of the selected tile in bold and moves the cursor there.
void DevicePanel::markCurrent()
{
    for (DeviceItem *item : items()) {
        const bool isDevice = m_current && item->device.isSameAs(m_current->device);
        const auto mark = [&](QTreeWidgetItem *row, bool current) {
            QFont font = m_tree->font();
            font.setBold(current);
            row->setFont(0, font);
            if (current)
                m_tree->setCurrentItem(row);
        };
        mark(item, isDevice && item->childCount() == 0);
        for (int i = 0; i < item->childCount(); ++i) {
            auto *child = static_cast<ChannelItem *>(item->child(i));
            mark(child, isDevice && child->channel.number == m_current->channel);
        }
    }
}

void DevicePanel::step(int direction)
{
    m_opening = nullptr;
    // Cameras known to be offline are skipped.
    QList<Camera> stops;
    qsizetype index = -1;
    for (const DeviceItem *item : items()) {
        if (!item->own || !item->credentials)
            continue;
        for (const Channel &channel : item->channels) {
            const Camera camera = item->camera(channel);
            const bool current = m_current && camera.isSameAs(*m_current);
            if (current)
                index = stops.size();
            if (current || channel.online)
                stops.append(camera);
        }
    }
    if (stops.isEmpty()) {
        showMessage(tr("Bitte zuerst links ein Gerät öffnen und anmelden."));
        return;
    }
    if (index < 0 && direction < 0)
        index = 0;
    showMessage({});
    emit cameraChosen(stops.at((index + direction + stops.size()) % stops.size()));
}

void DevicePanel::enterDigit(int digit)
{
    const DeviceItem *item = m_current ? itemFor(m_current->device) : nullptr;
    if (!item || item->channels.size() < 2)
        item = selectedDevice();
    if (!item || item->channels.size() < 2) {
        showMessage(tr("Die Zifferntasten wählen den Kanal eines geöffneten Rekorders."));
        return;
    }
    m_number = m_number * 10 + digit;
    if (m_number == 0)
        return;
    // Wait for another digit only if it could lead to an existing channel.
    const QString prefix = QString::number(m_number);
    const bool ambiguous = std::ranges::any_of(item->channels, [&](const Channel &channel) {
        const QString number = QString::number(channel.number);
        return number.size() > prefix.size() && number.startsWith(prefix);
    });
    if (ambiguous) {
        emit messageShown(tr("Kanal %1_").arg(m_number));
        m_numberTimer.start();
        return;
    }
    m_numberTimer.stop();
    selectChannel(std::exchange(m_number, 0));
}

void DevicePanel::selectChannel(int number)
{
    const DeviceItem *item = m_current ? itemFor(m_current->device) : nullptr;
    if (!item || item->channels.size() < 2)
        item = selectedDevice();
    if (!item)
        return;
    for (const Channel &channel : item->channels) {
        if (channel.number == number) {
            m_opening = nullptr;
            showMessage({});
            emit cameraChosen(item->camera(channel));
            return;
        }
    }
    showMessage(tr("Kanal %1 gibt es auf diesem Gerät nicht.").arg(number));
}

void DevicePanel::updateActions()
{
    const DeviceItem *item = selectedDevice();
    const bool ready = item && item->own && !item->busy;
    m_fill->setEnabled(ready && item->credentials && !item->channels.isEmpty());
    const bool usable = ready && m_editable;
    for (QAction *action : {m_reload, m_edit, m_changeLogin, m_remove})
        action->setVisible(m_editable);
    m_reload->setEnabled(usable && item->credentials);
    m_edit->setEnabled(usable);
    m_changeLogin->setEnabled(usable);
    // Only while the names are unknown, because a real list is better than a number.
    m_channelCount->setVisible(usable && item->credentials
                               && std::ranges::all_of(item->channels, [](const Channel &channel) {
                                      return channel.name.isEmpty();
                                  }));
    m_remove->setEnabled(usable);
}

void DevicePanel::updateStatus()
{
    const bool running = m_discovery.isRunning();
    m_search->setEnabled(!running);
    m_search->setText(running ? tr("Sucht …") : tr("Suchen"));

    QString text;
    if (m_foundGroup->childCount() > 0)
        text = tr("Doppelklick oder Enter fügt ein gefundenes Gerät hinzu.");
    else if (m_ownGroup->childCount() == 0 && !m_searched)
        text = tr("Noch kein Gerät. „Suchen“ findet Hikvision-Geräte im Netz, „Hinzufügen“ nimmt "
                  "ein Gerät mit seiner IP-Adresse auf.");
    else if (m_ownGroup->childCount() == 0 && !running)
        text = tr("Keine Hikvision-Geräte gefunden. Möglicherweise blockiert die "
                  "Windows-Firewall die Antworten. Über „Hinzufügen“ lässt sich die "
                  "IP-Adresse direkt eingeben.");
    if (m_otherVendors > 0)
        text += u'\n' + tr("%1 Gerät(e) anderer Hersteller ausgeblendet.").arg(m_otherVendors);
    m_status->setText(text.trimmed());
}

void DevicePanel::showMessage(const QString &text)
{
    m_message->setText(text);
    m_message->setVisible(!text.isEmpty());
    if (!text.isEmpty())
        emit messageShown(text);
}
