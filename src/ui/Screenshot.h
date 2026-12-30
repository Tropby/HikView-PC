#pragma once

#include "ui/GridView.h"

#include <QDateTime>
#include <QImage>
#include <QNetworkAccessManager>
#include <QStringList>

// Saves the current pictures of one or more cameras as files, all at once. Deletes itself
// afterwards.
class Screenshot : public QObject
{
    Q_OBJECT

public:
    struct Picture
    {
        LiveView *view;
        Camera camera;
        QDateTime time; // for the name of the file
        // Live, the camera is asked for a picture in full size. Without this, or if it sends none,
        // the picture on the screen is taken.
        std::optional<GridView::Access> access = {};
    };

    Screenshot(const QList<Picture> &pictures, const QString &folder, QObject *parent);
    void start();

    static QString defaultFolder();
    static QString fileName(const Camera &camera, const QDateTime &time); // without extension

signals:
    void finished(const QStringList &files, int failed);

private:
    void askCamera(const Picture &picture, const QString &file, const QImage &shown);
    void save(const QImage &image, const QString &file);
    void done(const QString &file); // empty: failed

    QList<Picture> m_pictures;
    QString m_folder;
    QNetworkAccessManager m_network;
    QStringList m_files;
    int m_failed = 0;
};
