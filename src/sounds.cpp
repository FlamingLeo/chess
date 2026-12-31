#include "sounds.h"

#include <QFile>
#include <QtEndian>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <pulse/pulseaudio.h>

using namespace chess;

std::vector<Sound> soundsAfterMove(Board &board, bool byUser)
{
    const Move m = board.lastMove();
    Sound sound = byUser ? Sound::MoveSelf : Sound::MoveOpponent;
    if (board.inCheck())
        sound = Sound::Check;
    else if (m.promotion)
        sound = Sound::Promote;
    else if (m.isCapture())
        sound = Sound::Capture;
    else if (m.flags & Castling)
        sound = Sound::Castle;
    std::vector<Sound> sounds{sound};
    if (board.result() != Result::Ongoing)
        sounds.push_back(Sound::GameEnd);
    return sounds;
}

std::vector<qint16> soundClip(Sound sound)
{
    static const char *const names[SoundCount] = {"move-self", "move-opponent", "capture",  "castle",  "promote",   "move-check",
                                                  "game-start", "game-end",      "illegal", "premove", "tenseconds", "notify"};
    QFile file(QString(":/sounds/%1.pcm").arg(names[int(sound)]));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray bytes = file.readAll();
    std::vector<qint16> samples(bytes.size() / sizeof(qint16));
    qFromLittleEndian<qint16>(bytes.constData(), qsizetype(samples.size()), samples.data());
    return samples;
}

SoundMixer::SoundMixer(QObject *parent)
    : QObject(parent)
{
    for (int i = 0; i < SoundCount; ++i)
        clips_[i] = soundClip(Sound(i));
}

void SoundMixer::start(Sound sound)
{
    {
        std::lock_guard lock(mutex_);
        voices_.push_back({sound, 0});
    }
    emit started(sound);
}

void SoundMixer::mix(qint16 *out, size_t count)
{
    std::lock_guard lock(mutex_);
    // add up the voices, clip at full scale, then drop the ones that ended
    for (size_t i = 0; i < count; ++i) {
        int sum = 0;
        for (const Voice &v : voices_) {
            const auto &clip = clips_[size_t(v.sound)];
            if (v.position + i < clip.size())
                sum += clip[v.position + i];
        }
        out[i] = qint16(std::clamp(sum, -32768, 32767));
    }
    for (Voice &v : voices_)
        v.position += count;
    std::erase_if(voices_, [this](const Voice &v) { return v.position >= clips_[size_t(v.sound)].size(); });
}

// lives on libpulse's thread, which runs the callbacks with the loop's lock held; every 200 ms checks that the
// connection and the stream are up and that the stream takes samples, and opens what is not again, at most once a
// second
struct AudioFeed::Worker {
    Source source;
    int bufferMs = 0;
    double volume = 1;
    pa_threaded_mainloop *loop = nullptr;
    pa_time_event *timer = nullptr;
    pa_context *context = nullptr;
    pa_stream *stream = nullptr;
    pa_usec_t lastTry = 0, lastTaken = 0;
    bool settled = false;  // the first connection is open or failed
    bool warned = false;   // the lost connection was reported
    std::atomic<bool> running = false;

    static constexpr pa_usec_t checkEvery = 200 * PA_USEC_PER_MSEC;
    static constexpr pa_sample_spec spec = {PA_SAMPLE_S16NE, SoundRate, SoundChannels};

    void connect()
    {
        lastTry = pa_rtclock_now();
        pa_proplist *properties = pa_proplist_new();
        pa_proplist_sets(properties, PA_PROP_APPLICATION_NAME, "Chess");
        context = pa_context_new_with_proplist(pa_threaded_mainloop_get_api(loop), nullptr, properties);
        pa_proplist_free(properties);
        if (!context) {
            lost();
            return;
        }
        pa_context_set_state_callback(context, &Worker::contextChanged, this);
        if (pa_context_connect(context, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) < 0)
            lost();
    }

