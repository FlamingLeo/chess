#include "stockfish.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>
#include <algorithm>

using chess::Score;

QString Stockfish::program()
{
#ifdef Q_OS_WIN
    const QString bundled = QCoreApplication::applicationDirPath() + "/stockfish.exe";
#else
    const QString bundled = QCoreApplication::applicationDirPath() + "/stockfish";
#endif
    return QFileInfo(bundled).isExecutable() ? bundled : QStandardPaths::findExecutable("stockfish");
}

int Stockfish::defaultCount()
{
    return std::max(1, QThread::idealThreadCount() / 2);
}

QString Stockfish::tablebases()
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/syzygy";
    return QFileInfo(folder).isDir() ? folder : QString();
}

Stockfish::Stockfish(int count, QObject *parent, int threads)
    : QObject(parent), count_(std::max(1, count)), threads_(std::max(1, threads))
{
}

Stockfish::~Stockfish()
{
    // no signals while the window closes; all are told to quit before waiting for any
    for (const auto &engine : engines_) {
        disconnect(engine->process, nullptr, this, nullptr);
        if (engine->searching)
            send(*engine, "stop");
        send(*engine, "quit");
        engine->process->closeWriteChannel();
    }
    for (const auto &engine : engines_)
        if (!engine->process->waitForFinished(1000)) {
            engine->process->kill();
            engine->process->waitForFinished(1000);
        }
}

// Starts another program; null if it cannot start, and failed() has been sent.
Stockfish::Engine *Stockfish::start()
{
    engines_.push_back(std::make_unique<Engine>());
    Engine *engine = engines_.back().get();
    QProcess *process = engine->process = new QProcess(this);
    connect(process, &QProcess::readyReadStandardOutput, this, [this, engine] { readOutput(*engine); });
    connect(process, &QProcess::readyReadStandardError, this, [engine] {
        engine->errors = (engine->errors + QString::fromLocal8Bit(engine->process->readAllStandardError())).right(4000);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            stopped(tr("Stockfish could not be started: %1").arg(process->errorString()));
    });
    connect(process, &QProcess::finished, this, [this, engine](int code, QProcess::ExitStatus status) {
        // the last line of its error output says why
        engine->errors += QString::fromLocal8Bit(engine->process->readAllStandardError());
        const QStringList lines = engine->errors.split('\n', Qt::SkipEmptyParts);
        if (!lines.isEmpty())
            stopped(tr("Stockfish stopped: %1").arg(lines.last().trimmed()));
        else
            stopped(status == QProcess::CrashExit ? tr("Stockfish crashed.") : tr("Stockfish stopped with exit code %1.").arg(code));
    });
    process->start(program(), {});
    if (engines_.empty() || engines_.back().get() != engine)
        return nullptr;
    send(*engine, "uci");
    send(*engine, QString("setoption name Threads value %1").arg(threads_));
    send(*engine, QString("setoption name Hash value %1").arg(64 * threads_));
    send(*engine, QString("setoption name MultiPV value %1").arg(multiPv));
    if (const QString folder = tablebases(); !folder.isEmpty())
        send(*engine, "setoption name SyzygyPath value " + folder);
    send(*engine, "isready");
    return engine;
}

QString Stockfish::Request::key() const
{
    return QStringList{single ? "line" : "best", fen, moves.join(' '), searchMoves.join(' ')}.join('|');
}

void Stockfish::evaluate(int id, const QString &fen, const QStringList &moves, bool first)
{
    queue({id, fen, moves, {}}, first);
}

void Stockfish::evaluateMoves(int id, const QString &fen, const QStringList &moves, const QStringList &searchMoves)
{
    queue({id, fen, moves, searchMoves});
}

void Stockfish::evaluateLine(int id, const QString &fen, const QStringList &moves)
{
    queue({id, fen, moves, {}, 0, true});
}

void Stockfish::analyse(int id, const QString &fen, const QStringList &moves, int lineCount)
{
    queue_.push_back({id, fen, moves, {}, std::clamp(lineCount, 1, multiPv)});
    next();
}

void Stockfish::queue(const Request &request, bool first)
{
    if (const auto known = found_.find(request.key()); known != found_.end()) {
        ready_.emplace_back(request.id, known->second);
        if (ready_.size() == 1)
            QMetaObject::invokeMethod(this, &Stockfish::deliver, Qt::QueuedConnection);
        return;
    }
    if (first)
        queue_.push_front(request);
    else
        queue_.push_back(request);
    next();
}

// the answers from lines found before, in the order asked
void Stockfish::deliver()
{
    while (!ready_.empty()) {
        const auto [id, lines] = std::move(ready_.front());
        ready_.pop_front();
        emit evaluated(id, lines);
    }
}

void Stockfish::clear()
{
    queue_.clear();
    ready_.clear();
    for (const auto &engine : engines_)
        if (engine->searching && !engine->dropped) {
            engine->dropped = true;
            send(*engine, "stop");
        }
}

