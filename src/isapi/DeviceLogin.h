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
        HttpsRequired,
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
