#include "sounds.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <QtEndian>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <miniaudio.h>
#include <thread>

#include "imports.h"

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

// the sounds' names, as their files'
static const char *const soundNames[SoundCount] = {"move-self", "move-opponent", "capture", "castle",  "promote",    "move-check",
                                                   "game-start", "game-end",     "illegal", "premove", "tenseconds", "notify"};

std::vector<qint16> soundClip(Sound sound, const QString &set)
{
    QFile file(QStringLiteral("%1/%2/%3.pcm").arg(importFolder(QStringLiteral("sounds")), set, QLatin1String(soundNames[int(sound)])));
    if (set.isEmpty() || !file.exists())
        file.setFileName(QStringLiteral(":/sounds/%1.pcm").arg(QLatin1String(soundNames[int(sound)])));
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

QStringList soundSets()
{
    QStringList sets;
    const QDir folder(importFolder(QStringLiteral("sounds")));
    for (const QString &set : folder.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        if (std::any_of(std::begin(soundNames), std::end(soundNames), [&](const char *name) { return QFile::exists(QStringLiteral("%1/%2/%3.pcm").arg(folder.path(), set, QLatin1String(name))); }))
            sets << set;
    return sets;
}

QString importSounds(const QString &folder)
{
    const QString name = QDir(folder).dirName();
    if (name.isEmpty() || name.startsWith('.'))
        return QCoreApplication::translate("Sounds", "%1 cannot be a sound set's name. Rename the folder and import it again.").arg(folder);
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty())
        return QCoreApplication::translate("Sounds", "Importing sounds needs ffmpeg to convert them. Install ffmpeg with your package manager.");
    // the files named after the sounds
    std::vector<std::pair<int, QString>> found;
    const QFileInfoList files = QDir(folder).entryInfoList(QDir::Files, QDir::Name);
    for (int i = 0; i < SoundCount; ++i)
        for (const QFileInfo &file : files)
            if (file.completeBaseName() == QLatin1String(soundNames[i])) {
                found.emplace_back(i, file.filePath());
                break;
            }
    if (found.empty()) {
        QStringList names;
        for (const char *name : soundNames)
            names << QLatin1String(name);
        return QCoreApplication::translate("Sounds", "No sounds found. Sound files are named after the game's sounds: %1.").arg(names.join(QStringLiteral(", ")));
    }
    // each converted into a new folder, which then takes the place of an earlier set of the name
    const QDir sounds(importFolder(QStringLiteral("sounds")));
    if (!sounds.mkpath(QStringLiteral(".")))
        return QCoreApplication::translate("Sounds", "The folder %1 could not be made.").arg(sounds.path());
    QTemporaryDir converted(sounds.filePath(QStringLiteral(".import-XXXXXX")));
    if (!converted.isValid())
        return QCoreApplication::translate("Sounds", "The folder %1 could not be made.").arg(sounds.path());
    for (const auto &[i, file] : found) {
        const QString out = converted.filePath(QLatin1String(soundNames[i]) + QStringLiteral(".pcm"));
        QProcess ffmpegRun;
        ffmpegRun.start(ffmpeg, {"-v", "error", "-y", "-i", file, "-f", "s16le", "-ac", QString::number(SoundChannels), "-ar", QString::number(SoundRate), out});
        const bool finished = ffmpegRun.waitForFinished(30000);
        if (!finished) {
            ffmpegRun.kill();
            ffmpegRun.waitForFinished();
        }
        if (!finished || ffmpegRun.exitStatus() != QProcess::NormalExit || ffmpegRun.exitCode() != 0 || QFileInfo(out).size() == 0) {
            QString why = QString::fromLocal8Bit(ffmpegRun.readAllStandardError()).trimmed().section('\n', 0, 0);
            if (why.isEmpty())
                why = finished ? QCoreApplication::translate("Sounds", "no sound found") : ffmpegRun.errorString();
            return QCoreApplication::translate("Sounds", "%1 could not be converted: %2").arg(QFileInfo(file).fileName(), why);
        }
    }
    const QString set = sounds.filePath(name);
    QDir(set).removeRecursively();
    if (!QDir().rename(converted.path(), set))
        return QCoreApplication::translate("Sounds", "The folder %1 could not be made.").arg(set);
    converted.setAutoRemove(false);
    return {};
}

void SoundMixer::setSoundSet(const QString &set)
{
    std::array<std::vector<qint16>, SoundCount> clips;
    for (int i = 0; i < SoundCount; ++i)
        clips[size_t(i)] = soundClip(Sound(i), set);
    std::lock_guard lock(mutex_);
    clips_.swap(clips);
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

// runs on a thread of its own: opens the output, then every 200 ms checks that the device runs and takes samples, and
// opens what does not again, at most once a second
struct AudioFeed::Worker {
    Source source;
    int bufferMs = 0;
    std::atomic<double> volume = 1;
    std::atomic<bool> running = false;
    std::atomic<qint64> lastTaken = 0; // when the output last asked for samples, in ms
    std::unique_ptr<ma_context> context;
    std::unique_ptr<ma_device> device;
    bool warned = false; // the lost connection was reported
    std::mutex mutex;
    std::condition_variable wake;
    bool settled = false;  // the first try is done
    bool stopping = false; // the feed is closing
    std::thread thread;

    static qint64 now()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // opens and starts the output; whether it worked
    bool open()
    {
        context = std::make_unique<ma_context>();
        ma_context_config contextConfig = ma_context_config_init();
        contextConfig.pulse.pApplicationName = "Chess";
        ma_result result = ma_context_init(nullptr, 0, &contextConfig, context.get());
        if (result != MA_SUCCESS) {
            context.reset();
            return lost(result);
        }
        ma_device_config config = ma_device_config_init(ma_device_type_playback);
        config.playback.format = ma_format_s16;
        config.playback.channels = SoundChannels;
        config.sampleRate = SoundRate;
        // PulseAudio queues one period, WASAPI all of them
        config.periods = 2;
#ifdef Q_OS_WIN
        config.periodSizeInMilliseconds = ma_uint32(bufferMs / 2);
#else
        config.periodSizeInMilliseconds = ma_uint32(bufferMs);
#endif
        config.noFixedSizedCallback = true;
        config.noPreSilencedOutputBuffer = true;
        config.pulse.pStreamNamePlayback = "Sounds";
        config.dataCallback = &Worker::write;
        config.pUserData = this;
        device = std::make_unique<ma_device>();
        result = ma_device_init(context.get(), &config, device.get());
        if (result != MA_SUCCESS) {
            device.reset();
            close();
            return lost(result);
        }
        lastTaken = now();
        result = ma_device_start(device.get());
        if (result != MA_SUCCESS) {
            close();
            return lost(result);
        }
        running = true;
        warned = false;
        return true;
    }

    void close()
    {
        running = false;
        // stopped first: uninit alone waits for PulseAudio's loop to wake, which a stream without output never does
        if (device) {
            ma_device_stop(device.get());
            ma_device_uninit(device.get());
        }
        device.reset();
        if (context)
            ma_context_uninit(context.get());
        context.reset();
    }

    bool lost(ma_result result)
    {
        if (!warned)
            qWarning("No connection to the sound server (%s); trying again every second.", ma_result_description(result));
        warned = true;
        return false;
    }

    void check(qint64 &lastTry)
    {
        const qint64 time = now();
        const bool stopped = !device || ma_device_get_state(device.get()) != ma_device_state_started;
        const bool stalled = !stopped && time - lastTaken >= 1000;
        if (stopped)
            running = false;
        if (!stalled && (!stopped || time - lastTry < 1000))
            return;
        close();
        lastTry = time;
        if (open() && stalled)
            qWarning("The sound output took nothing for 1 s; opening it again.");
    }

    void run()
    {
        // the first try, which the constructor waits for
        qint64 lastTry = now();
        open();
        std::unique_lock lock(mutex);
        settled = true;
        wake.notify_all();
        while (!wake.wait_for(lock, std::chrono::milliseconds(200), [this] { return stopping; })) {
            lock.unlock();
            check(lastTry);
            lock.lock();
        }
        lock.unlock();
        close();
    }

    // fills what the output asks for; called on the device's thread
    static void write(ma_device *device, void *out, const void *, ma_uint32 frames)
    {
        auto *w = static_cast<Worker *>(device->pUserData);
        auto *samples = static_cast<qint16 *>(out);
        const size_t count = size_t(frames) * SoundChannels;
        w->source(samples, count);
        if (const double volume = w->volume; volume != 1)
            for (size_t i = 0; i < count; ++i)
                samples[i] = qint16(std::lround(samples[i] * volume));
        w->lastTaken = now();
    }
};

AudioFeed::AudioFeed(Source source, int bufferMs, QObject *parent)
    : QObject(parent)
    , worker_(std::make_unique<Worker>())
{
    Worker &w = *worker_;
    w.source = std::move(source);
    w.bufferMs = bufferMs;
    w.thread = std::thread(&Worker::run, &w);
    std::unique_lock lock(w.mutex);
    w.wake.wait_for(lock, std::chrono::seconds(3), [&w] { return w.settled; });
}

AudioFeed::~AudioFeed()
{
    Worker &w = *worker_;
    {
        std::lock_guard lock(w.mutex);
        w.stopping = true;
    }
    w.wake.notify_all();
    w.thread.join();
}

bool AudioFeed::isRunning() const
{
    return worker_->running;
}

void AudioFeed::setVolume(double volume)
{
    worker_->volume = std::clamp(volume, 0.0, 1.0);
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

void Sounds::setSoundSet(const QString &set)
{
    mixer_->setSoundSet(set);
}

void Sounds::play(Sound sound)
{
    if (enabled_ && feed_->isRunning())
        mixer_->start(sound);
}
