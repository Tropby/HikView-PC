#include "ui/Screenshot.h"

#include "isapi/IsapiRequest.h"
#include "ui/LiveView.h"
#include "ui/PlaybackView.h"

#include <QDir>
#include <QFile>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QStandardPaths>

Screenshot::Screenshot(const QList<Picture> &pictures, const QString &folder, QObject *parent)
    : QObject(parent), m_pictures(pictures), m_folder(folder)
{
    m_network.setProxy(QNetworkProxy::NoProxy);
}

QString Screenshot::defaultFolder()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation))
        .filePath(QStringLiteral("HikView-PC"));
}

QString Screenshot::fileName(const Camera &camera, const QDateTime &time)
{
    return PlaybackView::fileName(camera) + time.toString(QStringLiteral(" yyyy-MM-ddTHH-mm-ss"));
}

void Screenshot::start()
{
    QDir().mkpath(m_folder);
    const QDir folder(m_folder);
    QStringList taken;
    const auto isTaken = [&](const QString &name) {
        return taken.contains(name, Qt::CaseInsensitive)
            || folder.exists(name + QStringLiteral(".png")) || folder.exists(name + QStringLiteral(".jpg"));
    };
    QList<LiveView *> views;
    for (const Picture &picture : std::as_const(m_pictures))
        views << picture.view;
    const auto shown = LiveView::pictures(views); // all of the same moment
    for (qsizetype i = 0; i < m_pictures.size(); ++i) {
        const Picture &picture = m_pictures.at(i);
        const QString wanted = fileName(picture.camera, picture.time);
        QString name = wanted;
        for (int number = 2; isTaken(name); ++number)
            name = QStringLiteral("%1 (%2)").arg(wanted).arg(number);
        taken << name;
        if (picture.access)
            askCamera(picture, folder.filePath(name), shown.at(i));
        else
            save(shown.at(i), folder.filePath(name));
    }
}

void Screenshot::askCamera(const Picture &picture, const QString &file, const QImage &shown)
{
    QNetworkReply *reply = IsapiRequest::get(
        m_network, picture.access->device, picture.access->credentials,
        QStringLiteral("/ISAPI/Streaming/channels/%1/picture").arg(picture.camera.channel * 100 + 1));
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, file, shown] {
                reply->deleteLater();
                const QByteArray data = reply->readAll();
                if (reply->error() != QNetworkReply::NoError || !data.startsWith("\xFF\xD8"))
                    return save(shown, file);
                QFile target(file + QStringLiteral(".jpg"));
                const bool saved = target.open(QIODevice::WriteOnly)
                    && target.write(data) == data.size() && target.flush();
                done(saved ? target.fileName() : QString());
            });
}

void Screenshot::save(const QImage &image, const QString &file)
{
    const QString target = file + QStringLiteral(".png");
    done(!image.isNull() && image.save(target) ? target : QString());
}

void Screenshot::done(const QString &file)
{
    if (file.isEmpty())
        ++m_failed;
    else
        m_files << file;
    if (m_files.size() + m_failed < m_pictures.size())
        return;
    deleteLater();
    emit finished(m_files, m_failed);
}
