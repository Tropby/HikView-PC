#include "player/FrameReader.h"

#include "player/SpeedRelay.h"
#include "player/VlcMedia.h"

#include <vlc/vlc.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>

namespace {

constexpr int columns = 64;
constexpr int rows = 36;
constexpr size_t maxBytes = 500'000'000; // about 40 pictures in 4K, 160 in full HD
constexpr int usualRate = 25;

} // namespace

// Filled by libVLC's threads until it is complete.
struct FrameReader::Store
{
    std::mutex mutex;
    Sample known;
    double expected = 0; // number of the picture
    bool backwards = false;
    QSize size;
    int pitch = 0;
    int lines = 0;
    libvlc_media_t *media = nullptr;
    bool sizeKnown = false;
    std::shared_ptr<Frame> next;
    std::deque<std::shared_ptr<const Frame>> frames;
    size_t dropped = 0; // before the first one in frames
    size_t best = 0;    // counts the dropped ones as well
    double difference = 0;
    bool complete = false;

    ~Store() { if (media) libvlc_media_release(media); }
    void lookUpSize();
    void add(std::shared_ptr<const Frame> frame);
};

// Decoders work with a few more lines and columns than there are to see.
void FrameReader::Store::lookUpSize()
{
    libvlc_media_track_t **tracks = nullptr;
    const unsigned count = libvlc_media_tracks_get(media, &tracks);
    for (unsigned i = 0; i < count; ++i) {
        if (tracks[i]->i_type != libvlc_track_video)
            continue;
        const QSize visible(int(tracks[i]->video->i_width), int(tracks[i]->video->i_height));
        if (visible.isEmpty() || visible.width() > size.width() || visible.height() > size.height())
            continue;
        size = visible;
        sizeKnown = true;
        break;
    }
    if (count > 0)
        libvlc_media_tracks_release(tracks, count);
}

void FrameReader::Store::add(std::shared_ptr<const Frame> frame)
{
    // libVLC shows a picture again if the following one takes long.
    if (complete || (!frames.empty() && frames.back()->data == frame->data))
        return;
    const size_t number = dropped + frames.size();
    // Among equal pictures the one at the expected time is taken.
    const double here = known.difference(*frame) + 0.002 * std::abs(double(number) - expected);
    if (frames.empty() || here < difference) {
        difference = here;
        best = number;
    }
    const size_t bytes = frame->data.size();
    frames.push_back(std::move(frame));

    const bool certain = double(number) > expected + usualRate;
    const size_t after = number - best;
    if (certain && after >= size_t(backwards ? 3 : 2 * usualRate)) {
        complete = true;
    } else if ((frames.size() + 1) * bytes > maxBytes) {
        if (best - dropped <= (backwards ? 0u : 2u)) {
            complete = true;
        } else {
            frames.pop_front();
            ++dropped;
        }
    }
}

FrameReader::Sample FrameReader::Sample::of(const QImage &image, const QRectF &area)
{
    Sample sample;
    sample.section = area & QRectF(0, 0, 1, 1);
    if (image.isNull() || sample.section.isEmpty())
        return sample;
    const double x = image.width() / area.width();
    const double y = image.height() / area.height();
    const QRect part = QRectF((sample.section.x() - area.x()) * x, (sample.section.y() - area.y()) * y,
                              sample.section.width() * x, sample.section.height() * y)
                           .toRect() & image.rect();
    const QImage small = image.copy(part)
                             .scaled(columns, rows, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                             .convertToFormat(QImage::Format_RGB32);
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column)
            sample.values += char(qGray(small.pixel(column, row)));
    }
    return sample;
}

double FrameReader::Sample::difference(const Frame &frame) const
{
    if (values.size() != columns * rows)
        return 0;
    constexpr int points = 4; // in each cell and direction
    const auto place = [](double from, double length, int cell, int cells, int point, int all) {
        const double part = (cell + (point + 0.5) / points) / cells;
        return std::clamp(int((from + length * part) * all), 0, all - 1);
    };
    std::array<int, columns * points> across;
    for (int i = 0; i < int(across.size()); ++i)
        across[i] = place(section.x(), section.width(), i / points, columns, i % points, frame.size.width());
    double sum = 0;
    for (int row = 0; row < rows; ++row) {
        std::array<int, columns> cells{};
        for (int point = 0; point < points; ++point) {
            const uchar *line = frame.data.data()
                + qsizetype(frame.pitch)
                    * place(section.y(), section.height(), row, rows, point, frame.size.height());
            for (int i = 0; i < int(across.size()); ++i)
                cells[i / points] += line[across[i]];
        }
        for (int column = 0; column < columns; ++column) {
            const double grey = (double(cells[column]) / (points * points) - 16) * 255 / 219;
            sum += std::abs(std::clamp(grey, 0.0, 255.0) - uchar(values[row * columns + column]));
        }
    }
    return sum / (columns * rows);
}

