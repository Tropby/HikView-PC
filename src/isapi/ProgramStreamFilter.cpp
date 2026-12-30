#include "isapi/ProgramStreamFilter.h"

#include <algorithm>
#include <utility>

namespace {

constexpr qint64 wrap = qint64(1) << 33; // times have 33 bits
constexpr int ticks = 90'000;            // per second
constexpr qsizetype mostSkipped = 32 * 1024 * 1024; // kept in memory

enum StreamId : quint8 { End = 0xB9, Pack = 0xBA, Map = 0xBC, Private1 = 0xBD };
enum SoundType : char { ALaw = char(0x90), MuLaw = char(0x91) };

int byteAt(QByteArrayView data, qsizetype i) { return quint8(data.at(i)); }
int wordAt(QByteArrayView data, qsizetype i) { return byteAt(data, i) << 8 | byteAt(data, i + 1); }

qint64 wrapped(qint64 time) { return ((time % wrap) + wrap) % wrap; }

qint64 readTime(QByteArrayView data, qsizetype i)
{
    return qint64(byteAt(data, i) >> 1 & 7) << 30 | byteAt(data, i + 1) << 22
        | (byteAt(data, i + 2) >> 1) << 15 | byteAt(data, i + 3) << 7 | byteAt(data, i + 4) >> 1;
}

// Of a pack header; -1: damaged
qint64 packTime(QByteArrayView packet)
{
    const auto byte = [&](int i) { return qint64(byteAt(packet, 4 + i)); };
    if ((byte(0) & 0xC4) != 0x44 || !(byte(2) & 4) || !(byte(4) & 4))
        return -1;
    return (byte(0) >> 3 & 7) << 30 | (byte(0) & 3) << 28 | byte(1) << 20 | (byte(2) >> 3) << 15
        | (byte(2) & 3) << 13 | byte(3) << 5 | byte(4) >> 3;
}

void writeTime(QByteArray &data, qsizetype i, qint64 time)
{
    data[i] = char((data.at(i) & 0xF0) | (time >> 30 & 7) << 1 | 1);
    data[i + 1] = char(time >> 22);
    data[i + 2] = char((time >> 15 & 0x7F) << 1 | 1);
    data[i + 3] = char(time >> 7);
    data[i + 4] = char((time & 0x7F) << 1 | 1);
}

// ITU-T G.711
int decoded(quint8 code, bool aLaw)
{
    code = aLaw ? code ^ 0x55 : quint8(~code);
    const int exponent = code >> 4 & 7;
    int value = (code & 15) << 4;
    if (aLaw) {
        value += exponent > 0 ? 0x108 : 8;
        if (exponent > 1)
            value <<= exponent - 1;
        return code & 0x80 ? value : -value;
    }
    value = ((value >> 1) + 0x84) << exponent;
    return code & 0x80 ? 0x84 - value : value - 0x84;
}

} // namespace

std::chrono::milliseconds ProgramStreamFilter::covered() const
{
    return std::chrono::milliseconds(m_first ? wrapped(m_last + m_shift - *m_first) * 1000 / ticks : 0);
}

void ProgramStreamFilter::nextPiece(std::chrono::milliseconds from,
                                    std::optional<std::chrono::milliseconds> to)
{
    m_rest.clear();
    m_scanned = m_pack = 0;
    m_pieceLast.reset();
    m_pieceTime = m_restTime = 0;
    m_pastEnd = false;
    m_from = from.count() * ticks / 1000;
    m_to.reset();
    if (to)
        m_to = to->count() * ticks / 1000;
    m_skipping = m_from > 0;
}

// Where a pack lies in relation to the wanted part.
ProgramStreamFilter::Place ProgramStreamFilter::place(QByteArrayView packHeader)
{
    const qint64 time = packTime(packHeader);
    if (time >= 0) {
        const qint64 step = m_pieceLast ? wrapped(time - *m_pieceLast) : 0;
        m_pieceTime += step > 10 * ticks ? ticks / 25 : step; // the clock has started anew
        m_pieceLast = time;
    }
    return m_pieceTime < m_from ? Place::Before : m_to && m_pieceTime > *m_to ? Place::Behind : Place::Inside;
}

