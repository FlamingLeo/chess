#include "maia.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStandardPaths>
#include <utility>

namespace {

// Maia-3 as the release packages have it: a Python of its own in the folder "maia" beside the game, with the model
// in "maia/hub"
QString bundledFolder()
{
    return QCoreApplication::applicationDirPath() + "/maia";
}

QString bundledPython()
{
#ifdef Q_OS_WIN
    const QString python = bundledFolder() + "/python.exe";
#else
    const QString python = bundledFolder() + "/bin/python3";
#endif
    return QFileInfo(python).isExecutable() ? python : QString();
}

// the model as downloaded once with maia3-cache (see the README), or the bundled one, without asking Hugging Face
// for a newer one
QProcessEnvironment maiaEnvironment()
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert("HF_HUB_OFFLINE", "1");
    if (!bundledPython().isEmpty())
        environment.insert("HF_HUB_CACHE", bundledFolder() + "/hub");
    return environment;
}

} // namespace

QString Maia::program()
{
    const QString python = bundledPython();
    return python.isEmpty() ? QStandardPaths::findExecutable("maia3-uci") : python;
}

Maia::Maia(QObject *parent)
    : QObject(parent), process_(new QProcess(this))
{
    connect(process_, &QProcess::readyReadStandardOutput, this, &Maia::readOutput);
    connect(process_, &QProcess::readyReadStandardError, this, [this] {
        errors_ = (errors_ + QString::fromLocal8Bit(process_->readAllStandardError())).right(4000);
    });
    connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            stopped(tr("Maia-3 could not be started: %1").arg(process_->errorString()));
    });
    connect(process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        // the last line of its error output, the exception that ended it, without the exception's name
        errors_ += QString::fromLocal8Bit(process_->readAllStandardError());
        const QStringList lines = errors_.split('\n', Qt::SkipEmptyParts);
        QString reason = lines.isEmpty() ? QString() : lines.last().trimmed();
        reason.remove(QRegularExpression("^[\\w.]*(Error|Exception): "));
        if (reason.contains("Could not download"))
            stopped(tr("Maia-3's model is missing. Download it with: maia3-cache --model maia3-79m"));
        else if (!reason.isEmpty())
            stopped(tr("Maia-3 stopped: %1").arg(reason));
        else
            stopped(status == QProcess::CrashExit ? tr("Maia-3 crashed.") : tr("Maia-3 stopped with exit code %1.").arg(code));
    });
}

Maia::~Maia()
{
    if (process_->state() == QProcess::NotRunning)
        return;
    // no signals while the window closes
    disconnect(process_, nullptr, this, nullptr);
    send("quit");
    process_->closeWriteChannel();
    if (!process_->waitForFinished(1000)) {
        process_->kill();
        process_->waitForFinished(1000);
    }
}

void Maia::start()
{
    if (process_->state() != QProcess::NotRunning)
        return;
    errors_.clear();
    asked_ = dropped_ = 0;
    loading_ = true;
    process_->setProcessEnvironment(maiaEnvironment());
    // the most accurate model, the game's moves as its history, other random choices in every run; the bundled
    // Python runs Maia-3's module, isolated from the user's Python settings
    QStringList arguments{"--model", "maia3-79m", "--use-uci-history", "--seed", QString::number(QRandomGenerator::global()->bounded(1 << 30))};
    if (!bundledPython().isEmpty())
        arguments = QStringList{"-I", "-m", "maia3"} + arguments;
    process_->start(program(), arguments);
    // a program that cannot start at all fails here, and failed() has been sent
    if (process_->state() == QProcess::NotRunning)
        return;
    send("uci");
    send(QString("setoption name Elo value %1").arg(elo_));
    send("isready");
}

void Maia::setElo(int elo)
{
    elo_ = elo;
    if (process_->state() != QProcess::NotRunning)
        send(QString("setoption name Elo value %1").arg(elo_));
}

void Maia::go(const QString &fen, const QStringList &moves)
{
    start();
    if (process_->state() == QProcess::NotRunning)
        return;
    ++asked_;
    send("position fen " + fen + (moves.isEmpty() ? QString() : " moves " + moves.join(' ')));
    // it does not search: its move comes from one look at the position
    send("go nodes 1");
}

void Maia::cancel()
{
    dropped_ = asked_;
}

void Maia::send(const QString &command)
{
    process_->write(command.toUtf8() + '\n');
}

void Maia::readOutput()
{
    while (process_->canReadLine()) {
        const QString line = QString::fromUtf8(process_->readLine()).trimmed();
        if (line == "readyok") {
            loading_ = false;
            emit loaded();
        } else if (line.startsWith("bestmove ") && asked_ > 0) {
            --asked_;
            if (dropped_ > 0) {
                --dropped_;
                continue;
            }
            emit moveFound(line.section(' ', 1, 1));
        }
    }
}

