#pragma once

#include "discovery/DiscoveredDevice.h"

#include <QObject>
#include <QTimer>

#include <chrono>
#include <memory>
#include <vector>

class QUdpSocket;

// Searches all local networks for cameras and recorders with SADP and ONVIF.
class DiscoveryService : public QObject
{
    Q_OBJECT

public:
    struct Config
    {
        QHostAddress group{QStringLiteral("239.255.255.250")};
        quint16 sadpPort = 37020;
        quint16 onvifPort = 3702;
        int probes = 3; // UDP packets get lost, so ask more than once
        std::chrono::milliseconds probeInterval{700};
        std::chrono::milliseconds duration{4'000};
        // Tests stay on this computer: no real networks, no broadcast, no shared SADP port.
        bool loopbackOnly = false;
    };

    explicit DiscoveryService(QObject *parent = nullptr);
    explicit DiscoveryService(const Config &config, QObject *parent = nullptr);
    ~DiscoveryService() override;

    void start();
    bool isRunning() const { return m_endTimer.isActive(); }
    const QList<DiscoveredDevice> &devices() const { return m_devices; }

signals:
    void started();
    void devicesChanged();
    void finished();

private:
    void openSockets();
    void sendProbes();
    void readReplies(QUdpSocket *socket);
    void stop();

    Config m_config;
    std::vector<std::unique_ptr<QUdpSocket>> m_senders; // one per local address
    std::unique_ptr<QUdpSocket> m_listener;
    QTimer m_probeTimer;
    QTimer m_endTimer;
    int m_probesLeft = 0;
    QList<DiscoveredDevice> m_devices;
};
