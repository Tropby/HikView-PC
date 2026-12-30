#include "isapi/IsapiRequest.h"

#include <QAuthenticator>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

#include <memory>
#include <utility>

using namespace std::chrono_literals;

namespace {

QNetworkRequest requestFor(const Device &device, const QString &path)
{
    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(device.host);
    url.setPort(device.httpPort);
    url.setPath(path);

    QNetworkRequest request(url);
    // Never carry the login to another address.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    return request;
}

// Answers the request for a login once. Being asked again means that it was refused, and
// further attempts would lock the account.
QNetworkReply *withLogin(QNetworkAccessManager &network, QNetworkReply *reply,
                         const Credentials &credentials)
{
    QObject::connect(&network, &QNetworkAccessManager::authenticationRequired, reply,
                     [reply, credentials, asked = std::make_shared<bool>(false)](
                         QNetworkReply *asking, QAuthenticator *authenticator) {
                         if (asking != reply || std::exchange(*asked, true))
                             return;
                         authenticator->setUser(credentials.user);
                         authenticator->setPassword(credentials.password);
                     });
    return reply;
}

} // namespace

QNetworkReply *IsapiRequest::get(QNetworkAccessManager &network, const Device &device,
                                 const Credentials &credentials, const QString &path)
{
    QNetworkRequest request = requestFor(device, path);
    request.setTransferTimeout(8s);
    return withLogin(network, network.get(request), credentials);
}

QNetworkReply *IsapiRequest::searchRecordings(QNetworkAccessManager &network, const Device &device,
                                              const Credentials &credentials,
                                              const QByteArray &terms)
{
    QNetworkRequest request = requestFor(device, QStringLiteral("/ISAPI/ContentMgmt/search"));
    request.setTransferTimeout(20s); // recorders have to look through their disks
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/xml"));
    return withLogin(network, network.post(request, terms), credentials);
}

QNetworkReply *IsapiRequest::downloadRecording(QNetworkAccessManager &network, const Device &device,
                                               const Credentials &credentials,
                                               const QByteArray &terms, bool post)
{
    QNetworkRequest request = requestFor(device, QStringLiteral("/ISAPI/ContentMgmt/download"));
    request.setTransferTimeout(20s); // without any data
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/xml"));
    return withLogin(network, post ? network.post(request, terms) : network.get(request, terms),
                     credentials);
}

QString IsapiRequest::ptzPath(bool proxy)
{
    return proxy ? QStringLiteral("/ISAPI/ContentMgmt/PTZCtrlProxy/channels")
                 : QStringLiteral("/ISAPI/PTZCtrl/channels");
}

QNetworkReply *IsapiRequest::movePtz(QNetworkAccessManager &network, const Device &device,
                                     const Credentials &credentials, int ptzChannel, bool proxy,
                                     int pan, int tilt, int zoom)
{
    QNetworkRequest request =
        requestFor(device, ptzPath(proxy) + QStringLiteral("/%1/continuous").arg(ptzChannel));
    request.setTransferTimeout(2s); // a stop may be waiting behind it
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/xml"));
    const QString speeds = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<PTZData version=\"2.0\" xmlns=\"http://www.isapi.org/ver20/XMLSchema\">"
        "<pan>%1</pan><tilt>%2</tilt><zoom>%3</zoom></PTZData>\n").arg(pan).arg(tilt).arg(zoom);
    return withLogin(network, network.put(request, speeds.toUtf8()), credentials);
}

QNetworkReply *IsapiRequest::moveFocus(QNetworkAccessManager &network, const Device &device,
                                       const Credentials &credentials, int channel, FocusPath path,
                                       int speed)
{
    const QString place = path == FocusPath::Proxy ? QStringLiteral("/ISAPI/ContentMgmt/ImageProxy")
        : path == FocusPath::Image                 ? QStringLiteral("/ISAPI/Image")
                                                   : QStringLiteral("/ISAPI/System/Video/inputs");
    QNetworkRequest request =
        requestFor(device, place + QStringLiteral("/channels/%1/focus").arg(channel));
    request.setTransferTimeout(2s); // a stop may be waiting behind it
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/xml"));
    const QString data = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<FocusData version=\"2.0\" xmlns=\"http://www.isapi.org/ver20/XMLSchema\">"
        "<focus>%1</focus></FocusData>\n").arg(speed);
    return withLogin(network, network.put(request, data.toUtf8()), credentials);
}

// The manuals list 33 to 46 and 92 to 105 as "special presets". The neighbours are left out as well
// in case that other models have more of them.
bool IsapiRequest::isPosition(int preset)
{
    return preset > 0 && !(preset >= 33 && preset <= 49) && !(preset >= 90 && preset <= 105);
}

QNetworkReply *IsapiRequest::callPreset(QNetworkAccessManager &network, const Device &device,
                                        const Credentials &credentials, int ptzChannel, bool proxy,
                                        int preset)
{
    if (!isPosition(preset))
        return nullptr;
    QNetworkRequest request = requestFor(
        device, ptzPath(proxy) + QStringLiteral("/%1/presets/%2/goto").arg(ptzChannel).arg(preset));
    request.setTransferTimeout(3s);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/xml"));
    return withLogin(network, network.put(request, QByteArray()), credentials);
}

int IsapiRequest::httpStatus(const QNetworkReply *reply)
{
    return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}
