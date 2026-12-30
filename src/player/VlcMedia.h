#pragma once

#include "core/StreamSource.h"

struct libvlc_instance_t;
struct libvlc_media_t;
class QObject;
class SpeedRelay;

namespace VlcMedia {

// Address, transport and login of an RTSP stream. If it has another speed, the relay for it is
// created as well; it belongs to the parent. The caller releases the result. Null: not possible.
libvlc_media_t *open(libvlc_instance_t *vlc, const StreamSource &source, QObject *parent,
                     SpeedRelay **relay = nullptr);
void addOption(libvlc_media_t *media, const QString &option);

} // namespace VlcMedia
