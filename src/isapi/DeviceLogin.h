#pragma once

#include "core/Device.h"
#include "isapi/IsapiMessages.h"

#include <QNetworkAccessManager>
#include <QObject>

// Logs in to a device once and reads its name and channels.
//
// This class can only read, see IsapiRequest.
class DeviceLogin : public QObject
{
    Q_OBJECT

public:
    enum class Error {
        None,
        Unreachable,
        LoginRejected,
        AccountLocked,
        HttpsElsewhere,       // it sends us to another address
        UntrustedCertificate, // nobody vouches for it and the user has not confirmed it yet
        ChangedCertificate,   // it is not the one the user has confirmed
        NotHikvision,   // answers, but does not speak ISAPI
        UnexpectedReply,
    };
    Q_ENUM(Error)

    struct Result
    {
        Error error = Error::None;
        int httpStatus = 0;
        int attemptsLeft = -1;  // -1: the device did not tell
        int lockedSeconds = -1;
        // How the device was reached. If it wants HTTPS, that is used on its own.
        Device device;
        // For the last two errors: confirming it means to put it into Device::certificate.
        QByteArray certificate;
        QString name;
        QString model;
        QString serialNumber;
        QList<Channel> channels; // may be empty if the account is not allowed to read them
    };

    DeviceLogin(const Device &device, const Credentials &credentials, QObject *parent = nullptr);

    void start();

signals:
    void finished(const DeviceLogin::Result &result);

private:
    void get(const QString &path, void (DeviceLogin::*handler)(QNetworkReply *));
    void readDeviceInfo(QNetworkReply *reply);
    void readNextDocument(QNetworkReply *reply);
    void finish(Error error);

    Device m_device;
    Credentials m_credentials;
    QNetworkAccessManager m_network;
    IsapiMessages::ChannelDocuments m_documents;
    int m_nextDocument = 0;
    Result m_result;
};
