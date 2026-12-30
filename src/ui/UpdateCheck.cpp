#include "ui/UpdateCheck.h"

#include <QNetworkReply>
#include <QRegularExpression>

void UpdateCheck::start()
{
    QNetworkRequest request(address);
    // Where it leads to is the answer.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(8000);
    QNetworkReply *reply = m_network.head(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        static const QRegularExpression tag(QStringLiteral("/releases/tag/v(\\d+\\.\\d+\\.\\d+)$"));
        const QUrl target = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
        emit finished(QVersionNumber::fromString(tag.match(target.path()).captured(1)));
    });
}

QUrl UpdateCheck::page(const QVersionNumber &version)
{
    return QUrl(QStringLiteral("https://github.com/Tropby/HikView-PC/releases/tag/v") + version.toString());
}
