#pragma once

#include "core/Device.h"

#include <QByteArray>

class QNetworkAccessManager;
class QNetworkReply;

// The only place where requests are sent to a device's web server.
//
// There is no way to send anything but these four kinds of requests. Three of them only read, the
// last one moves a camera while the user steers it. None can change the configuration of a device.
// Keep it that way: this application is a viewer.
namespace IsapiRequest {

// Reads a document.
QNetworkReply *get(QNetworkAccessManager &network, const Device &device,
                   const Credentials &credentials, const QString &path);
// Looks for recordings. The protocol wants the search terms as a POST request.
QNetworkReply *searchRecordings(QNetworkAccessManager &network, const Device &device,
                                const Credentials &credentials, const QByteArray &terms);

// Downloads a period of a recording. The protocol wants the address in the body of a GET request,
// or of a POST request with some devices.
QNetworkReply *downloadRecording(QNetworkAccessManager &network, const Device &device,
                                 const Credentials &credentials, const QByteArray &terms,
                                 bool post);

// Turns and zooms a camera until the next request; each value is a speed from -100 to 100, and
// all zero stops it. A recorder passes it on to its cameras if it is asked as their proxy.
QNetworkReply *movePtz(QNetworkAccessManager &network, const Device &device,
                       const Credentials &credentials, int ptzChannel, bool proxy, int pan,
                       int tilt, int zoom);
QString ptzPath(bool proxy); // of the list of channels

int httpStatus(const QNetworkReply *reply); // 0: no answer

} // namespace IsapiRequest
