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

int IsapiRequest::httpStatus(const QNetworkReply *reply)
{
    return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}