QImage FrameReader::Frame::image() const
{
    QImage result(size, QImage::Format_RGB32);
    if (result.isNull())
        return result;
    // Large pictures use BT.709, small ones BT.601. Factors times 65536.
    const bool large = size.height() >= 720;
    const int redV = large ? 117489 : 104597;
    const int greenU = large ? 13975 : 25675;
    const int greenV = large ? 34925 : 53279;
    const int blueU = large ? 138438 : 132201;
    const int halfPitch = pitch / 2;
    const uchar *firstU = data.data() + qsizetype(pitch) * lines;
    const uchar *firstV = firstU + qsizetype(halfPitch) * (lines / 2);
    const auto limited = [](int value) { return std::clamp(value >> 16, 0, 255); };
    for (int y = 0; y < size.height(); ++y) {
        const uchar *luma = data.data() + qsizetype(pitch) * y;
        const uchar *u = firstU + qsizetype(halfPitch) * (y / 2);
        const uchar *v = firstV + qsizetype(halfPitch) * (y / 2);
        auto *target = reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x = 0; x < size.width(); ++x) {
            const int grey = (luma[x] - 16) * 76309 + 32768;
            const int blue = u[x / 2] - 128;
            const int red = v[x / 2] - 128;
            target[x] = qRgb(limited(grey + redV * red), limited(grey - greenU * blue - greenV * red),
                             limited(grey + blueU * blue));
        }
    }
    return result;
}

FrameReader::FrameReader(const StreamSource &source, const Sample &known, double expected,
                         bool backwards, QObject *parent)
    : QObject(parent), m_source(source), m_store(std::make_shared<Store>())
{
    m_store->known = known;
    m_store->expected = expected * usualRate;
    m_store->backwards = backwards;
    m_timer.setInterval(50);
    connect(&m_timer, &QTimer::timeout, this, &FrameReader::supervise);
}

FrameReader::~FrameReader()
{
    blockSignals(true);
    stop(Error::NoData);
}

void FrameReader::start()
{
    // Every picture counts, no matter how late it is.
    const std::array args{"--quiet", "--no-osd", "--no-spu", "--no-audio", "--no-drop-late-frames",
                          "--no-skip-frames"};
    m_vlc = libvlc_new(int(args.size()), args.data());
    libvlc_media_t *media = m_vlc ? VlcMedia::open(m_vlc, m_source, this, &m_relay) : nullptr;
    if (media) {
        VlcMedia::addOption(media, QStringLiteral(":network-caching=300"));
        VlcMedia::addOption(media, QStringLiteral(":avcodec-hw=none"));
        VlcMedia::addOption(media, QStringLiteral(":no-avcodec-hurry-up"));
        m_player = libvlc_media_player_new_from_media(media);
        m_store->media = media;
    }
    if (!m_player)
        return stop(Error::EngineFailed);
    installCallbacks();
    m_sinceProgress.start();
    m_timer.start();
    if (libvlc_media_player_play(m_player) != 0)
        stop(Error::EngineFailed);
}

