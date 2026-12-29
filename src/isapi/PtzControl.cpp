#include "isapi/PtzControl.h"

#include "isapi/IsapiMessages.h"
#include "isapi/IsapiRequest.h"

#include <QLoggingCategory>
#include <QNetworkProxy>
#include <QNetworkReply>

#include <utility>

using namespace std::chrono_literals;

// Shows the raw answers: set QT_LOGGING_RULES=hikview.ptz.debug=true
Q_LOGGING_CATEGORY(lcPtz, "hikview.ptz", QtInfoMsg)

PtzControl::PtzControl(const Device &device, const Credentials &credentials, int channel,
                       QObject *parent)
    : QObject(parent), m_device(device), m_credentials(credentials), m_channel(channel)
    , m_ptzChannel(channel)
{
    m_network.setProxy(QNetworkProxy::NoProxy);
    m_retry.setSingleShot(true);
    m_retry.setInterval(300ms);
    connect(&m_retry, &QTimer::timeout, this, &PtzControl::sendNext);
}

// Where a camera is described depends on whether it is asked itself or through a recorder. All
// places are tried until one says yes: recorders may list the cameras behind them as fixed ones
// although they pass movements on.
void PtzControl::probe()
{
    m_unsure = m_loginWorks = false;
    m_ptzChannel = m_channel;
    get(QStringLiteral("/ISAPI/Streaming/channels/%1").arg(m_channel * 100 + 1),
        &PtzControl::readStream);
}

void PtzControl::get(const QString &path, void (PtzControl::*handler)(int, const QByteArray &))
{
    m_reply = IsapiRequest::get(m_network, m_device, m_credentials, path);
    connect(m_reply, &QNetworkReply::finished, this, [this, handler] {
        QNetworkReply *reply = std::exchange(m_reply, nullptr);
        reply->deleteLater();
        const int status = IsapiRequest::httpStatus(reply);
        const QByteArray body = reply->readAll();
        qCDebug(lcPtz).noquote() << reply->url().path() << status << body;
        if (status == 401 && !m_loginWorks) {
            emit probed(Error::LoginRejected);
            return;
        }
        if (status != 0)
            m_loginWorks = true; // a later 401 is only about that one document
        if (status == 0 || status >= 500)
            m_unsure = true;
        (this->*handler)(status, body);
    });
}

// Recorders with analog inputs count their network cameras separately.
void PtzControl::readStream(int status, const QByteArray &body)
{
    if (status == 0) {
        emit probed(Error::Unreachable);
        return;
    }
    if (status == 200) {
        const auto streams = IsapiMessages::records(body, "StreamingChannel");
        const int input = streams.isEmpty()
            ? 0 : streams.first().value("dynVideoInputChannelID").toInt();
        if (input > 0)
            m_ptzChannel = input;
    }
    askCapabilities(true);
}

void PtzControl::askCapabilities(bool proxy)
{
    m_proxy = proxy;
    get(IsapiRequest::ptzPath(proxy) + QStringLiteral("/%1/capabilities").arg(m_ptzChannel),
        &PtzControl::readCapabilities);
}

void PtzControl::readCapabilities(int status, const QByteArray &body)
{
    if (status == 200) {
        bool described = false;
        const auto has = [&](const QString &axes) {
            for (const QString kind : {"Continuous%1Space", "Momentary%1Space", "Relative%1Space",
                                       "Absolute%1PositionSpace"}) {
                const auto found = IsapiMessages::records(body, kind.arg(axes));
                if (found.isEmpty())
                    continue;
                described = true;
                return found.first().value("Max") != u"0"; // from 0 to 0 means no as well
            }
            return false;
        };
        m_support.panTilt = has("PanTilt");
        m_support.zoom = has("Zoom");
        // Hikvision's own spelling is the first one. A recorder refuses this document for fixed
        // cameras, so having it says enough even without any details.
        const bool capable = !IsapiMessages::records(body, "PTZChanelCap").isEmpty()
            || !IsapiMessages::records(body, "PTZChannelCap").isEmpty();
        if (m_proxy && capable && !described)
            m_support = {true, true};
    }
    if (m_support.any() || !m_proxy)
        return finishProbe();
    m_proxy = false;
    m_ptzChannel = m_channel;
    get(IsapiRequest::ptzPath(false), &PtzControl::readChannels);
}

// Tells for each channel what it can do. Not every firmware is that detailed.
void PtzControl::readChannels(int status, const QByteArray &body)
{
    if (status != 200)
        return askCapabilities(false);
    for (const auto &channel : IsapiMessages::records(body, "PTZChannel")) {
        const QString input = channel.value("videoInputID", channel.value("id"));
        if (input.toInt() != m_channel)
            continue;
        m_ptzChannel = channel.value("id").toInt();
        if (!channel.contains("panSupport") && !channel.contains("zoomSupport"))
            return askCapabilities(false);
        m_support.panTilt = channel.value("panSupport") == u"true"
            || channel.value("tiltSupport") == u"true";
        m_support.zoom = channel.value("zoomSupport") == u"true";
        break;
    }
    finishProbe();
}

void PtzControl::finishProbe()
{
    // After a missing answer a no is not final.
    emit probed(!m_support.any() && m_unsure ? Error::Unreachable : Error::None);
}

void PtzControl::move(const Speed &speed)
{
    if (speed == m_wanted)
        return;
    m_wanted = speed;
    m_failures = 0;
    m_retry.stop();
    sendNext();
}

// One request at a time, so that a stop cannot overtake the movement before it. What was wanted
// in the meantime is skipped.
void PtzControl::sendNext()
{
    if (m_reply)
        return;
    if (m_wanted == m_sent) {
        if (m_released)
            deleteLater();
        emit idle();
        return;
    }
    const Speed speed = m_wanted;
    m_reply = IsapiRequest::movePtz(m_network, m_device, m_credentials, m_ptzChannel, m_proxy,
                                    speed.pan, speed.tilt, speed.zoom);
    connect(m_reply, &QNetworkReply::finished, this, [this, speed] { sent(speed); });
}

void PtzControl::sent(const Speed &speed)
{
    QNetworkReply *reply = std::exchange(m_reply, nullptr);
    reply->deleteLater();
    const int status = IsapiRequest::httpStatus(reply);
    qCDebug(lcPtz) << speed.pan << speed.tilt << speed.zoom << status;
    if (status == 200) {
        m_sent = speed;
        m_failures = 0;
        return sendNext();
    }
    const Error error = status == 401 ? Error::LoginRejected
        : status == 403               ? Error::NotAllowed
        : status == 0                 ? Error::Unreachable
                                      : Error::Refused;
    const bool stopping = speed == Speed();
    if (!stopping && error != Error::Unreachable && m_sent == Speed()) {
        m_wanted = {}; // it never moved
    } else if (!stopping) {
        // It may have arrived nevertheless, or an earlier movement is still going on.
        m_sent = speed;
        m_wanted = {};
    } else if (error == Error::LoginRejected || ++m_failures >= 10) {
        m_sent = {}; // nothing more can be done
    } else {
        m_retry.start();
        if (m_failures > 1)
            return;
    }
    emit failed(error);
    if (!m_retry.isActive())
        sendNext();
}

void PtzControl::release()
{
    m_released = true;
    if (m_reply && m_reply->operation() == QNetworkAccessManager::GetOperation) {
        QNetworkReply *reply = std::exchange(m_reply, nullptr);
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    move({});
    if (!isBusy()) {
        deleteLater();
        emit idle();
    }
}
