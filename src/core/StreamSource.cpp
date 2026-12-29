#include "core/StreamSource.h"

QString StreamSource::channelPath(int channel, bool subStream)
{
    return QStringLiteral("/Streaming/Channels/%1").arg(channel * 100 + (subStream ? 2 : 1));
}
