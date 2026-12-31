#pragma once

#include <QObject>
#include <QString>
#include <map>
#include <optional>
#include <vector>

#include "review.h"

class Stockfish;

// Why a move is good or bad, as the review says it: a sentence and arrows, from Stockfish's lines in the position
// before the move and after it, and its line where the move and the opponent threaten something (see moveReason).
// Each position is searched once per run, in Stockfish programs of its own, started when first needed.
class MoveExplainer : public QObject {
    Q_OBJECT

public:
    struct Explanation {
        std::optional<chess::Label> label;       // by the chances the move loses; none where Stockfish gave no lines
        QString reason;                          // the review's reason, marked for richText; empty where there is none
        std::vector<chess::ReasonArrow> arrows;  // for the position after the move
    };

    explicit MoveExplainer(QObject *parent = nullptr);

    // Searches a position ahead of the moves that will be explained from it.
    void prepare(const chess::Board &board);
    // Asks why `move` from `board` is good or bad; with `answerHidden`, the reason names nothing of the best move. The
    // answer comes with explained under `id`, after the searches it needs, without a label where Stockfish gives no
    // lines.
    void explain(int id, const chess::Board &board, chess::Move move, bool answerHidden);
    // The asked explanations do not come, and the searches running stop.
    void clear();

    // What a puzzle says about the solver's move, marked for richText: for a move other than the solution's, the
    // verdict ("Rh7 is a blunder.") or, where it loses the chances of a Good move at most, that it is good but not the
    // puzzle's move, or without a label only that it is not the puzzle's move; then the reason.
    static QString puzzleNote(const QString &move, bool solution, const Explanation &explanation);

signals:
    void explained(int id, const MoveExplainer::Explanation &explanation);

private:
    // the best few lines, or the best line only, as for a threat
    enum class Search { Lines, Line };
    struct Asked {
        int id;
        chess::Board board;
        chess::Move move;
        bool answerHidden;
    };
    static QString key(Search search, const chess::Board &board);
    // asks for a search once; a position where the game has ended has its lines at once
    void search(Search search, const chess::Board &board);
    // the search's lines once found, null while searching or where it has not been asked
    const chess::Evaluation *found(Search search, const chess::Board &board) const;
    // the asked explanations whose searches are all found
    void answer();

    Stockfish *stockfish_ = nullptr;
    std::map<QString, std::optional<chess::Evaluation>> searches_; // by key, empty while searching
    std::map<int, std::pair<QString, chess::Board>> searching_;     // Stockfish's ids, with the search's key and position
    int nextId_ = 0;
    std::vector<Asked> asked_;
    int generation_ = 0; // counted up by clear()
};
