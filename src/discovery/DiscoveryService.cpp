#include "discovery/DiscoveryService.h"

#include "discovery/DiscoveryMessages.h"

#include <QLoggingCategory>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QUdpSocket>

// Shows the raw answers: set QT_LOGGING_RULES=hikview.discovery.debug=true
Q_LOGGING_CATEGORY(lcDiscovery, "hikview.discovery", QtInfoMsg)

DiscoveryService::DiscoveryService(QObject *parent) : DiscoveryService(Config{}, parent) {}

DiscoveryService::DiscoveryService(const Config &config, QObject *parent)
    : QObject(parent), m_config(config)
{
    m_probeTimer.setInterval(config.probeInterval);
    connect(&m_probeTimer, &QTimer::timeout, this, &DiscoveryService::sendProbes);
    m_endTimer.setSingleShot(true);
    m_endTimer.setInterval(config.duration);
    connect(&m_endTimer, &QTimer::timeout, this, &DiscoveryService::stop);
}

DiscoveryService::~DiscoveryService() = default;

void DiscoveryService::start()
{
    if (isRunning())
        return;
    m_devices.clear();
    openSockets();
    m_probesLeft = m_config.probes;
    m_endTimer.start();
    m_probeTimer.start();
    emit started();
    sendProbes();
}

void DiscoveryService::openSockets()
{
    const auto watch = [this](QUdpSocket *socket) {
        connect(socket, &QUdpSocket::readyRead, this, [this, socket] { readReplies(socket); });
    };

    // Newer firmware answers to the multicast group instead of the sender. The port is shared
    // with Hikvision's own tools; the search still works in part if it is not available.
    if (!m_config.loopbackOnly) {
        m_listener = std::make_unique<QUdpSocket>();
        if (m_listener->bind(QHostAddress::AnyIPv4, m_config.sadpPort,
                             QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint))
            watch(m_listener.get());
        else
            qCWarning(lcDiscovery) << "SADP port unavailable:" << m_listener->errorString();
    }

    // Windows sends multicast through one network only, so every address gets its own socket.
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &interface : interfaces) {
        const auto flags = interface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp)
            || !flags.testFlag(QNetworkInterface::IsRunning)
            || flags.testFlag(QNetworkInterface::IsLoopBack) != m_config.loopbackOnly)
            continue;
        bool joined = false;
        const auto entries = interface.addressEntries();
        for (const QNetworkAddressEntry &entry : entries) {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol)
                continue;
            auto socket = std::make_unique<QUdpSocket>();
            if (!socket->bind(entry.ip(), 0)) {
                qCWarning(lcDiscovery) << entry.ip() << socket->errorString();
                continue;
            }
            socket->setMulticastInterface(interface);
            watch(socket.get());
            m_senders.push_back(std::move(socket));

            if (!joined && m_listener && m_listener->state() == QAbstractSocket::BoundState)
                joined = m_listener->joinMulticastGroup(m_config.group, interface);
        }
    }
}

void DiscoveryService::sendProbes()
{
    if (m_probesLeft-- <= 0) {
        m_probeTimer.stop();
        return;
    }
    const QByteArray sadp = DiscoveryMessages::sadpInquiry();
    const QByteArray onvif = DiscoveryMessages::onvifProbe();
    for (const auto &socket : m_senders) {
        socket->writeDatagram(sadp, m_config.group, m_config.sadpPort);
        // Some access points swallow multicast but forward broadcast.
        if (!m_config.loopbackOnly)
            socket->writeDatagram(sadp, QHostAddress::Broadcast, m_config.sadpPort);
        socket->writeDatagram(onvif, m_config.group, m_config.onvifPort);
    }
}

void DiscoveryService::readReplies(QUdpSocket *socket)
{
    const auto before = m_devices;
    while (socket->hasPendingDatagrams()) {
        const QNetworkDatagram datagram = socket->receiveDatagram();
        const auto device =
            DiscoveryMessages::parseReply(datagram.data(), datagram.senderAddress());
        if (!device)
            continue;
        qCDebug(lcDiscovery).noquote() << datagram.senderAddress() << datagram.data();
        mergeDevice(m_devices, *device);
    }
    if (m_devices != before)
        emit devicesChanged();
}

void DiscoveryService::stop()
{
    m_probeTimer.stop();
    m_senders.clear();
    m_listener.reset();
    emit finished();
}
