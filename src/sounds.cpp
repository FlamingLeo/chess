#include "sounds.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QElapsedTimer>
#include <QFile>
#include <QMediaDevices>
#include <QTimer>
#include <QtEndian>
#include <algorithm>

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
                                                  "game-start", "game-end",      "illegal", "premove", "tenseconds"};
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

// lives on the feed's thread; every 5 ms fills the output's free buffer space, and opens the output again when it
// has taken nothing for a second
struct AudioFeed::Worker : QObject {
    Source source;
    QAudioSink *sink = nullptr;
    QIODevice *io = nullptr;
    int frameBytes = 0, channels = 0;
    QElapsedTimer sinceTaken;
    std::vector<qint16> chunk;

    bool start(const QAudioDevice &device, const QAudioFormat &format, int bufferMs)
    {
        sink = new QAudioSink(device, format, this);
        sink->setBufferSize(format.bytesForDuration(bufferMs * 1000));
        if (!open())
            return false;
        frameBytes = format.bytesPerFrame();
        channels = format.channelCount();
        auto *timer = new QTimer(this);
        timer->setTimerType(Qt::PreciseTimer);
        connect(timer, &QTimer::timeout, this, [this] { fill(); });
        timer->start(5);
        fill();
        return true;
    }

    // a new stream, closing the one before
    bool open()
    {
        io = sink->start();
        sinceTaken.start();
        return io;
    }

    void fill()
    {
        const size_t count = io ? size_t(sink->bytesFree() / frameBytes * channels) : 0;
        if (!count) {
            if (sinceTaken.elapsed() >= 1000) {
                qWarning("The sound output took nothing for 1 s (state %d, error %d); opening it again.", int(sink->state()), int(sink->error()));
                open();
            }
            return;
        }
        sinceTaken.start();
        chunk.resize(count);
        source(chunk.data(), count);
        io->write(reinterpret_cast<const char *>(chunk.data()), qint64(count * sizeof(qint16)));
    }
};

AudioFeed::AudioFeed(const QAudioDevice &device, const QAudioFormat &format, Source source, int bufferMs, QObject *parent)
    : QObject(parent)
{
    if (device.isNull() || format.sampleFormat() != QAudioFormat::Int16 || !device.isFormatSupported(format))
        return;
    thread_.setObjectName("sound");
    thread_.start(QThread::TimeCriticalPriority);
    worker_ = new Worker;
    worker_->source = std::move(source);
    worker_->moveToThread(&thread_);
    QMetaObject::invokeMethod(worker_, [&] { running_ = worker_->start(device, format, bufferMs); }, Qt::BlockingQueuedConnection);
}

AudioFeed::~AudioFeed()
{
    if (!worker_)
        return;
    QMetaObject::invokeMethod(worker_, [this] { delete worker_; }, Qt::BlockingQueuedConnection);
    thread_.quit();
    thread_.wait();
}

void AudioFeed::setVolume(double volume)
{
    if (running_)
        QMetaObject::invokeMethod(worker_, [this, volume] { worker_->sink->setVolume(volume); }, Qt::BlockingQueuedConnection);
}

Sounds::Sounds(QObject *parent)
    : QObject(parent)
    , mixer_(new SoundMixer(this))
{
    QAudioFormat format;
    format.setSampleRate(SoundRate);
    format.setChannelCount(SoundChannels);
    format.setSampleFormat(QAudioFormat::Int16);
    feed_ = new AudioFeed(QMediaDevices::defaultAudioOutput(), format,
                          [mixer = mixer_](qint16 *samples, size_t count) { mixer->mix(samples, count); }, 40, this);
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
