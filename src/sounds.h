#pragma once

#include <QObject>
#include <array>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

#include "board.h"

enum class Sound { MoveSelf, MoveOpponent, Capture, Castle, Promote, Check, GameStart, GameEnd, Illegal, Premove, TenSeconds, Notify };

constexpr int SoundCount = 12;
constexpr int SoundRate = 48000;
constexpr int SoundChannels = 2;
// how long a wait has to take for Sound::Notify at its end
constexpr int notifyAfterMs = 2000;

// The sounds for the move just made on the board, made by the user or Maia-3: check, promotion, capture,
// castling or a plain move, whichever comes first, then game end if the move ended the game.
std::vector<Sound> soundsAfterMove(chess::Board &board, bool byUser);

// The sound's clip from the imported sound set `set`, or else from sounds/, decoded when the program was built:
// 16-bit samples at SoundRate, SoundChannels interleaved.
std::vector<qint16> soundClip(Sound sound, const QString &set = {});
// the imported sound sets, each a folder of the clips it has, by name
QStringList soundSets();
// Converts the files in `folder` named after the sounds (as "capture.mp3"), of any format ffmpeg reads, into an
// imported sound set named after the folder, in place of an earlier set of that name. Returns why it failed, empty
// if it did not.
QString importSounds(const QString &folder);

// Mixes the sounds started so far into one 16-bit stream, silence when there are none.
class SoundMixer : public QObject {
    Q_OBJECT

public:
    explicit SoundMixer(QObject *parent = nullptr);

    void start(Sound sound);
    // the clips of the imported sound set, or for an empty name the built-in ones; a sound playing goes on with the
    // new clip
    void setSoundSet(const QString &set);
    // the next `count` samples
    void mix(qint16 *out, size_t count);

signals:
    void started(Sound sound);

private:
    struct Voice {
        Sound sound;
        size_t position;
    };
    std::array<std::vector<qint16>, SoundCount> clips_;
    std::vector<Voice> voices_;
    std::mutex mutex_; // mix runs on the audio thread
};

// Writes what `source` produces, at SoundRate with SoundChannels, to the default output through miniaudio (WASAPI on
// Windows, else PulseAudio), keeping about `bufferMs` queued. The stream follows the default output; one that stops or
// takes nothing for a second is opened again, from a thread of its own, and a lost connection to the sound server is
// tried again every second.
class AudioFeed : public QObject {
    Q_OBJECT

public:
    // fills `count` 16-bit samples, channels interleaved; called on the feed's thread
    using Source = std::function<void(qint16 *samples, size_t count)>;

    // waits up to 3 s for the stream to open
    AudioFeed(Source source, int bufferMs, QObject *parent = nullptr);
    ~AudioFeed() override;

    // the stream is open
    bool isRunning() const;
    // from 0 to 1, applied to the samples
    void setVolume(double volume);

private:
    struct Worker;
    std::unique_ptr<Worker> worker_;
};

// Plays the sounds on the default output.
class Sounds : public QObject {
    Q_OBJECT

public:
    explicit Sounds(QObject *parent = nullptr);
    ~Sounds() override;

    void play(Sound sound);
    void setEnabled(bool enabled) { enabled_ = enabled; }
    void setSoundSet(const QString &set);

private:
    SoundMixer *mixer_;
    AudioFeed *feed_;
    bool enabled_ = true;
};
