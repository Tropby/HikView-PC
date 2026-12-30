#include "isapi/DeviceLogin.h"

#include "isapi/IsapiRequest.h"

#include <QLoggingCategory>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QSslCertificate>
#include <QSslConfiguration>

#include <array>

// Shows the raw answers: set QT_LOGGING_RULES=hikview.isapi.debug=true
Q_LOGGING_CATEGORY(lcIsapi, "hikview.isapi", QtInfoMsg)

namespace {

struct Document
{
    const char *path;
    QByteArray IsapiMessages::ChannelDocuments::*target;
};

constexpr std::array documents{
    Document{"/ISAPI/Streaming/channels", &IsapiMessages::ChannelDocuments::streams},
    Document{"/ISAPI/System/Video/inputs/channels", &IsapiMessages::ChannelDocuments::videoInputs},
    Document{"/ISAPI/ContentMgmt/InputProxy/channels",
             &IsapiMessages::ChannelDocuments::proxyChannels},
    Document{"/ISAPI/ContentMgmt/InputProxy/channels/status",
             &IsapiMessages::ChannelDocuments::proxyStatus},
};

} // namespace

using IsapiRequest::httpStatus;

DeviceLogin::DeviceLogin(const Device &device, const Credentials &credentials, QObject *parent)
    : QObject(parent), m_device(device), m_credentials(credentials)
{
    m_network.setProxy(QNetworkProxy::NoProxy);
}

void DeviceLogin::start()
{
    get(QStringLiteral("/ISAPI/System/deviceInfo"), &DeviceLogin::readDeviceInfo);
}

void DeviceLogin::get(const QString &path, void (DeviceLogin::*handler)(QNetworkReply *))
{
    QNetworkReply *reply = IsapiRequest::get(m_network, m_device, m_credentials, path);
    connect(reply, &QNetworkReply::finished, this, [this, reply, handler] {
        reply->deleteLater();
        qCDebug(lcIsapi) << reply->url().path() << httpStatus(reply) << reply->error();
        (this->*handler)(reply);
    });
}

void DeviceLogin::readDeviceInfo(QNetworkReply *reply)
{
    const int status = httpStatus(reply);
    const QByteArray body = reply->readAll();
    m_result.httpStatus = status;

    if (status == 0 && IsapiRequest::isUntrusted(reply)) {
        m_result.certificate =
            IsapiRequest::fingerprint(reply->sslConfiguration().peerCertificate());
        return finish(m_device.certificate.isEmpty() ? Error::UntrustedCertificate
                                                     : Error::ChangedCertificate);
    }
    if (status == 0)
        return finish(Error::Unreachable);
    if (status >= 300 && status < 400) {
        const QUrl target = reply->header(QNetworkRequest::LocationHeader).toUrl();
        if (target.scheme() != u"https" || m_device.https)
            return finish(Error::NotHikvision);
        if (target.host().compare(m_device.host, Qt::CaseInsensitive) != 0)
            return finish(Error::HttpsElsewhere);
        m_device.https = true;
        m_device.httpPort = quint16(target.port(Device::usualHttpPort(true)));
        return start();
    }
    if (status == 401) {
        const auto checks = IsapiMessages::records(body, "userCheck");
        const auto check = checks.isEmpty() ? IsapiMessages::Record() : checks.first();
        const auto number = [&check](const QString &name) {
            bool ok = false;
            const int value = check.value(name).toInt(&ok);
            return ok ? value : -1;
        };
        if (check.value("lockStatus") == u"lock") {
            m_result.lockedSeconds = number("unlockTime");
            return finish(Error::AccountLocked);
        }
        m_result.attemptsLeft = number("retryLoginTime");
        return finish(Error::LoginRejected);
    }
    if (status == 404)
        return finish(Error::NotHikvision);
    // 403: the login is right, but this account may not read the device information.
    if (status != 200 && status != 403)
        return finish(Error::UnexpectedReply);

    if (status == 200) {
        qCDebug(lcIsapi).noquote() << body;
        const auto infos = IsapiMessages::records(body, "DeviceInfo");
        if (infos.isEmpty())
            return finish(Error::NotHikvision);
        m_result.name = infos.first().value("deviceName");
        m_result.model = infos.first().value("model");
        m_result.serialNumber = infos.first().value("serialNumber");
    }
    get(QString::fromLatin1(documents.front().path), &DeviceLogin::readNextDocument);
}

// Cameras do not know the recorder's documents and restricted accounts may not read all of
// them. Both is normal, so failures only leave the document empty.
void DeviceLogin::readNextDocument(QNetworkReply *reply)
{
    if (httpStatus(reply) == 200) {
        const QByteArray body = reply->readAll();
        qCDebug(lcIsapi).noquote() << body;
        m_documents.*documents.at(size_t(m_nextDocument)).target = body;
    }
    if (++m_nextDocument < int(documents.size())) {
        get(QString::fromLatin1(documents.at(size_t(m_nextDocument)).path),
            &DeviceLogin::readNextDocument);
        return;
    }
    m_result.channels = IsapiMessages::channels(m_documents);
    finish(Error::None);
}

void DeviceLogin::finish(Error error)
{
    m_result.error = error;
    m_result.device = m_device;
    emit finished(m_result);
}
