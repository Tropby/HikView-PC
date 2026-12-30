#pragma once

#include "core/Device.h"

#include <QByteArray>

class QNetworkAccessManager;
class QNetworkReply;
class QSslCertificate;

// The only place where requests are sent to a device's web server.
//
// There is no way to send anything but these seven kinds of requests. Four of them only read, the
// others move a camera or its lens when the user wants it. None can change the configuration of a device.
// Keep it that way: this application is a viewer.
namespace IsapiRequest {

// Reads a document.
QNetworkReply *get(QNetworkAccessManager &network, const Device &device,
                   const Credentials &credentials, const QString &path);
// Listens to the events of a device. The answer does not end.
QNetworkReply *watchEvents(QNetworkAccessManager &network, const Device &device,
                           const Credentials &credentials);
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
// Moves the lens until the next request: -100 to -1 focuses nearer, 1 to 100 farther, 0 stops.
// It depends on the device which of the places works.
enum class FocusPath { Proxy, VideoInput, Image };
QNetworkReply *moveFocus(QNetworkAccessManager &network, const Device &device,
                         const Credentials &credentials, int channel, FocusPath path, int speed);
// Moves a camera to a stored position. Returns nothing if isPosition() is false.
QNetworkReply *callPreset(QNetworkAccessManager &network, const Device &device,
                          const Credentials &credentials, int ptzChannel, bool proxy, int preset);
// Hikvision uses some preset numbers for commands. They reboot the camera, set its limits or
// switch its picture mode, so they must never be called.
bool isPosition(int preset);
QString ptzPath(bool proxy); // of the list of channels

int httpStatus(const QNetworkReply *reply); // 0: no answer

// With HTTPS nothing is sent, not even the login, until the certificate is valid or the one in
// Device::certificate.
QByteArray fingerprint(const QSslCertificate &certificate);
bool isUntrusted(const QNetworkReply *reply); // it failed because of the certificate

} // namespace IsapiRequest