QByteArray ProgramStreamFilter::add(QByteArrayView data)
{
    if (m_pastEnd)
        return {};
    m_rest += data;
    const QByteArrayView all(m_rest);
    QByteArray out;
    out.reserve(m_rest.size());
    qsizetype position = std::exchange(m_scanned, 0);
    qsizetype pack = std::exchange(m_pack, 0);
    qsizetype keep = 0; // while skipping: from here on
    while (m_usable) {
        const qsizetype start = all.indexOf(QByteArrayView("\0\0\1", 3), position);
        if (start < 0) {
            position = std::max(position, all.size() - 2);
            break;
        }
        position = start;
        if (all.size() < start + 14)
            break; // incomplete; the shortest packets are only at the very end
        const int id = byteAt(all, start + 3);
        if (id <= End || (!m_first && !m_skipping && id != Pack)) {
            position += 3;
            continue;
        }
        const qsizetype size = id == Pack ? 14 + (byteAt(all, start + 13) & 7)
                                          : 6 + wordAt(all, start + 4);
        if (all.size() < start + size)
            break;
        const QByteArrayView packet = all.sliced(start, size);
        if (id == Pack) {
            pack = start;
            const Place where = m_skipping || m_to ? place(packet) : Place::Inside;
            if (where == Place::Behind) {
                m_pastEnd = true;
                break;
            }
            if (m_skipping && where == Place::Inside) {
                m_skipping = false;
                m_from = 0;
                position = keep; // now for real
                m_pieceTime = m_restTime;
                m_pieceLast.reset();
                continue;
            }
        }
        // Recorders send a map ahead of every complete picture. Without one there has to be a limit.
        if (m_skipping && (id == Map || (id == Pack && pack - keep > mostSkipped))) {
            keep = pack;
            m_restTime = m_pieceTime;
        }
        if (m_skipping) {
            position += size;
            continue;
        }
        const bool picture = (id & 0xF0) == 0xE0;
        const bool audio = (id & 0xE0) == 0xC0;
        if (id == Pack) {
            packHeader(packet.toByteArray(), out);
        } else if (id == Map) {
            streamMap(packet);
            out += packet;
        } else if (picture && size == 6) {
            m_usable = false; // length left open, which is not allowed here
        } else if ((picture || audio) && size >= 9 && size >= 9 + byteAt(packet, 8)) {
            const char type = audio ? m_soundTypes[id & 0x1F] : 0;
            if (type == ALaw || type == MuLaw) {
                sound(packet, out);
            } else {
                QByteArray copy = packet.toByteArray();
                shiftTimes(copy);
                out += copy;
            }
        }
        position += size;
    }
    if (m_skipping) {
        m_scanned = position - keep;
        m_pack = pack - keep;
        position = keep;
    }
    m_rest.remove(0, position);
    return out;
}

void ProgramStreamFilter::packHeader(QByteArray packet, QByteArray &out)
{
    const qint64 time = packTime(packet);
    if (time < 0)
        return;
    if (!m_first) {
        m_shift = ticks - time;
        m_first = ticks;
    } else if (wrapped(time - m_last) > 10 * ticks) {
        m_shift += m_last + ticks / 25 - time; // the clock has started anew
    }
    m_last = time;
    const qint64 shifted = wrapped(time + m_shift);
    packet[4] = char(0x44 | (shifted >> 30 & 7) << 3 | (shifted >> 28 & 3));
    packet[5] = char(shifted >> 20);
    packet[6] = char((shifted >> 15 & 31) << 3 | 4 | (shifted >> 13 & 3));
    packet[7] = char(shifted >> 5);
    packet[8] = char((shifted & 31) << 3 | 4 | (packet.at(8) & 3));
    out += packet;
}

void ProgramStreamFilter::streamMap(QByteArrayView packet)
{
    if (packet.size() < 12)
        return;
    qsizetype i = 12 + wordAt(packet, 8);
    const qsizetype end = packet.size() - 4; // checksum
    while (i + 4 <= end) {
        const int id = byteAt(packet, i + 1);
        if ((id & 0xE0) == 0xC0)
            m_soundTypes[id & 0x1F] = packet.at(i);
        i += 4 + wordAt(packet, i + 2);
    }
}

void ProgramStreamFilter::shiftTimes(QByteArray &packet) const
{
    const int flags = byteAt(packet, 7) >> 6;
    const int header = byteAt(packet, 8);
    if (flags >= 2 && header >= 5)
        writeTime(packet, 9, wrapped(readTime(packet, 9) + m_shift));
    if (flags == 3 && header >= 10)
        writeTime(packet, 14, wrapped(readTime(packet, 14) + m_shift));
}

// Writes the sound the way DVDs contain it. They know no 8 kHz, so every sample is stretched to
// four at 32 kHz.
void ProgramStreamFilter::sound(QByteArrayView packet, QByteArray &out) const
{
    constexpr int factor = 4;
    constexpr qsizetype most = 4000; // samples in one packet
    const bool aLaw = m_soundTypes[byteAt(packet, 3) & 0x1F] == ALaw;
    const bool timed = byteAt(packet, 7) >> 6 >= 2 && byteAt(packet, 8) >= 5;
    qint64 time = timed ? readTime(packet, 9) + m_shift : 0;
    for (QByteArrayView rest = packet.sliced(9 + byteAt(packet, 8)); !rest.isEmpty();) {
        const QByteArrayView samples = rest.first(std::min(rest.size(), most));
        rest = rest.sliced(samples.size());
        QByteArray header("\0\0\1\xBD\0\0\x80\0\0", 9);
        if (timed) {
            header[7] = char(0x80);
            header[8] = 5;
            header += QByteArray("\x20\0\0\0\0", 5);
            writeTime(header, 9, wrapped(time));
            time += samples.size() * ticks / 8000;
        }
        // Sub stream, number of frames, position of the first; 16 bits, 32 kHz, one channel
        header += QByteArray("\xA0\1\0\4\0\x30\x80", 7);
        const qsizetype length = header.size() - 6 + samples.size() * factor * 2;
        header[4] = char(length >> 8);
        header[5] = char(length);
        out += header;
        for (const char code : samples) {
            const int value = decoded(quint8(code), aLaw);
            for (int i = 0; i < factor; ++i) {
                out += char(value >> 8);
                out += char(value);
            }
        }
    }
}
