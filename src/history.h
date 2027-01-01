#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <optional>
#include <vector>

#include "insights.h"

// The game history: a file per kept game, as JSON with the fields "played" and "pgn" and, once the game is
// reviewed, "wins", "labels" (a label's name, or null), "ratings" (null where there is no estimate) and "summary"
// ("good" and "work", each finding as its "kind" and its "motif", "phase" and "mate" where it has one), as in
// chess::KeptGame.

// the folder of the kept games, in the user's data folder
QString historyFolder();

// a game's file; the review only if it has one
QByteArray keptJson(const chess::KeptGame &game);

// A game read from its file: the PGN must hold a finished game with "You" as one player. A review that does not fit
// the moves is left out. Empty if the game cannot be read.
std::optional<chess::KeptGame> readKept(const QByteArray &json);

// The kept games in a folder and their files, in the order of the files' names, which is the order they were kept
// in. Files that cannot be read are left out.
struct KeptFile {
    QString path;
    chess::KeptGame game;
};
std::vector<KeptFile> readHistory(const QString &folder);

// a file name in the folder for a game kept at `time`, after those kept before and not yet taken
QString newKeptPath(const QString &folder, const QDateTime &time);

// Writes a game's file, making the folder if needed. Returns "" on success, otherwise what went wrong.
QString writeKept(const QString &path, const chess::KeptGame &game);