    void disconnect()
    {
        close();
        if (!context)
            return;
        pa_context_set_state_callback(context, nullptr, nullptr);
        pa_context_disconnect(context);
        pa_context_unref(context);
        context = nullptr;
    }

    void open()
    {
        lastTry = lastTaken = pa_rtclock_now();
        stream = pa_stream_new(context, "Sounds", &spec, nullptr);
        if (!stream) {
            settled = true;
            return;
        }
        pa_stream_set_state_callback(stream, &Worker::streamChanged, this);
        pa_stream_set_write_callback(stream, &Worker::write, this);
        const pa_buffer_attr buffer = {.maxlength = uint32_t(-1),
                                       .tlength = uint32_t(pa_usec_to_bytes(pa_usec_t(bufferMs) * PA_USEC_PER_MSEC, &spec)),
                                       .prebuf = uint32_t(-1),
                                       .minreq = uint32_t(-1),
                                       .fragsize = uint32_t(-1)};
        if (pa_stream_connect_playback(stream, nullptr, &buffer, PA_STREAM_ADJUST_LATENCY, nullptr, nullptr) < 0) {
            close();
            settled = true;
        }
    }

    void close()
    {
        running = false;
        if (!stream)
            return;
        pa_stream_set_state_callback(stream, nullptr, nullptr);
        pa_stream_set_write_callback(stream, nullptr, nullptr);
        if (PA_STREAM_IS_GOOD(pa_stream_get_state(stream)) && pa_context_get_state(context) == PA_CONTEXT_READY)
            pa_stream_disconnect(stream);
        pa_stream_unref(stream);
        stream = nullptr;
    }

    void lost()
    {
        running = false;
        settled = true;
        if (!warned)
            qWarning("No connection to the sound server (%s); trying again every second.", context ? pa_strerror(pa_context_errno(context)) : "no memory");
        warned = true;
    }

    void check()
    {
        const pa_usec_t now = pa_rtclock_now();
        const pa_context_state_t state = context ? pa_context_get_state(context) : PA_CONTEXT_FAILED;
        if (!PA_CONTEXT_IS_GOOD(state)) {
            if (now - lastTry >= PA_USEC_PER_SEC) {
                disconnect();
                connect();
            }
            return;
        }
        if (state != PA_CONTEXT_READY)
            return;
        if (!stream || !PA_STREAM_IS_GOOD(pa_stream_get_state(stream))) {
            if (now - lastTry >= PA_USEC_PER_SEC) {
                close();
                open();
            }
        } else if (pa_stream_get_state(stream) == PA_STREAM_READY && now - lastTaken >= PA_USEC_PER_SEC) {
            qWarning("The sound output took nothing for 1 s; opening it again.");
            close();
            open();
        }
    }

    static void contextChanged(pa_context *context, void *data)
    {
        auto *w = static_cast<Worker *>(data);
        const pa_context_state_t state = pa_context_get_state(context);
        if (state == PA_CONTEXT_READY) {
            w->warned = false;
            w->open();
        } else if (!PA_CONTEXT_IS_GOOD(state)) {
            w->close();
            w->lost();
        }
        pa_threaded_mainloop_signal(w->loop, 0);
    }

    static void streamChanged(pa_stream *stream, void *data)
    {
        auto *w = static_cast<Worker *>(data);
        const pa_stream_state_t state = pa_stream_get_state(stream);
        w->running = state == PA_STREAM_READY;
        if (state != PA_STREAM_CREATING)
            w->settled = true;
        pa_threaded_mainloop_signal(w->loop, 0);
    }

