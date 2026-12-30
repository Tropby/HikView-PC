#include "isapi/PtzControl.h"

#include "isapi/IsapiMessages.h"

#include <QLoggingCategory>
#include <QNetworkProxy>
#include <QNetworkReply>

#include <algorithm>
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
    if (speed != Speed())
        m_preset = 0;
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
        if (sendPreset())
            return;
        if (m_released)
            deleteLater();
        emit idle();
        return;
    }
    // The lens is focused with a request of its own. If both have to change, a stop goes first.
    Speed next = m_wanted;
    next.focus = m_sent.focus;
    const bool focus = next == m_sent || (m_wanted.focus == 0 && m_sent.focus != 0);
    if (focus) {
        next = m_sent;
        next.focus = m_wanted.focus;
        const auto path = focusPaths().at(m_focusPath);
        m_reply = IsapiRequest::moveFocus(
            m_network, m_device, m_credentials,
            path == IsapiRequest::FocusPath::Proxy ? m_ptzChannel : m_channel, path, next.focus);
    } else {
        m_reply = IsapiRequest::movePtz(m_network, m_device, m_credentials, m_ptzChannel, m_proxy,
                                        next.pan, next.tilt, next.zoom);
    }
    connect(m_reply, &QNetworkReply::finished, this, [this, next, focus] { sent(next, focus); });
}

// Only once the camera stands still.
bool PtzControl::sendPreset()
{
    const int preset = std::exchange(m_preset, 0);
    if (m_released || !preset)
        return false;
    m_reply = IsapiRequest::callPreset(m_network, m_device, m_credentials, presetChannel(),
                                       m_presetProxy, preset);
    if (!m_reply)
        return false;
    connect(m_reply, &QNetworkReply::finished, this, [this] {
        QNetworkReply *reply = std::exchange(m_reply, nullptr);
        reply->deleteLater();
        const int status = IsapiRequest::httpStatus(reply);
        const QByteArray body = reply->readAll();
        qCDebug(lcPtz) << reply->url().path() << status << body;
        if (status != 200)
            emit failed(errorOf(status, body));
        sendNext();
    });
    return true;
}

QList<IsapiRequest::FocusPath> PtzControl::focusPaths() const
{
    using Path = IsapiRequest::FocusPath;
    return m_proxy ? QList<Path>{Path::Proxy, Path::VideoInput, Path::Image}
                   : QList<Path>{Path::VideoInput, Path::Image};
}

PtzControl::Error PtzControl::errorOf(int status, const QByteArray &body)
{
    // 403 may mean both that the user must not and that the camera cannot do it.
    return status == 401                                     ? Error::LoginRejected
        : status == 403 && !body.contains("notSupport") ? Error::NotAllowed
        : status == 0                                        ? Error::Unreachable
                                                             : Error::Refused;
}

void PtzControl::callPreset(int id)
{
    if (!IsapiRequest::isPosition(id))
        return;
    move({}); // or the camera would not get there
    m_preset = id;
    if (!m_retry.isActive())
        sendNext();
}

// Some recorders claim that all of their 256 presets are set. Then only the names tell anything:
// "Preset 57" is a default, and so is the same in any other language, because many share it.
void PtzControl::markDoubtful(QList<Preset> &presets)
{
    const auto prefix = [](const Preset &preset) -> std::optional<QString> {
        const QString number = QString::number(preset.id);
        if (!preset.name.isEmpty() && !preset.name.endsWith(number))
            return std::nullopt;
        return preset.name.chopped(preset.name.isEmpty() ? 0 : number.size());
    };
    QHash<QString, int> counts;
    for (const Preset &preset : std::as_const(presets)) {
        if (const auto text = prefix(preset))
            ++counts[*text];
    }
    for (Preset &preset : presets) {
        const auto text = prefix(preset);
        preset.doubtful = text && counts.value(*text) > 64; // nobody sets that many
    }
}

void PtzControl::loadPresets() { askPresets(m_proxy); }

void PtzControl::askPresets(bool proxy)
{
    if (m_presetList)
        return;
    m_presetProxy = proxy;
    m_presetList = IsapiRequest::get(m_network, m_device, m_credentials,
                                     IsapiRequest::ptzPath(proxy)
                                         + QStringLiteral("/%1/presets").arg(presetChannel()));
    connect(m_presetList, &QNetworkReply::finished, this, [this, proxy] {
        QNetworkReply *reply = std::exchange(m_presetList, nullptr);
        reply->deleteLater();
        const int status = IsapiRequest::httpStatus(reply);
        const QByteArray body = reply->readAll();
        qCDebug(lcPtz).noquote() << reply->url().path() << status << body;
        // Some recorders offer the list at their own place only.
        if (status != 200 && status != 0 && proxy)
            return askPresets(false);
        QList<Preset> presets;
        if (status == 200) {
            for (const auto &record : IsapiMessages::records(body, "PTZPreset")) {
                const int id = record.value("id").toInt();
                // Tells whether the preset has been set; "1" is allowed as well.
                const QString enabled = record.value("enabled", "true").toLower();
                if ((enabled == u"true" || enabled == u"1") && IsapiRequest::isPosition(id))
                    presets.append({id, record.value("presetName")});
            }
        }
        std::ranges::sort(presets, {}, &Preset::id);
        markDoubtful(presets);
        emit presetsLoaded(presets);
    });
}

void PtzControl::sent(const Speed &speed, bool focus)
{
    QNetworkReply *reply = std::exchange(m_reply, nullptr);
    reply->deleteLater();
    const int status = IsapiRequest::httpStatus(reply);
    const QByteArray body = reply->readAll();
    qCDebug(lcPtz) << reply->url().path() << speed.pan << speed.tilt << speed.zoom << speed.focus
                   << status << (status == 200 ? QByteArray() : body);
    if (status == 200) {
        m_sent = speed;
        m_failures = 0;
        return sendNext();
    }
    const Error error = errorOf(status, body);
    const bool stopping = focus ? speed.focus == 0 : !speed.moves();
    const bool stood = focus ? m_sent.focus == 0 : !m_sent.moves();
    if (!stopping && error != Error::Unreachable && stood) {
        if (focus && error != Error::LoginRejected) {
            // Another place may be the right one for this device.
            m_focusPath = (m_focusPath + 1) % int(focusPaths().size());
            if (m_focusPath != 0)
                return sendNext();
        }
        m_wanted = {}; // it never moved
    } else if (!stopping) {
        // It may have arrived nevertheless, or an earlier movement is still going on.
        m_sent = speed;
        m_wanted = {};
    } else if (error == Error::LoginRejected || ++m_failures >= 10) {
        m_sent = speed; // nothing more can be done
        m_failures = 0;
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
    m_preset = 0;
    if (m_presetList) {
        m_presetList->disconnect(this);
        m_presetList->abort();
        m_presetList->deleteLater();
        m_presetList = nullptr;
    }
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