// Gives the queued positions to programs that are not busy, starting more while there are fewer than count_.
void Stockfish::next()
{
    while (!queue_.empty()) {
        const auto idle = std::find_if(engines_.begin(), engines_.end(), [](const auto &engine) { return !engine->searching; });
        Engine *engine = idle != engines_.end() ? idle->get() : int(engines_.size()) < count_ ? start() : nullptr;
        if (!engine)
            return;
        const Request request = queue_.front();
        queue_.pop_front();
        engine->searching = true;
        engine->searchId = request.id;
        engine->analysis = request.analysisLines > 0;
        engine->dropped = false;
        engine->key = engine->analysis ? QString() : request.key();
        engine->lines.clear();
        const int lineCount = engine->analysis         ? request.analysisLines
                              : request.single         ? 1
                              : request.searchMoves.isEmpty() ? multiPv
                                                       : int(request.searchMoves.size());
        if (engine->lineCount != lineCount) {
            engine->lineCount = lineCount;
            send(*engine, QString("setoption name MultiPV value %1").arg(lineCount));
        }
        if (!engine->analysis)
            send(*engine, "ucinewgame");
        send(*engine, "position fen " + request.fen + (request.moves.isEmpty() ? QString() : " moves " + request.moves.join(' ')));
        if (engine->analysis)
            send(*engine, QString("go depth %1").arg(analysisDepth));
        else if (request.single)
            send(*engine, QString("go nodes %1").arg(movesNodes));
        else if (request.searchMoves.isEmpty())
            send(*engine, QString("go nodes %1").arg(nodes));
        else
            send(*engine, QString("go nodes %1 searchmoves %2").arg(movesNodes * lineCount).arg(request.searchMoves.join(' ')));
    }
}

void Stockfish::send(Engine &engine, const QString &command)
{
    engine.process->write(command.toUtf8() + '\n');
}

void Stockfish::readOutput(Engine &engine)
{
    // for the analysis board, the deepest whole depth of the lines read now, by search
    std::optional<std::pair<int, std::vector<Line>>> deepest;
    while (engine.process->canReadLine()) {
        const QStringList words = QString::fromUtf8(engine.process->readLine()).trimmed().split(' ', Qt::SkipEmptyParts);
        if (words.isEmpty() || !engine.searching)
            continue;
        if (words[0] == "bestmove") {
            deepest.reset();
            engine.searching = false;
            std::vector<Line> lines = std::move(engine.lines);
            engine.lines.clear();
            std::erase_if(lines, [](const Line &line) { return line.moves.isEmpty(); });
            if (!engine.dropped) {
                if (!engine.key.isEmpty())
                    found_[engine.key] = lines;
                emit evaluated(engine.searchId, lines);
            }
            next();
            continue;
        }

        // "info depth 12 ... multipv 2 score cp 31 ... pv e2e4 e7e5": the latest line for each multipv number. A search
        // stopped while it checks a new best move reports that move first with a score that is only a bound; that
        // line is kept, as the lines of the reports before rank the moves of an older depth.
        if (words[0] != "info")
            continue;
        int number = 1, depth = 0;
        qint64 nodes = 0;
        Score score;
        bool scored = false;
        QStringList moves;
        for (int i = 1; i < words.size(); ++i) {
            if (words[i] == "depth" && i + 1 < words.size()) {
                depth = words[++i].toInt();
            } else if (words[i] == "multipv" && i + 1 < words.size()) {
                number = words[++i].toInt();
            } else if (words[i] == "nodes" && i + 1 < words.size()) {
                nodes = words[++i].toLongLong();
            } else if (words[i] == "score" && i + 2 < words.size()) {
                score = {words[i + 1] == "mate", words[i + 2].toInt()};
                scored = words[i + 1] == "mate" || words[i + 1] == "cp";
                i += 2;
            } else if (words[i] == "pv") {
                moves = words.mid(i + 1);
                break;
            }
        }
        if (!scored || moves.isEmpty() || number < 1 || number > engine.lineCount)
            continue;
        if (int(engine.lines.size()) < number)
            engine.lines.resize(number);
        engine.lines[number - 1] = {score, moves, depth, nodes};
        if (engine.analysis && number == engine.lineCount && !engine.dropped)
            deepest = {engine.searchId, engine.lines};
    }
    if (deepest)
        emit evaluated(deepest->first, deepest->second);
}

// A program failed: all are stopped, so the failure is told once.
void Stockfish::stopped(const QString &message)
{
    queue_.clear();
    ready_.clear();
    for (const auto &engine : engines_) {
        disconnect(engine->process, nullptr, this, nullptr);
        if (engine->process->state() != QProcess::NotRunning) {
            engine->process->kill();
            engine->process->waitForFinished(1000);
        }
        engine->process->deleteLater();
    }
    engines_.clear();
    emit failed(message);
}

// the lines with their moves as moves of `board`, each up to its first move that is not possible there; lines
// whose first move is not possible are left out
chess::Evaluation toEvaluation(const chess::Board &board, const std::vector<Stockfish::Line> &lines)
{
    chess::Evaluation evaluation;
    for (const Stockfish::Line &line : lines) {
        chess::Board b = board;
        chess::EngineLine converted{line.score, {}};
        for (const QString &uci : line.moves) {
            chess::Move found{};
            for (chess::Move m : b.legalMoves())
                if (QString::fromStdString(chess::uciName(m)) == uci)
                    found = m;
            if (found.isNull())
                break;
            b.makeMove(found);
            converted.moves.push_back(found);
        }
        if (!converted.moves.empty())
            evaluation.push_back(converted);
    }
    return evaluation;
}
