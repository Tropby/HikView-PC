#include "player/VlcMedia.h"

#include "player/SpeedRelay.h"

#include <vlc/vlc.h>

libvlc_media_t *VlcMedia::open(libvlc_instance_t *vlc, const StreamSource &source, QObject *parent,
                               SpeedRelay **createdRelay)
{
    QUrl url = source.url;
    if (source.speed != 1) {
        auto *relay = new SpeedRelay(url.host(), quint16(url.port(554)), source.speed, parent);
        if (createdRelay)
            *createdRelay = relay;
        const quint16 port = relay->listen();
        if (port == 0)
            return nullptr;
        url.setHost(QStringLiteral("127.0.0.1"));
        url.setPort(port);
    }
    libvlc_media_t *media = libvlc_media_new_location(vlc, url.toEncoded().constData());
    if (!media)
        return nullptr;
    addOption(media, QStringLiteral(":rtsp-tcp"));
    if (!source.user.isEmpty()) {
        addOption(media, QStringLiteral(":rtsp-user=") + source.user);
        addOption(media, QStringLiteral(":rtsp-pwd=") + source.password);
    }
    return media;
}

void VlcMedia::addOption(libvlc_media_t *media, const QString &option)
{
    libvlc_media_add_option(media, option.toUtf8().constData());
}
