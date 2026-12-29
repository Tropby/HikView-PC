#pragma once

#include "core/Device.h"

#include <QByteArray>

class QNetworkAccessManager;
class QNetworkReply;

// The only place where requests are sent to a device's web server.
//
// There is no way to send anything but these two kinds of requests, and neither of them can
// change a device. Keep it that way: this application only looks.
namespace IsapiRequest {

// Reads a document.
QNetworkReply *get(QNetworkAccessManager &network, const Device &device,
                   const Credentials &credentials, const QString &path);
// Looks for recordings. The protocol wants the search terms as a POST request.
QNetworkReply *searchRecordings(QNetworkAccessManager &network, const Device &device,
                                const Credentials &credentials, const QByteArray &terms);

int httpStatus(const QNetworkReply *reply); // 0: no answer

} // namespace IsapiRequest
