#pragma once

#include "core/Camera.h"
#include "discovery/DiscoveryService.h"
#include "isapi/DeviceLogin.h"
#include "storage/DeviceStore.h"

#include <QTimer>
#include <QWidget>

#include <functional>
#include <optional>

class DeviceItem;
class QAction;
class QLabel;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

// Tree of the user's devices with their channels, and of other devices found in the
// network. Takes care of adding devices and logging in.
class DevicePanel : public QWidget
{
    Q_OBJECT

public:
    explicit DevicePanel(QWidget *parent = nullptr);

    // Without it cameras can only be chosen; devices can neither be added nor changed.
    void setEditable(bool on);

    void search();
    // Asks for the address and login of a device the search did not find.
    void addDevice();
    // Opens a device by its address; asks for the login if it has to be added first.
    void openDevice(const Device &device, const std::optional<Credentials> &credentials);
    void showFound(const QList<DiscoveredDevice> &devices, bool searchFinished);

    // The stored state of one of the user's devices.
    struct Account
    {
        Device device;
        std::optional<Credentials> credentials;
        QList<Channel> channels;
    };
    std::optional<Account> account(const Device &device) const;
    QList<Account> accounts() const;
    // The device refused this login. It is not used again until the user enters a new one.
    void rejectLogin(const Device &device);

    // The camera in the selected tile: starting point of step() and enterDigit().
    void setCurrentCamera(const std::optional<Camera> &camera);
    // Chooses the next (+1) or previous (-1) camera of all devices whose login is known.
    void step(int direction);
    // Collects the digits of a channel number of the current recorder.
    void enterDigit(int digit);

signals:
    void cameraChosen(const Camera &camera);
    void fillRequested(const QList<Camera> &cameras);
    void deviceChanged(const Device &device); // name, address, login or channels
    // The user has changed how to reach it; deviceChanged() follows.
    void deviceReplaced(const Device &before, const Device &now);
    void deviceRemoved(const Device &device);
    void messageShown(const QString &text);

private:
    void loadStore();
    void createActions();
    QList<DeviceItem *> items() const;
    DeviceItem *itemFor(const Device &device) const;
    DeviceItem *addItem(const Device &device, bool own);
    void sortDevices();
    DeviceItem *selectedDevice() const;

    void activate(QTreeWidgetItem *item);
    void openItem(DeviceItem *item);
    void askForLogin(DeviceItem *item);
    void askForLogin(DeviceItem *item, const QString &user, bool remember, const QString &problem);
    // Shows the certificate of a device. Trusting it puts it into the device given to answer.
    void askForTrust(const Device &device, const DeviceLogin::Result &result,
                     const std::function<void(const Device &)> &trust, const std::function<void()> &refuse = {});
    void logIn(DeviceItem *item, const Credentials &credentials, bool remember, bool quiet = false);
    void loginFinished(DeviceItem *item, const DeviceLogin::Result &result,
                       const Credentials &credentials, bool remember, bool quiet);
    bool save(const DeviceItem *item, const std::optional<Device> &before = {});
    void editSelected();
    void checkAddress(DeviceItem *item, const Device &now);
    void changeDevice(DeviceItem *item, const Device &now);
    DeviceItem *otherOwnItem(const Device &device, const DeviceItem *item) const;
    void askForChannelCount();
    void removeSelected();
    void selectChannel(int number);
    void markCurrent();
    void updateActions();
    void updateStatus();
    void showMessage(const QString &text);

    DiscoveryService m_discovery;
    DeviceStore m_store;
    int m_otherVendors = 0;
    bool m_searched = false;
    bool m_editable = true;
    std::optional<Camera> m_current;
    DeviceItem *m_opening = nullptr; // show its camera as soon as the login is done
    int m_number = 0;                // digits entered so far
    QTimer m_numberTimer;

    QPushButton *m_add;
    QPushButton *m_search;
    QTreeWidget *m_tree;
    QTreeWidgetItem *m_ownGroup;
    QTreeWidgetItem *m_foundGroup;
    QLabel *m_status;  // search result
    QLabel *m_message; // what needs the user's attention
    QAction *m_changeLogin = nullptr;
    QAction *m_edit = nullptr;
    QAction *m_reload = nullptr;
    QAction *m_fill = nullptr;
    QAction *m_channelCount = nullptr;
    QAction *m_remove = nullptr;
};
