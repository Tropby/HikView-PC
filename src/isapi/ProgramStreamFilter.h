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
    // What follows is a new stream. Only the given part of it is wanted, counted from its
    // beginning; it starts with the last complete picture before that.
    void nextPiece(std::chrono::milliseconds from = {}, std::optional<std::chrono::milliseconds> to = {});
    bool isPastEnd() const { return m_pastEnd; } // of the wanted part

    bool hasPacks() const { return m_first || m_pieceLast; } // otherwise it is something else
    bool hasStarted() const { return m_first.has_value(); }
    bool isUsable() const { return m_usable; }
    std::chrono::milliseconds covered() const;

private:
    enum class Place { Before, Inside, Behind };
    Place place(QByteArrayView packHeader);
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

    // The wanted part of the piece; times count from its beginning
    qint64 m_from = 0;
    std::optional<qint64> m_to;
    std::optional<qint64> m_pieceLast; // as received
    qint64 m_pieceTime = 0;
    bool m_skipping = false;
    bool m_pastEnd = false;
    // While skipping, m_rest begins with the latest complete picture.
    qint64 m_restTime = 0;
    qsizetype m_scanned = 0; // how much of it has already been looked at
    qsizetype m_pack = 0;    // where its last pack begins
};
