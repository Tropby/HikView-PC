#pragma once

#include <QByteArray>

#include <chrono>
#include <optional>

// Turns the MPEG program stream of a recorder, piece by piece, into one that libVLC understands:
// - what the manufacturer adds is left out,
// - the times go on evenly where the recorder starts anew with every file on its disk,
// - G.711 sound becomes uncompressed sound, since libVLC does not know the former in such files.
class ProgramStreamFilter
{
public:
    QByteArray add(QByteArrayView data);
    void endOfPiece() { m_rest.clear(); } // what follows is a new stream

    bool hasStarted() const { return m_first.has_value(); }
    bool isUsable() const { return m_usable; }
    std::chrono::milliseconds covered() const;

private:
    void packHeader(QByteArray packet, QByteArray &out);
    void streamMap(QByteArrayView packet);
    void sound(QByteArrayView packet, QByteArray &out) const;
    void shiftTimes(QByteArray &packet) const;

    QByteArray m_rest;
    // All in 1/90000 seconds
    std::optional<qint64> m_first; // in the result
    qint64 m_last = 0;             // as received
    qint64 m_shift = 0;
    char m_soundTypes[32] = {};
    bool m_usable = true;
};