void FrameReader::installCallbacks()
{
    // Asked for a login although it was given one: it was refused. Never try again.
    libvlc_dialog_cbs dialogs{};
    dialogs.pf_display_login = [](void *self, libvlc_dialog_id *id, const char *, const char *,
                                  const char *, bool) {
        auto *reader = static_cast<FrameReader *>(self);
        QMetaObject::invokeMethod(reader, [reader] { reader->stop(Error::LoginRejected); },
                                  Qt::QueuedConnection);
        libvlc_dialog_dismiss(id);
    };
    dialogs.pf_cancel = [](void *, libvlc_dialog_id *id) { libvlc_dialog_dismiss(id); };
    libvlc_dialog_set_callbacks(m_vlc, &dialogs, this);

    libvlc_event_manager_t *events = libvlc_media_player_event_manager(m_player);
    libvlc_event_attach(events, libvlc_MediaPlayerEncounteredError, &FrameReader::onVlcEvent, this);
    libvlc_event_attach(events, libvlc_MediaPlayerEndReached, &FrameReader::onVlcEvent, this);

    libvlc_video_set_format_callbacks(
        m_player,
        [](void **opaque, char *chroma, unsigned *width, unsigned *height, unsigned *pitches,
           unsigned *lines) -> unsigned {
            auto *store = static_cast<Store *>(*opaque);
            const std::lock_guard lock(store->mutex);
            std::memcpy(chroma, "I420", 4);
            store->size = QSize(int(*width), int(*height));
            store->pitch = int((*width + 63) / 64 * 64);
            store->lines = int((*height + 31) / 32 * 32);
            pitches[0] = unsigned(store->pitch);
            pitches[1] = pitches[2] = pitches[0] / 2;
            lines[0] = unsigned(store->lines);
            lines[1] = lines[2] = lines[0] / 2;
            return 1;
        },
        nullptr);
    libvlc_video_set_callbacks(
        m_player,
        [](void *opaque, void **planes) -> void * {
            auto *store = static_cast<Store *>(opaque);
            const std::lock_guard lock(store->mutex);
            const size_t large = size_t(store->pitch) * size_t(store->lines);
            auto frame = std::make_shared<Frame>();
            if (!store->sizeKnown)
                store->lookUpSize();
            frame->size = store->size;
            frame->pitch = store->pitch;
            frame->lines = store->lines;
            frame->data.resize(large + large / 2);
            planes[0] = frame->data.data();
            planes[1] = frame->data.data() + large;
            planes[2] = frame->data.data() + large + large / 4;
            store->next = std::move(frame);
            return nullptr;
        },
        nullptr,
        [](void *opaque, void *) {
            auto *store = static_cast<Store *>(opaque);
            const std::lock_guard lock(store->mutex);
            if (store->next)
                store->add(std::exchange(store->next, nullptr));
        },
        m_store.get());
}

// Runs on a libVLC thread.
void FrameReader::onVlcEvent(const libvlc_event_t *, void *self)
{
    auto *reader = static_cast<FrameReader *>(self);
    QMetaObject::invokeMethod(reader, [reader] { reader->stop(Error::None); }, Qt::QueuedConnection);
}

void FrameReader::supervise()
{
    bool complete = false;
    size_t count = 0;
    {
        const std::lock_guard lock(m_store->mutex);
        complete = m_store->complete;
        count = m_store->dropped + m_store->frames.size();
    }
    if (complete)
        return stop(Error::None);
    if (count != m_count) {
        m_count = count;
        m_sinceProgress.start();
    } else if (m_sinceProgress.elapsed() > (count > 0 ? 2500 : 10'000)) {
        stop(Error::None); // the end of a recording is often not announced
    }
}

void FrameReader::stop(Error error)
{
    if (std::exchange(m_stopped, true))
        return;
    m_timer.stop();
    if (m_player) {
        libvlc_event_manager_t *events = libvlc_media_player_event_manager(m_player);
        libvlc_event_detach(events, libvlc_MediaPlayerEncounteredError, &FrameReader::onVlcEvent, this);
        libvlc_event_detach(events, libvlc_MediaPlayerEndReached, &FrameReader::onVlcEvent, this);
    }
    if (m_relay && m_relay->frameRate() > 0)
        m_frameRate = std::clamp(m_relay->frameRate(), 1.0, 120.0);
    if (m_vlc)
        libvlc_dialog_set_callbacks(m_vlc, nullptr, nullptr);
    {
        const std::lock_guard lock(m_store->mutex);
        m_store->complete = true;
        if (error == Error::None && !m_store->frames.empty()) {
            m_frames.assign(m_store->frames.begin(), m_store->frames.end());
            m_known = int(m_store->best - m_store->dropped);
            m_first = m_store->best == 0;
        }
        m_store->frames.clear();
    }
    // Stopping may block on the network.
    std::thread([store = m_store, player = m_player, vlc = m_vlc] {
        if (player) {
            libvlc_media_player_stop(player);
            libvlc_media_player_release(player);
        }
        if (vlc)
            libvlc_release(vlc);
    }).detach();
    if (error == Error::None && m_frames.empty())
        error = Error::NoData;
    QMetaObject::invokeMethod(this, [this, error] { emit finished(error); }, Qt::QueuedConnection);
}