void Maia::stopped(const QString &message)
{
    loading_ = false;
    asked_ = dropped_ = 0;
    emit failed(message);
}

QString MaiaReview::python()
{
    if (const QString python = bundledPython(); !python.isEmpty())
        return python;
    // maia3-uci is installed as a link into Maia-3's own environment, with its Python beside it
    const QString uci = Maia::program();
    if (uci.isEmpty())
        return {};
    const QString python = QFileInfo(QFileInfo(uci).canonicalFilePath()).dir().filePath("python");
    return QFileInfo(python).isExecutable() ? python : QString();
}

MaiaReview::MaiaReview(QObject *parent)
    : QObject(parent)
{
}

MaiaReview::~MaiaReview()
{
    cancel();
}

void MaiaReview::score(const QString &fen, const QStringList &moves, int threads)
{
    cancel();
    key_ = fen + ' ' + moves.join(' ');
    if (const auto known = found_.find(key_); known != found_.end()) {
        ready_ = known->second;
        QMetaObject::invokeMethod(this, &MaiaReview::deliver, Qt::QueuedConnection);
        return;
    }
    QFile file(":/maia/review.py");
    file.open(QIODevice::ReadOnly);
    QStringList ratings;
    for (int rating : chess::ratingGrid)
        ratings << QString::number(rating);
    process_ = new QProcess(this);
    process_->setProcessEnvironment(maiaEnvironment());
    connect(process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) { finished(code, status == QProcess::CrashExit); });
    connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        const QString message = tr("Maia-3's Python could not be started: %1").arg(process_->errorString());
        process_->deleteLater();
        process_ = nullptr;
        emit failed(message);
    });
    // isolated from the working directory and the user's Python settings
    process_->start(python(), QStringList{"-I", "-c", QString::fromUtf8(file.readAll()), QString::number(threads), ratings.join(','), fen} + moves);
}

void MaiaReview::deliver()
{
    if (!ready_)
        return;
    const MaiaScores scores = *std::exchange(ready_, std::nullopt);
    emit scored(scores);
}

void MaiaReview::cancel()
{
    ready_.reset();
    if (!process_)
        return;
    disconnect(process_, nullptr, this, nullptr);
    process_->kill();
    process_->waitForFinished(1000);
    process_->deleteLater();
    process_ = nullptr;
}

void MaiaReview::finished(int code, bool crashed)
{
    const QStringList output = QString::fromUtf8(process_->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
    const QStringList errors = QString::fromLocal8Bit(process_->readAllStandardError()).split('\n', Qt::SkipEmptyParts);
    process_->deleteLater();
    process_ = nullptr;

    // a line for each side: its name, then a score for each rating; a line for each position and rating: "chances",
    // the moves before it, the rating's place in the grid, then the likely moves as move:chance
    MaiaScores scores;
    chess::RatingCurve *curves[2] = {&scores.white, &scores.black};
    int found = 0;
    for (const QString &line : output) {
        const QStringList words = line.split(' ', Qt::SkipEmptyParts);
        const int side = words.value(0) == "white" ? 0 : words.value(0) == "black" ? 1 : -1;
        if (side >= 0 && words.size() == int(chess::ratingGrid.size()) + 1) {
            bool ok = true;
            for (size_t i = 0; i < chess::ratingGrid.size() && ok; ++i)
                (*curves[side])[i] = words[int(i) + 1].toDouble(&ok);
            if (ok)
                found |= 1 << side;
        } else if (words.value(0) == "chances" && words.size() >= 3) {
            const int ply = words[1].toInt(), rating = words[2].toInt();
            if (ply < 0 || ply > 10000 || rating < 0 || rating >= int(chess::ratingGrid.size()))
                continue;
            if (ply >= int(scores.chances.size()))
                scores.chances.resize(size_t(ply) + 1);
            for (const QString &entry : words.mid(3))
                scores.chances[size_t(ply)][size_t(rating)].emplace_back(entry.section(':', 0, 0).toStdString(), entry.section(':', 1).toDouble());
        }
    }
    if (code == 0 && !crashed && found == 3) {
        found_[key_] = scores;
        emit scored(scores);
        return;
    }
    // the helper's own message, or the last line of the exception that ended it, without the exception's name
    QString reason = errors.isEmpty() ? QString() : errors.last().trimmed();
    if (reason.startsWith("error: ")) {
        emit failed(reason.mid(7));
        return;
    }
    reason.remove(QRegularExpression("^[\\w.]*(Error|Exception): "));
    if (!reason.isEmpty())
        emit failed(tr("Maia-3 stopped: %1").arg(reason));
    else if (crashed)
        emit failed(tr("Maia-3 crashed."));
    else
        emit failed(code == 0 ? tr("Maia-3 gave no scores.") : tr("Maia-3 stopped with exit code %1.").arg(code));
}