    // fills what the server asks for, in the pieces of its buffers
    static void write(pa_stream *stream, size_t bytes, void *data)
    {
        auto *w = static_cast<Worker *>(data);
        const size_t frame = pa_frame_size(&spec);
        while (bytes >= frame) {
            void *buffer = nullptr;
            size_t size = bytes;
            if (pa_stream_begin_write(stream, &buffer, &size) < 0 || !buffer)
                return;
            size = std::min(size, bytes) / frame * frame;
            if (!size) {
                pa_stream_cancel_write(stream);
                return;
            }
            auto *samples = static_cast<qint16 *>(buffer);
            const size_t count = size / sizeof(qint16);
            w->source(samples, count);
            if (w->volume != 1)
                for (size_t i = 0; i < count; ++i)
                    samples[i] = qint16(std::lround(samples[i] * w->volume));
            if (pa_stream_write(stream, buffer, size, nullptr, 0, PA_SEEK_RELATIVE) < 0)
                return;
            bytes -= size;
        }
        w->lastTaken = pa_rtclock_now();
    }

    // `usec` from now, as the loop's timers take it: the loop turns it into a time on the monotonic clock
    static timeval after(pa_usec_t usec)
    {
        timeval time;
        pa_gettimeofday(&time);
        pa_timeval_add(&time, usec);
        return time;
    }

    static void tick(pa_mainloop_api *api, pa_time_event *event, const timeval *, void *data)
    {
        auto *w = static_cast<Worker *>(data);
        w->check();
        const timeval next = after(checkEvery);
        api->time_restart(event, &next);
        pa_threaded_mainloop_signal(w->loop, 0);
    }
};

AudioFeed::AudioFeed(Source source, int bufferMs, QObject *parent)
    : QObject(parent)
    , worker_(std::make_unique<Worker>())
{
    Worker &w = *worker_;
    w.source = std::move(source);
    w.bufferMs = bufferMs;
    w.loop = pa_threaded_mainloop_new();
    if (!w.loop)
        return;
    pa_threaded_mainloop_set_name(w.loop, "sound");
    if (pa_threaded_mainloop_start(w.loop) < 0) {
        pa_threaded_mainloop_free(w.loop);
        w.loop = nullptr;
        return;
    }
    // connect, and wait until the stream is open or failed
    pa_threaded_mainloop_lock(w.loop);
    pa_mainloop_api *api = pa_threaded_mainloop_get_api(w.loop);
    const timeval first = Worker::after(Worker::checkEvery);
    w.timer = api->time_new(api, &first, &Worker::tick, &w);
    w.connect();
    const pa_usec_t until = pa_rtclock_now() + 3 * PA_USEC_PER_SEC;
    while (!w.settled && pa_rtclock_now() < until)
        pa_threaded_mainloop_wait(w.loop);
    pa_threaded_mainloop_unlock(w.loop);
}

AudioFeed::~AudioFeed()
{
    Worker &w = *worker_;
    if (!w.loop)
        return;
    pa_threaded_mainloop_lock(w.loop);
    w.disconnect();
    pa_threaded_mainloop_get_api(w.loop)->time_free(w.timer);
    pa_threaded_mainloop_unlock(w.loop);
    pa_threaded_mainloop_stop(w.loop);
    pa_threaded_mainloop_free(w.loop);
}

bool AudioFeed::isRunning() const
{
    return worker_->running;
}

void AudioFeed::setVolume(double volume)
{
    if (!worker_->loop)
        return;
    pa_threaded_mainloop_lock(worker_->loop);
    worker_->volume = std::clamp(volume, 0.0, 1.0);
    pa_threaded_mainloop_unlock(worker_->loop);
}

Sounds::Sounds(QObject *parent)
    : QObject(parent)
    , mixer_(new SoundMixer(this))
    , feed_(new AudioFeed([mixer = mixer_](qint16 *samples, size_t count) { mixer->mix(samples, count); }, 40, this))
{
}

Sounds::~Sounds()
{
    // stop the output before the mixer goes
    delete feed_;
}

void Sounds::play(Sound sound)
{
    if (enabled_ && feed_->isRunning())
        mixer_->start(sound);
}
