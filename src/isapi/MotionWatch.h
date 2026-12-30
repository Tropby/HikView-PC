#pragma once

#include "core/Camera.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QNetworkReply;

// Finds the messages in what a device sends without end: XML documents, separated by headers and
// sometimes by pictures.
class AlertReader
{
public:
    struct Alert
    {
        int channel = 0;
        QString type;
        bool active = false;

        bool isMotion() const; // of any kind, also somebody crossing a line
    };
    QList<Alert> read(const QByteArray &data);

private:
    QByteArray m_buffer;
};

// Listens to what devices report about motion in front of their cameras. This only reads: whether
// a device reports anything is one of its own settings.
class MotionWatch : public QObject
{
    Q_OBJECT

public:
    struct Access
    {
        Device device;
        Credentials credentials;
    };
    using AccessLookup = std::function<std::optional<Access>(const Device &)>;

    explicit MotionWatch(AccessLookup lookup, QObject *parent = nullptr);
    ~MotionWatch() override;

    // Listens to exactly these devices. Their login has to be known to work.
    void setDevices(const QList<Device> &devices);
    bool isWatching(const Device &device) const;
    // Starts again with the current address and login.
    void refreshDevice(const Device &device);
    bool isMoving(const Camera &camera) const;

    // Devices repeat the message as long as there is motion, but not all of them tell its end.
    static inline int holdTime = 5000;   // ms
    static inline int retryTime = 10000; // ms, after the connection was lost

signals:
    void changed(); // isMoving() of any camera

private:
    struct Source
    {
        Device device;
        QNetworkAccessManager network;
        QNetworkReply *reply = nullptr;
        AlertReader reader;
        QTimer retry;
    };
    struct Motion
    {
        Camera camera;
        QElapsedTimer since;
    };

    void open(Source &source);
    void close(Source &source);
    void received(Source &source);
    void finished(Source &source);
    void report(const Camera &camera);
    void expire();

    AccessLookup m_lookup;
    std::vector<std::unique_ptr<Source>> m_sources;
    QList<Motion> m_motions;
    QTimer m_expiry;
};
