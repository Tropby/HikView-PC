#include "isapi/MotionWatch.h"

#include "isapi/IsapiMessages.h"
#include "isapi/IsapiRequest.h"

#include <QLoggingCategory>
#include <QNetworkProxy>
#include <QNetworkReply>

#include <algorithm>
#include <utility>

using namespace std::chrono_literals;

// Shows the raw messages: set QT_LOGGING_RULES=hikview.motion.debug=true
Q_LOGGING_CATEGORY(lcMotion, "hikview.motion", QtInfoMsg)

namespace {

constexpr QByteArrayView startTag = "<EventNotificationAlert";
constexpr QByteArrayView endTag = "</EventNotificationAlert>";
constexpr qsizetype longestMessage = 256 * 1024;

} // namespace

bool AlertReader::Alert::isMotion() const
{
    for (const char *name : {"VMD", "PIR", "linedetection", "fielddetection", "regionEntrance",
                             "regionExiting"}) {
        if (type.compare(QLatin1StringView(name), Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

QList<AlertReader::Alert> AlertReader::read(const QByteArray &data)
{
    QList<Alert> alerts;
    m_buffer += data;
    for (;;) {
        const qsizetype start = m_buffer.indexOf(startTag);
        if (start < 0) {
            m_buffer = m_buffer.right(startTag.size() - 1); // it may have arrived in part
            break;
        }
        m_buffer.remove(0, start);
        const qsizetype end = m_buffer.indexOf(endTag);
        if (end < 0) {
            if (m_buffer.size() > longestMessage)
                m_buffer.clear();
            break;
        }
        const QByteArray xml = m_buffer.first(end + endTag.size());
        m_buffer.remove(0, xml.size());
        for (const auto &record : IsapiMessages::records(xml, "EventNotificationAlert")) {
            // Recorders use one name or the other for the cameras behind them.
            const int channel = record.value("channelID").toInt();
            const int behindRecorder = record.value("dynChannelID").toInt();
            alerts.append({channel > 0 && (channel <= 32 || behindRecorder <= 0) ? channel : behindRecorder,
                           record.value("eventType"), record.value("eventState") == u"active"});
        }
    }
    return alerts;
}

MotionWatch::MotionWatch(AccessLookup lookup, QObject *parent)
    : QObject(parent), m_lookup(std::move(lookup))
{
    m_expiry.setSingleShot(true);
    connect(&m_expiry, &QTimer::timeout, this, &MotionWatch::expire);
}

MotionWatch::~MotionWatch()
{
    for (const auto &source : m_sources)
        close(*source);
}

bool MotionWatch::isWatching(const Device &device) const
{
    return std::ranges::any_of(m_sources, [&](const auto &source) { return source->device.isSameAs(device); });
}

void MotionWatch::setDevices(const QList<Device> &devices)
{
    std::erase_if(m_sources, [&](const auto &source) {
        if (std::ranges::any_of(devices, [&](const Device &d) { return d.isSameAs(source->device); }))
            return false;
        close(*source);
        return true;
    });
    for (const Device &device : devices) {
        if (isWatching(device))
            continue;
        m_sources.push_back(std::make_unique<Source>());
        Source &source = *m_sources.back();
        source.device = device;
        source.network.setProxy(QNetworkProxy::NoProxy);
        source.retry.setSingleShot(true);
        connect(&source.retry, &QTimer::timeout, this, [this, &source] { open(source); });
        open(source);
    }
}

void MotionWatch::refreshDevice(const Device &device)
{
    for (const auto &source : m_sources) {
        if (source->device.isSameAs(device)) {
            close(*source);
            open(*source);
        }
    }
}

void MotionWatch::open(Source &source)
{
    const auto access = m_lookup(source.device);
    if (!access)
        return;
    source.reader = {};
    source.reply = IsapiRequest::watchEvents(source.network, access->device, access->credentials);
    connect(source.reply, &QNetworkReply::readyRead, this, [this, &source] { received(source); });
    connect(source.reply, &QNetworkReply::finished, this, [this, &source] { finished(source); });
}

void MotionWatch::close(Source &source)
{
    source.retry.stop();
    if (QNetworkReply *reply = std::exchange(source.reply, nullptr)) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    source.network.clearAccessCache(); // the login may be another one the next time
}

void MotionWatch::received(Source &source)
{
    const QByteArray data = source.reply->readAll();
    qCDebug(lcMotion).noquote() << source.device.host << data;
    if (IsapiRequest::httpStatus(source.reply) != 200)
        return;
    for (const auto &alert : source.reader.read(data)) {
        if (alert.active && alert.isMotion())
            report({source.device, alert.channel});
    }
}

void MotionWatch::finished(Source &source)
{
    QNetworkReply *reply = std::exchange(source.reply, nullptr);
    reply->deleteLater();
    const int status = IsapiRequest::httpStatus(reply);
    qCDebug(lcMotion) << source.device.host << status << reply->errorString();
    // The pictures prove that the login is right, so the account may lack the permission. Asking
    // again and again could lock it.
    if (status == 401 || status == 404 || IsapiRequest::isUntrusted(reply))
        return;
    // Some devices refuse for a while, for example if too many others are listening.
    const bool refused = status != 0 && status != 200;
    source.retry.start(refused ? 30 * retryTime : retryTime);
}

void MotionWatch::report(const Camera &camera)
{
    const auto known = std::ranges::find_if(
        m_motions, [&](const Motion &motion) { return motion.camera.isSameAs(camera); });
    if (known != m_motions.end()) {
        known->since.start();
        return;
    }
    m_motions.append({camera, {}});
    m_motions.last().since.start();
    if (!m_expiry.isActive())
        m_expiry.start(holdTime);
    emit changed();
}

void MotionWatch::expire()
{
    const bool ended = m_motions.removeIf(
        [](const Motion &motion) { return motion.since.elapsed() >= holdTime; }) > 0;
    qint64 oldest = 0;
    for (const Motion &motion : std::as_const(m_motions))
        oldest = std::max(oldest, motion.since.elapsed());
    if (!m_motions.isEmpty())
        m_expiry.start(int(std::max<qint64>(1, holdTime - oldest)));
    if (ended)
        emit changed();
}

bool MotionWatch::isMoving(const Camera &camera) const
{
    return std::ranges::any_of(m_motions, [&](const Motion &motion) {
        return motion.camera.isSameAs(camera) && isWatching(camera.device);
    });
}
