#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QUrl>
#include <QVersionNumber>

// Asks GitHub which version is the latest one. Nothing is downloaded, and nothing is sent about
// this program or the devices.
class UpdateCheck : public QObject
{
    Q_OBJECT

public:
    explicit UpdateCheck(QObject *parent = nullptr) : QObject(parent) {}

    void start();
    static QUrl page(const QVersionNumber &version);
    // Leads to the page of the latest version. Tests use another one.
    static inline QUrl address{QStringLiteral("https://github.com/Tropby/HikView-PC/releases/latest")};

signals:
    void finished(const QVersionNumber &latest); // null: could not be found out

private:
    QNetworkAccessManager m_network;
};
