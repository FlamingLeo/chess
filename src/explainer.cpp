#include "explainer.h"

#include <QMetaObject>
#include <algorithm>

#include "mainwindow.h"
#include "movetext.h"
#include "stockfish.h"

using namespace chess;

namespace {

// the position with the opponent to move instead, to search what the opponent threatens; empty in check or where the
// game has ended
std::optional<Board> passedPosition(Board board)
{
    if (board.inCheck() || board.result() != Result::Ongoing)
        return std::nullopt;
    board.makeNullMove();
    return board;
}

} // namespace

MoveExplainer::MoveExplainer(QObject *parent) : QObject(parent) {}

QString MoveExplainer::key(Search search, const Board &board)
{
    return (search == Search::Lines ? QStringLiteral("lines ") : QStringLiteral("line ")) + QString::fromStdString(board.fen());
}

void MoveExplainer::search(Search search, const Board &board)
{
    const QString searched = key(search, board);
    if (searches_.count(searched))
        return;
    // mate or stalemate without a search, and nothing without Stockfish
    const Result result = Board(board).result();
    if (result == Result::Checkmate || result == Result::Stalemate) {
        searches_[searched] = Evaluation{EngineLine{Score{result == Result::Checkmate, 0}, {}}};
        return;
    }
    if (!stockfish_) {
        if (Stockfish::program().isEmpty()) {
            searches_[searched] = Evaluation{};
            return;
        }
        stockfish_ = new Stockfish(std::min(4, Stockfish::defaultCount()), this);
        connect(stockfish_, &Stockfish::evaluated, this, [this](int id, const std::vector<Stockfish::Line> &lines) {
            const auto it = searching_.find(id);
            if (it == searching_.end())
                return;
            searches_[it->second.first] = toEvaluation(it->second.second, lines);
            searching_.erase(it);
            answer();
        });
        // the searches not found come back empty
        connect(stockfish_, &Stockfish::failed, this, [this] {
            for (const auto &[id, asked] : searching_)
                searches_[asked.first] = Evaluation{};
            searching_.clear();
            answer();
        });
    }
    searches_[searched] = std::nullopt;
    searching_[nextId_] = {searched, board};
    const QString fen = QString::fromStdString(board.fen());
    if (search == Search::Lines)
        stockfish_->evaluate(nextId_, fen, {});
    else
        stockfish_->evaluateLine(nextId_, fen, {});
    ++nextId_;
}

const Evaluation *MoveExplainer::found(Search search, const Board &board) const
{
    const auto it = searches_.find(key(search, board));
    return it != searches_.end() && it->second ? &*it->second : nullptr;
}

void MoveExplainer::prepare(const Board &board)
{
    search(Search::Lines, board);
    if (const std::optional<Board> passed = passedPosition(board))
        search(Search::Line, *passed);
}

void MoveExplainer::explain(int id, const Board &board, Move move, bool answerHidden)
{
    Board after = board;
    after.makeMove(move);
    prepare(board);
    search(Search::Lines, after);
    if (const std::optional<Board> threat = threatPosition(board, move))
        search(Search::Line, *threat);
    asked_.push_back({id, board, move, answerHidden});
    QMetaObject::invokeMethod(this, &MoveExplainer::answer, Qt::QueuedConnection);
}

void MoveExplainer::clear()
{
    asked_.clear();
    ++generation_;
    if (stockfish_)
        stockfish_->clear();
    for (const auto &[id, asked] : searching_)
        searches_.erase(asked.first);
    searching_.clear();
}

void MoveExplainer::answer()
{
    // the asked ones with all their searches found, answered in the order asked unless one of the answers clears them
    std::vector<std::pair<int, Explanation>> ready;
    for (size_t i = 0; i < asked_.size();) {
        const Asked asked = asked_[i];
        Board after = asked.board;
        after.makeMove(asked.move);
        const std::optional<Board> threatAt = threatPosition(asked.board, asked.move), passedAt = passedPosition(asked.board);
        const Evaluation *before = found(Search::Lines, asked.board), *afterLines = found(Search::Lines, after);
        const Evaluation *threat = threatAt ? found(Search::Line, *threatAt) : nullptr;
        const Evaluation *opponentThreat = passedAt ? found(Search::Line, *passedAt) : nullptr;
        if (!before || !afterLines || (threatAt && !threat) || (passedAt && !opponentThreat)) {
            ++i;
            continue;
        }
        asked_.erase(asked_.begin() + std::ptrdiff_t(i));
        Explanation explanation;
        if (before->empty() || before->front().moves.empty() || afterLines->empty()) {
            ready.emplace_back(asked.id, explanation);
            continue;
        }
        const Label label = classify(chancesLost(before->front().score, afterLines->front().score), asked.move == before->front().moves.front());
        explanation.label = label;
        const Reason reason = moveReason(asked.board, asked.move, label, *before, *afterLines, threat && !threat->empty() ? threat : nullptr,
                                         opponentThreat && !opponentThreat->empty() ? opponentThreat : nullptr, asked.answerHidden);
        explanation.reason = reasonText(reason, asked.board.sideToMove());
        explanation.arrows = reasonArrows(asked.board, asked.move, reason, *afterLines);
        ready.emplace_back(asked.id, explanation);
    }
    const int generation = generation_;
    for (const auto &[id, explanation] : ready)
        if (generation == generation_)
            emit explained(id, explanation);
}

QString MoveExplainer::puzzleNote(const QString &move, bool solution, const Explanation &explanation)
{
    QString note;
    if (!solution)
        note = !explanation.label                  ? tr("%1 is not the puzzle's move.").arg(markMove(move))
               : *explanation.label <= Label::Good ? tr("%1 is good too, but not the puzzle's move.").arg(markMove(move))
                                                   : verdict(*explanation.label, move) + '.';
    if (explanation.reason.isEmpty())
        return note;
    return note.isEmpty() ? explanation.reason : note + ' ' + explanation.reason;
}
