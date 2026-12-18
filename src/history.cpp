#include "history.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

#include "pgn.h"

using namespace chess;

namespace {

// the labels' names in the files, in the order of chess::Label
const char *const labelNames[labelCount] = {"Book", "Brilliant", "Great", "Tricky", "Best", "Excellent", "Good", "Inaccuracy", "Mistake", "Miss", "Blunder"};

// the review in `object`, if it fits a game of `moves` moves
bool readReview(const QJsonObject &object, size_t moves, KeptGame &game)
{
    const QJsonArray wins = object["wins"].toArray(), labels = object["labels"].toArray(), ratings = object["ratings"].toArray();
    if (size_t(wins.size()) != moves + 1 || size_t(labels.size()) != moves || ratings.size() != 2)
        return false;
    for (const QJsonValue &win : wins) {
        if (!win.isDouble())
            return false;
        game.whiteWins.push_back(win.toDouble());
    }
    for (const QJsonValue &label : labels) {
        if (label.isNull()) {
            game.labels.push_back(std::nullopt);
            continue;
        }
        const auto *name = std::find(std::begin(labelNames), std::end(labelNames), label.toString().toStdString());
        if (name == std::end(labelNames))
            return false;
        game.labels.push_back(Label(name - std::begin(labelNames)));
    }
    for (int side = 0; side < 2; ++side)
        if (ratings[side].isDouble())
            game.ratings[side] = ratings[side].toInt();
    return true;
}

} // namespace

QString historyFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/" + QCoreApplication::applicationName() + "/history";
}

QByteArray keptJson(const KeptGame &game)
{
    QJsonObject object{{"played", QString::fromStdString(game.played)}, {"pgn", QString::fromStdString(game.pgn)}};
    if (game.reviewed()) {
        QJsonArray wins, labels, ratings;
        for (double win : game.whiteWins)
            wins.append(win);
        for (const std::optional<Label> &label : game.labels)
            labels.append(label ? QJsonValue(labelNames[int(*label)]) : QJsonValue());
        for (const std::optional<int> &rating : game.ratings)
            ratings.append(rating ? QJsonValue(*rating) : QJsonValue());
        object["wins"] = wins;
        object["labels"] = labels;
        object["ratings"] = ratings;
    }
    if (game.startPly > 0)
        object["startPly"] = game.startPly;
    return QJsonDocument(object).toJson();
}

std::optional<KeptGame> readKept(const QByteArray &json)
{
    const QJsonDocument document = QJsonDocument::fromJson(json);
    const QJsonObject object = document.object();
    if (!object["pgn"].isString())
        return std::nullopt;
    KeptGame kept;
    kept.played = object["played"].toString().toStdString();
    kept.pgn = object["pgn"].toString().toStdString();
    Game game;
    if (!readPgn(kept.pgn, game).empty())
        return std::nullopt;
    // the user's side and score
    if (game.tag("White") == "You")
        kept.user = White;
    else if (game.tag("Black") == "You")
        kept.user = Black;
    else
        return std::nullopt;
    kept.opponent = game.tag(kept.user == White ? "Black" : "White");
    const std::string result = game.tag("Result");
    if (result == "1/2-1/2")
        kept.score = 0.5;
    else if (result == "1-0" || result == "0-1")
        kept.score = (result == "1-0") == (kept.user == White) ? 1 : 0;
    else
        return std::nullopt;
    kept.startFen = game.startFen;
    kept.moves = game.moves;
    kept.clocks = game.clocks;
    // the time control, as in "300+3"
    const std::string control = game.tag("TimeControl");
    kept.base = std::atof(control.c_str());
    kept.increment = control.find('+') == std::string::npos ? 0 : std::atof(control.c_str() + control.find('+') + 1);
    if (const QJsonValue start = object["startPly"]; start.isDouble() && start.toInt(-1) >= 0 && start.toInt() <= int(kept.moves.size()))
        kept.startPly = start.toInt();
    if (!readReview(object, kept.moves.size(), kept)) {
        kept.whiteWins.clear();
        kept.labels.clear();
        kept.ratings = {};
    }
    return kept;
}

std::vector<KeptFile> readHistory(const QString &folder)
{
    QStringList names = QDir(folder).entryList({"*.json"}, QDir::Files);
    std::sort(names.begin(), names.end());
    std::vector<KeptFile> games;
    for (const QString &name : names) {
        QFile file(QDir(folder).filePath(name));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        if (std::optional<KeptGame> game = readKept(file.readAll()))
            games.push_back({file.fileName(), std::move(*game)});
    }
    return games;
}

QString newKeptPath(const QString &folder, const QDateTime &time)
{
    const QString name = time.toString("yyyy-MM-dd-HHmmss-zzz");
    QString path = QDir(folder).filePath(name + ".json");
    for (int n = 2; QFile::exists(path); ++n)
        path = QDir(folder).filePath(QStringLiteral("%1_%2.json").arg(name).arg(n));
    return path;
}

QString writeKept(const QString &path, const KeptGame &game)
{
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile file(path);
    const QByteArray json = keptJson(game);
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.commit())
        return QCoreApplication::translate("History", "Could not keep the game in %1: %2").arg(QDir::toNativeSeparators(path), file.errorString());
    return {};
}
