#include "mainwindow.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QMessageBox>
#include <QPainter>
#include <QStyle>
#include <QStyleOption>
#include <QPushButton>
#include <QRadioButton>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QTableWidget>
#include <QThread>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QToolTip>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <random>
#include <utility>

#include "badges.h"
#include "boardlook.h"
#include "boardview.h"
#include "checklist.h"
#include "checkmatestopic.h"
#include "endgamestopic.h"
#include "clock.h"
#include "coordinatestopic.h"
#include "tacticstopic.h"
#include "evalgraph.h"
#include "helpwindow.h"
#include "history.h"
#include "insightswindow.h"
#include "maia.h"
#include "moveline.h"
#include "movetext.h"
#include "openings.h"
#include "pgn.h"
#include "pieces.h"
#include "sounds.h"
#include "stockfish.h"

using namespace chess;

namespace {

// the width of the line around the review's comment, the room inside it, and the gap between its badge and title and
// its captions and values; its sections' line, the room inside it above and below and at the sides, and the gaps
// between the sections and between their rows
constexpr int commentBorder = 2;
constexpr int commentPad = 8;
constexpr int commentGap = 8;
constexpr int sectionBorder = 1;
constexpr int sectionPad = 6;
constexpr int sectionSide = 8;
constexpr int sectionGap = 6;
constexpr int rowGap = 4;

// tabs as high as a line of text and a little more
class CompactTabs : public QTabBar {
protected:
    QSize tabSizeHint(int index) const override
    {
        QSize size = QTabBar::tabSizeHint(index);
        size.setHeight(fontMetrics().height() + 6);
        return size;
    }
};

// a label of one line that ends in "…" where its text does not fit; then the tooltip starts with the whole text
class ElidedLabel : public QLabel {
public:
    QSize minimumSizeHint() const override { return {0, QLabel::minimumSizeHint().height()}; }

protected:
    QString shownText() const { return fontMetrics().elidedText(text(), Qt::ElideRight, contentsRect().width()); }
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        style()->drawItemText(&painter, contentsRect(), int(alignment()), palette(), isEnabled(), shownText(), foregroundRole());
    }
    bool event(QEvent *event) override
    {
        if (event->type() != QEvent::ToolTip || shownText() == text())
            return QLabel::event(event);
        QToolTip::showText(static_cast<QHelpEvent *>(event)->globalPos(), toolTip().isEmpty() ? text() : text() + '\n' + toolTip(), this);
        return true;
    }
};

// Stockfish's ids for the practical chances' lines start here, for the threats' after them and for the branch's
// after those; the review's positions start at 0
constexpr int practicalIds = 1 << 20;
constexpr int threatIds = 1 << 21;
constexpr int branchIds = 1 << 22;
constexpr int liveThreatIds = 1 << 23;
constexpr int chartIds = 1 << 24;
constexpr int bestThreatIds = 1 << 25;

// shortest time from the start of Maia-3's turn until its move appears
const struct {
    const char *name;
    int ms;
} botDelays[] = {{QT_TRANSLATE_NOOP("MainWindow", "None"), 0}, {"0.3 s", 300}, {"0.5 s", 500}, {"1 s", 1000}, {"2 s", 2000}};

// each side's time for the game and the time added after each of its moves, in seconds; the first for none
const struct {
    const char *name;
    int base, increment;
} timeControls[] = {{QT_TRANSLATE_NOOP("MainWindow", "None"), 0, 0},
                    {QT_TRANSLATE_NOOP("MainWindow", "3 min + 2 s"), 180, 2},
                    {QT_TRANSLATE_NOOP("MainWindow", "5 min + 3 s"), 300, 3},
                    {QT_TRANSLATE_NOOP("MainWindow", "10 min + 5 s"), 600, 5},
                    {QT_TRANSLATE_NOOP("MainWindow", "15 min + 10 s"), 900, 10}};

// how long a piece takes to slide to its square
const struct {
    const char *name;
    int ms;
} animationSpeeds[] = {{QT_TRANSLATE_NOOP("MainWindow", "Off"), 0},
                       {QT_TRANSLATE_NOOP("MainWindow", "Fast"), 100},
                       {QT_TRANSLATE_NOOP("MainWindow", "Normal"), 200},
                       {QT_TRANSLATE_NOOP("MainWindow", "Slow"), 400}};

// a checkable entry of the Settings menu's choices, its value as data
void addChoice(QActionGroup *group, const QString &text, int value)
{
    QAction *action = group->addAction(text);
    action->setCheckable(true);
    action->setData(value);
}

// a button in the highlight colour, for the current mode and the main action of a box; disabled, it looks as others do
void setAccent(QWidget *widget, bool on)
{
    QPalette palette = widget->parentWidget() ? widget->parentWidget()->palette() : QApplication::palette();
    if (on)
        for (QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive}) {
            palette.setColor(group, QPalette::Button, palette.color(group, QPalette::Highlight));
            palette.setColor(group, QPalette::ButtonText, palette.color(group, QPalette::HighlightedText));
        }
    widget->setPalette(palette);
}

// the opening names in the program's resources, read on first use
const OpeningBook &openingBook()
{
    static const OpeningBook book = [] {
        OpeningBook b;
        for (const char *name : {"a", "b", "c", "d", "e"}) {
            QFile file(QString(":/openings/%1.tsv").arg(name));
            if (file.open(QIODevice::ReadOnly))
                b.load(file.readAll().toStdString());
        }
        return b;
    }();
    return book;
}

// the moves of the game on `board`, and its first position
std::vector<Move> movesFromStart(Board board, std::string &startFen)
{
    std::vector<Move> moves(board.plies());
    for (size_t i = moves.size(); i > 0; --i) {
        moves[i - 1] = board.lastMove();
        board.unmakeMove();
    }
    startFen = board.fen();
    return moves;
}

// the review's label of a move in the move list, a chess::Label
constexpr int labelRole = Qt::UserRole + 1;
// the branch's row in the move list: its moves with their numbers where they have one, their labels as ints (-1
// before one is known) and the index of the one shown (-1 for none)
constexpr int branchRole = Qt::UserRole + 2;
constexpr int branchLabelsRole = Qt::UserRole + 3;
constexpr int branchShownRole = Qt::UserRole + 4;
// the branch's indent, the room around each move and between its text and badge
constexpr int branchIndent = 12;
constexpr qreal branchPad = 3;
constexpr qreal branchGap = 2;

// the height of a piece image standing in for a letter, and of a line of the branch's moves
qreal pieceIconSize(const QFont &font)
{
    return std::round(QFontMetricsF(font).height() * 1.25);
}

qreal branchLine(const QFont &font)
{
    return pieceIconSize(font) + 4;
}

qreal branchBadge(const QFont &font)
{
    return std::round(branchLine(font) * 0.8);
}

// Where each of the branch's moves goes in its cell: indented, each move's badge after it, in lines that break
// between moves, the lines in the middle of the cell
std::vector<QRectF> branchPlaces(const QStringList &moves, const QVariantList &labels, const QFont &font, bool pieceIcons, const QRectF &cell)
{
    const QFontMetricsF metrics(font);
    const qreal line = branchLine(font), space = metrics.horizontalAdvance(' '), width = cell.width() - branchIndent - branchPad;
    std::vector<QRectF> places;
    qreal x = 0;
    int row = 0;
    for (int k = 0; k < int(moves.size()); ++k) {
        qreal w = pieceIcons ? drawPieceText(nullptr, font, moves[k], 0, {}, 0, pieceIconSize(font)) : metrics.horizontalAdvance(moves[k]);
        w += 2 * branchPad + (labels.value(k, -1).toInt() >= 0 ? branchGap + branchBadge(font) : 0);
        if (k > 0 && x + w > width) {
            ++row;
            x = 0;
        }
        places.emplace_back(x, row * line, w, line);
        x += w + space;
    }
    const qreal top = cell.top() + std::max(0.0, (cell.height() - (row + 1) * line) / 2);
    for (QRectF &place : places)
        place.translate(cell.left() + branchIndent, top);
    return places;
}

// Draws a move with piece images in place of its piece letters (a knight for N) while pieceIcons is on, and the
// badge of its label at the right end once the review has one.
class MoveDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    bool pieceIcons = false;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        if (index.data(branchRole).isValid()) {
            paintBranch(painter, option, index);
            return;
        }
        paintMove(painter, option, index);
        if (const QVariant label = index.data(labelRole); label.isValid()) {
            const qreal d = std::round(option.rect.height() * 0.7);
            drawBadge(*painter, QRectF(option.rect.right() - d - 3, option.rect.center().y() + 0.5 - d / 2, d, d), Label(label.toInt()));
        }
    }

private:
    void paintMove(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
    {
        static const QString letters = QStringLiteral("NBRQK"); // PieceType order from Knight
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        const QString san = opt.text;
        if (!pieceIcons || std::none_of(san.begin(), san.end(), [](QChar c) { return letters.contains(c); })) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        // the cell without text, then text and images where the style puts the text; the images in the text's
        // colour, white pieces on a dark background and black ones on a light one
        const QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
        const int margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, opt.widget) + 1;
        const QRect area = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, opt.widget).adjusted(margin, 0, -margin, 0);
        opt.text.clear();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);
        QPalette::ColorGroup group = opt.state & QStyle::State_Enabled ? QPalette::Normal : QPalette::Disabled;
        if (group == QPalette::Normal && !(opt.state & QStyle::State_Active))
            group = QPalette::Inactive;
        painter->save();
        painter->setPen(opt.palette.color(group, QPalette::Text));
        drawPieceText(painter, opt.font, san, area.left(), QRectF(area), area.center().y() + 0.5, pieceIconSize(opt.font));
        painter->restore();
    }

    // the branch's moves lighter than the game's, the shown one highlighted
    void paintBranch(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
    {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        opt.text.clear();
        const QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);
        const QStringList moves = index.data(branchRole).toStringList();
        const QVariantList labels = index.data(branchLabelsRole).toList();
        const int shown = index.data(branchShownRole).toInt();
        QPalette::ColorGroup group = opt.state & QStyle::State_Enabled ? QPalette::Normal : QPalette::Disabled;
        if (group == QPalette::Normal && !(opt.state & QStyle::State_Active))
            group = QPalette::Inactive;
        const qreal badge = branchBadge(opt.font);
        const std::vector<QRectF> places = branchPlaces(moves, labels, opt.font, pieceIcons, QRectF(opt.rect));
        painter->save();
        painter->setFont(opt.font);
        for (int k = 0; k < int(places.size()); ++k) {
            const QRectF &place = places[size_t(k)];
            if (k == shown)
                painter->fillRect(place, opt.palette.color(group, QPalette::Highlight));
            painter->setPen(opt.palette.color(group, k == shown ? QPalette::HighlightedText : QPalette::Text));
            painter->setOpacity(k == shown ? 1 : 0.6);
            const qreal middle = place.center().y() + 0.5;
            if (pieceIcons)
                drawPieceText(painter, opt.font, moves[k], place.left() + branchPad, place, middle, pieceIconSize(opt.font));
            else
                painter->drawText(place.adjusted(branchPad, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, moves[k]);
            painter->setOpacity(1);
            if (const int label = labels.value(k, -1).toInt(); label >= 0)
                drawBadge(*painter, QRectF(place.right() - branchPad - badge, middle - badge / 2, badge, badge), Label(label));
        }
        painter->restore();
    }
};

// calls `released` with where the left mouse button is let go on the watched widget
class ReleaseFilter : public QObject {
public:
    ReleaseFilter(QObject *parent, std::function<void(QPoint)> released) : QObject(parent), released_(std::move(released)) {}

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::MouseButtonRelease && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton)
            released_(static_cast<QMouseEvent *>(event)->position().toPoint());
        return false;
    }

private:
    std::function<void(QPoint)> released_;
};

QString translated(const char *text)
{
    return QCoreApplication::translate("MainWindow", text);
}

// the local date as a Julian day number
long long today()
{
    return QDate::currentDate().toJulianDay();
}

// a review saved as its day and gap after the first `at` fields of an entry, separated by tabs: due at once if they
// are missing, as in entries from before reviews
Review savedReview(const QStringList &fields, int at)
{
    const QDate due = QDate::fromString(fields.value(at), Qt::ISODate);
    return {due.isValid() ? due.toJulianDay() : 0, std::clamp(fields.value(at + 1).toInt(), 0, int(reviewGaps.size()) - 1)};
}

QString reviewFields(const Review &review)
{
    return QDate::fromJulianDay(review.due).toString(Qt::ISODate) + '\t' + QString::number(review.gap);
}

// A score from White's side: "+0.4", "−3.1", "M3" when White mates in 3, "−M2" when Black mates in 2, "White wins"
// or "Black wins" where the tablebases decide, the result when the side to move is checkmated. `side` is the side
// the score is for.
QString scoreText(Score score, Color side)
{
    if (score.mate && score.value == 0)
        return side == White ? QStringLiteral("0-1") : QStringLiteral("1-0");
    const int value = side == White ? score.value : -score.value;
    if (tablebaseScore(score))
        return value > 0 ? translated(QT_TRANSLATE_NOOP("MainWindow", "White wins")) : translated(QT_TRANSLATE_NOOP("MainWindow", "Black wins"));
    if (score.mate)
        return value > 0 ? QStringLiteral("M%1").arg(value) : QStringLiteral("\u2212M%1").arg(-value);
    const QString number = QString::number(std::abs(value) / 100.0, 'f', 1);
    return number == "0.0" ? number : (value > 0 ? '+' : QChar(0x2212)) + number;
}

// the same for the evaluation bar, without the sign, as the bar shows who is ahead; "Win" where the tablebases decide
QString barText(Score score, Color side)
{
    if (tablebaseScore(score))
        return translated(QT_TRANSLATE_NOOP("MainWindow", "Win"));
    if (score.mate)
        return score.value == 0 ? scoreText(score, side) : QStringLiteral("M%1").arg(std::abs(score.value));
    const double pawns = std::abs(score.value) / 100.0;
    return QString::number(pawns, 'f', pawns >= 9.95 ? 0 : 1);
}

// White's chances on the evaluation bar by a position's evaluation, `side` to move: all or nothing with a mate or
// where the tablebases decide
std::optional<double> barWin(const std::optional<Evaluation> &eval, Color side)
{
    if (!eval || eval->empty())
        return std::nullopt;
    const Score score = eval->front().score;
    const double win = side == White ? winPercent(score) : 100 - winPercent(score);
    return score.mate || tablebaseScore(score) ? std::optional(win > 50 ? 100.0 : 0.0) : win;
}

// whether the review shows Stockfish's best move as an arrow and in Maia-3's row: where it was not the move played
// and that is not best or a book move
bool bestShown(Label label, const EngineLine &best, Move played)
{
    return label != Label::Best && label != Label::Book && !best.moves.empty() && best.moves.front() != played;
}

// the line the review shows as the best one before a move: for a brilliant move that is Stockfish's best, the next
// best where there is one
const EngineLine &shownBest(const Evaluation &before, Move played, std::optional<Label> label)
{
    if (label == Label::Brilliant && !before.front().moves.empty() && before.front().moves.front() == played)
        for (const EngineLine &line : before)
            if (!line.moves.empty() && line.moves.front() != played)
                return line;
    return before.front();
}

// moves from `board` numbered as in "14. Nf3 Nc6 15. O-O" or "14... Nc6 15. O-O", at most `count`
QString lineText(Board board, const std::vector<Move> &moves, int count)
{
    QStringList words;
    for (int i = 0; i < int(moves.size()) && i < count; ++i) {
        if (board.sideToMove() == White)
            words << QStringLiteral("%1.").arg(board.fullmoveNumber());
        else if (i == 0)
            words << QStringLiteral("%1...").arg(board.fullmoveNumber());
        words << QString::fromStdString(board.san(moves[i]));
        board.makeMove(moves[i]);
    }
    return words.join(' ');
}

// a clock as "2:41" or "1:02:50"
QString clockText(double seconds)
{
    const int s = int(seconds);
    const QString minutesAndSeconds = QStringLiteral("%1:%2").arg(s / 60 % 60).arg(s % 60, 2, 10, QChar('0'));
    return s >= 3600 ? QStringLiteral("%1:%2").arg(s / 3600).arg(minutesAndSeconds.rightJustified(5, '0')) : minutesAndSeconds;
}

// time taken for a move as "2.5 s", "12 s" or "1 min 5 s"
QString durationText(double seconds)
{
    if (seconds < 10)
        return translated("%1 s").arg(QString::number(seconds, 'f', seconds == std::floor(seconds) ? 0 : 1));
    const int s = int(seconds);
    return s < 60 ? translated("%1 s").arg(s) : translated("%1 min %2 s").arg(s / 60).arg(s % 60);
}

// a player's name, with the rating if the game has one, as in "Ann (1520)"
QString playerName(const Game &game, const char *color)
{
    const std::string name = game.tag(color), elo = game.tag(std::string(color) + "Elo");
    const QString text = name.empty() ? QStringLiteral("?") : QString::fromStdString(name);
    return elo.empty() || elo == "?" || elo == "-" ? text : QStringLiteral("%1 (%2)").arg(text, QString::fromStdString(elo));
}

// Asks which of several games to open: the index of the chosen one, or -1. Games that cannot be read are listed
// with what is wrong, and cannot be chosen.
int pickGame(QWidget *parent, const std::vector<std::string> &texts)
{
    QDialog dialog(parent);
    dialog.setObjectName("pickGame");
    dialog.setWindowTitle(translated("Open game"));
    auto *list = new QListWidget;
    list->setObjectName("games");
    for (size_t i = 0; i < texts.size(); ++i) {
        Game game;
        const std::string error = readPgn(texts[i], game);
        QString text;
        if (error.empty()) {
            QStringList details;
            for (const char *tag : {"Result", "Date", "Event"})
                if (const std::string value = game.tag(tag); !value.empty() && value.find('?') == std::string::npos && value != "*")
                    details << QString::fromStdString(value);
            text = translated("%1. %2 vs %3").arg(i + 1).arg(playerName(game, "White"), playerName(game, "Black"));
            if (!details.isEmpty())
                text += QStringLiteral(", ") + details.join(QStringLiteral(", "));
        } else {
            text = translated("%1. Cannot be opened: %2").arg(i + 1).arg(QString::fromStdString(error));
        }
        auto *item = new QListWidgetItem(text, list);
        if (!error.empty())
            item->setFlags(item->flags() & ~(Qt::ItemIsEnabled | Qt::ItemIsSelectable));
        else if (!list->currentItem())
            list->setCurrentItem(item);
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Open | QDialogButtonBox::Cancel);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(list, &QListWidget::itemActivated, &dialog, &QDialog::accept);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(translated("This file has %1 games. Which one do you want to open?").arg(texts.size())));
    layout->addWidget(list);
    layout->addWidget(buttons);
    dialog.resize(560, 360);
    QListWidgetItem *chosen = dialog.exec() == QDialog::Accepted ? list->currentItem() : nullptr;
    return chosen && (chosen->flags() & Qt::ItemIsEnabled) ? list->row(chosen) : -1;
}

// how long the opponent's moves in a puzzle wait, and a wrong move stays before it is taken back
constexpr int puzzleDelayMs = 500;
constexpr int puzzleInfoLines = 4; // the Puzzle box's height at least, in lines
constexpr int wrongTryIds = 1 << 20; // the explainer's ids of wrong moves in puzzles, after those of the puzzle's moves

// lichess's puzzle themes by their names in its puzzle database, with the names shown
const std::pair<const char *, const char *> themeNames[] = {
    {"advancedPawn", QT_TRANSLATE_NOOP("MainWindow", "Advanced pawn")},
    {"advantage", QT_TRANSLATE_NOOP("MainWindow", "Advantage")},
    {"anastasiaMate", QT_TRANSLATE_NOOP("MainWindow", "Anastasia's mate")},
    {"arabianMate", QT_TRANSLATE_NOOP("MainWindow", "Arabian mate")},
    {"attackingF2F7", QT_TRANSLATE_NOOP("MainWindow", "Attacking f2 or f7")},
    {"attraction", QT_TRANSLATE_NOOP("MainWindow", "Attraction")},
    {"backRankMate", QT_TRANSLATE_NOOP("MainWindow", "Back rank mate")},
    {"balestraMate", QT_TRANSLATE_NOOP("MainWindow", "Balestra mate")},
    {"bishopEndgame", QT_TRANSLATE_NOOP("MainWindow", "Bishop endgame")},
    {"blindSwineMate", QT_TRANSLATE_NOOP("MainWindow", "Blind swine mate")},
    {"bodenMate", QT_TRANSLATE_NOOP("MainWindow", "Boden's mate")},
    {"capturingDefender", QT_TRANSLATE_NOOP("MainWindow", "Capturing the defender")},
    {"castling", QT_TRANSLATE_NOOP("MainWindow", "Castling")},
    {"clearance", QT_TRANSLATE_NOOP("MainWindow", "Clearance")},
    {"collinearMove", QT_TRANSLATE_NOOP("MainWindow", "Collinear move")},
    {"cornerMate", QT_TRANSLATE_NOOP("MainWindow", "Corner mate")},
    {"crushing", QT_TRANSLATE_NOOP("MainWindow", "Crushing")},
    {"defensiveMove", QT_TRANSLATE_NOOP("MainWindow", "Defensive move")},
    {"deflection", QT_TRANSLATE_NOOP("MainWindow", "Deflection")},
    {"discoveredAttack", QT_TRANSLATE_NOOP("MainWindow", "Discovered attack")},
    {"discoveredCheck", QT_TRANSLATE_NOOP("MainWindow", "Discovered check")},
    {"doubleBishopMate", QT_TRANSLATE_NOOP("MainWindow", "Double bishop mate")},
    {"doubleCheck", QT_TRANSLATE_NOOP("MainWindow", "Double check")},
    {"dovetailMate", QT_TRANSLATE_NOOP("MainWindow", "Dovetail mate")},
    {"endgame", QT_TRANSLATE_NOOP("MainWindow", "Endgame")},
    {"enPassant", QT_TRANSLATE_NOOP("MainWindow", "En passant")},
    {"epauletteMate", QT_TRANSLATE_NOOP("MainWindow", "Epaulette mate")},
    {"equality", QT_TRANSLATE_NOOP("MainWindow", "Equality")},
    {"exposedKing", QT_TRANSLATE_NOOP("MainWindow", "Exposed king")},
    {"fork", QT_TRANSLATE_NOOP("MainWindow", "Fork")},
    {"hangingPiece", QT_TRANSLATE_NOOP("MainWindow", "Hanging piece")},
    {"hookMate", QT_TRANSLATE_NOOP("MainWindow", "Hook mate")},
    {"interference", QT_TRANSLATE_NOOP("MainWindow", "Interference")},
    {"intermezzo", QT_TRANSLATE_NOOP("MainWindow", "Intermezzo")},
    {"killBoxMate", QT_TRANSLATE_NOOP("MainWindow", "Kill box mate")},
    {"kingsideAttack", QT_TRANSLATE_NOOP("MainWindow", "Kingside attack")},
    {"knightEndgame", QT_TRANSLATE_NOOP("MainWindow", "Knight endgame")},
    {"long", QT_TRANSLATE_NOOP("MainWindow", "Long puzzle")},
    {"master", QT_TRANSLATE_NOOP("MainWindow", "Master games")},
    {"masterVsMaster", QT_TRANSLATE_NOOP("MainWindow", "Master vs master games")},
    {"mate", QT_TRANSLATE_NOOP("MainWindow", "Mate")},
    {"mateIn1", QT_TRANSLATE_NOOP("MainWindow", "Mate in 1")},
    {"mateIn2", QT_TRANSLATE_NOOP("MainWindow", "Mate in 2")},
    {"mateIn3", QT_TRANSLATE_NOOP("MainWindow", "Mate in 3")},
    {"mateIn4", QT_TRANSLATE_NOOP("MainWindow", "Mate in 4")},
    {"mateIn5", QT_TRANSLATE_NOOP("MainWindow", "Mate in 5")},
    {"middlegame", QT_TRANSLATE_NOOP("MainWindow", "Middlegame")},
    {"morphysMate", QT_TRANSLATE_NOOP("MainWindow", "Morphy's mate")},
    {"oneMove", QT_TRANSLATE_NOOP("MainWindow", "One-move puzzle")},
    {"opening", QT_TRANSLATE_NOOP("MainWindow", "Opening phase")},
    {"operaMate", QT_TRANSLATE_NOOP("MainWindow", "Opera mate")},
    {"pawnEndgame", QT_TRANSLATE_NOOP("MainWindow", "Pawn endgame")},
    {"pillsburysMate", QT_TRANSLATE_NOOP("MainWindow", "Pillsbury's mate")},
    {"pin", QT_TRANSLATE_NOOP("MainWindow", "Pin")},
    {"promotion", QT_TRANSLATE_NOOP("MainWindow", "Promotion")},
    {"queenEndgame", QT_TRANSLATE_NOOP("MainWindow", "Queen endgame")},
    {"queenRookEndgame", QT_TRANSLATE_NOOP("MainWindow", "Queen and rook endgame")},
    {"queensideAttack", QT_TRANSLATE_NOOP("MainWindow", "Queenside attack")},
    {"quietMove", QT_TRANSLATE_NOOP("MainWindow", "Quiet move")},
    {"rookEndgame", QT_TRANSLATE_NOOP("MainWindow", "Rook endgame")},
    {"sacrifice", QT_TRANSLATE_NOOP("MainWindow", "Sacrifice")},
    {"short", QT_TRANSLATE_NOOP("MainWindow", "Short puzzle")},
    {"skewer", QT_TRANSLATE_NOOP("MainWindow", "Skewer")},
    {"smotheredMate", QT_TRANSLATE_NOOP("MainWindow", "Smothered mate")},
    {"superGM", QT_TRANSLATE_NOOP("MainWindow", "Super GM games")},
    {"swallowstailMate", QT_TRANSLATE_NOOP("MainWindow", "Swallow's tail mate")},
    {"trappedPiece", QT_TRANSLATE_NOOP("MainWindow", "Trapped piece")},
    {"triangleMate", QT_TRANSLATE_NOOP("MainWindow", "Triangle mate")},
    {"underPromotion", QT_TRANSLATE_NOOP("MainWindow", "Underpromotion")},
    {"veryLong", QT_TRANSLATE_NOOP("MainWindow", "Very long puzzle")},
    {"vukovicMate", QT_TRANSLATE_NOOP("MainWindow", "Vukovic mate")},
    {"xRayAttack", QT_TRANSLATE_NOOP("MainWindow", "X-ray attack")},
    {"zugzwang", QT_TRANSLATE_NOOP("MainWindow", "Zugzwang")},
};

// a theme's name as shown, lichess's own if it is not in the list
QString themeName(const std::string &theme)
{
    for (auto [name, shown] : themeNames)
        if (theme == name)
            return translated(shown);
    return QString::fromStdString(theme);
}

// lichess's tag for an opening's name in its puzzle database: without accents, apostrophes, colons and commas, and
// with underscores for spaces, as in "Kings_Pawn_Game"
QString openingTag(const QString &name)
{
    QString tag;
    for (QChar c : name.normalized(QString::NormalizationForm_D))
        if (c.category() != QChar::Mark_NonSpacing && c != '\'' && c != ':' && c != ',')
            tag += c == ' ' ? QChar('_') : c;
    return tag;
}

// the Theme list's entries: each key, name and the lichess themes it stands for
struct ThemeGroup {
    const char *key;
    const char *name;
    std::vector<std::string> themes;
};
const std::vector<ThemeGroup> &themeGroups()
{
    static const std::vector<ThemeGroup> groups{
        {"mateIn1", QT_TRANSLATE_NOOP("MainWindow", "Mate in 1"), {"mateIn1"}},
        {"mateIn2", QT_TRANSLATE_NOOP("MainWindow", "Mate in 2"), {"mateIn2"}},
        {"mateIn3", QT_TRANSLATE_NOOP("MainWindow", "Mate in 3 or more"), {"mateIn3", "mateIn4", "mateIn5"}},
        {"fork", QT_TRANSLATE_NOOP("MainWindow", "Fork"), {"fork"}},
        {"pin", QT_TRANSLATE_NOOP("MainWindow", "Pin"), {"pin"}},
        {"skewer", QT_TRANSLATE_NOOP("MainWindow", "Skewer"), {"skewer"}},
        {"discoveredAttack", QT_TRANSLATE_NOOP("MainWindow", "Discovered attack"), {"discoveredAttack", "discoveredCheck", "doubleCheck"}},
        {"sacrifice", QT_TRANSLATE_NOOP("MainWindow", "Sacrifice"), {"sacrifice"}},
        {"hangingPiece", QT_TRANSLATE_NOOP("MainWindow", "Hanging piece"), {"hangingPiece"}},
        {"defensiveMove", QT_TRANSLATE_NOOP("MainWindow", "Defensive move"), {"defensiveMove"}},
        {"promotion", QT_TRANSLATE_NOOP("MainWindow", "Promotion"), {"promotion", "underPromotion"}},
        {"kingAttack", QT_TRANSLATE_NOOP("MainWindow", "King attack"), {"kingsideAttack", "queensideAttack", "exposedKing", "attackingF2F7"}},
    };
    return groups;
}

// the indexes of the named themes in the puzzles' themes, of those the puzzles have
std::vector<int> themeIndexes(const PuzzleSet &set, const std::vector<std::string> &names)
{
    std::vector<int> indexes;
    for (const std::string &name : names)
        if (const auto found = std::find(set.themes().begin(), set.themes().end(), name); found != set.themes().end())
            indexes.push_back(int(found - set.themes().begin()));
    return indexes;
}

QString puzzleCount(int count)
{
    return count == 1 ? translated("1 puzzle") : translated("%1 puzzles").arg(count);
}

// a list kept in the settings, also as one value, as earlier versions kept a choice
QStringList savedList(const QVariant &value)
{
    return value.typeId() == QMetaType::QStringList ? value.toStringList() : QStringList{value.toString()};
}

// the colour a share `t` of the way from `a` to `b`
QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(a.redF() * (1 - t) + b.redF() * t, a.greenF() * (1 - t) + b.greenF() * t, a.blueF() * (1 - t) + b.blueF() * t);
}

// a label's style sheet for an accuracy: a faint background on `base` from red at 50 or less through yellow at 70 to
// green at 90 or more; none without an accuracy
QString accuracySheet(std::optional<double> accuracy, const QColor &base)
{
    if (!accuracy)
        return {};
    const double t = std::clamp((*accuracy - 50) / 40, 0.0, 1.0);
    const QColor color = t < 0.5 ? mix(labelColor(Label::Blunder), labelColor(Label::Inaccuracy), t * 2)
                                 : mix(labelColor(Label::Inaccuracy), labelColor(Label::Best), t * 2 - 1);
    return QStringLiteral("QLabel { background-color: %1; border-radius: 3px; padding: 0 3px; }").arg(mix(base, color, 0.3).name());
}

// a floppy disk drawn in `ink`, `size` pixels square, for the save button
QPixmap floppyPixmap(const QColor &ink, int size, qreal ratio)
{
    QPixmap pixmap(QSize(size, size) * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    // on a grid of 24 units: the body with its top right corner cut off, the shutter at the top with its slot, and the
    // label at the bottom
    painter.scale(size / 24.0, size / 24.0);
    painter.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    painter.drawPolygon(QPolygonF{{3.5, 3.5}, {17, 3.5}, {20.5, 7}, {20.5, 20.5}, {3.5, 20.5}});
    painter.drawRect(QRectF(7.5, 3.5, 8, 5.5));
    painter.fillRect(QRectF(12, 4.8, 2, 3), ink);
    painter.drawRect(QRectF(6.5, 13, 11, 7.5));
    return pixmap;
}

// a square in the colour of `side` with a grey border, for the side an opening course teaches
QIcon sideMark(Color side)
{
    QIcon icon;
    for (const int size : {16, 32}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(size / 16.0, size / 16.0);
        painter.setPen(QPen(QColor(128, 128, 128), 1));
        painter.setBrush(side == White ? QColor(250, 250, 250) : QColor(30, 30, 30));
        painter.drawRoundedRect(QRectF(2.5, 2.5, 11, 11), 2, 2);
        icon.addPixmap(pixmap);
    }
    return icon;
}

// the reason for a draw by the rules, as a line under "Draw"
QString drawReason(Result result)
{
    switch (result) {
    case Result::Stalemate:
        return translated("By stalemate.");
    case Result::FiftyMoves:
        return translated("By the 50-move rule.");
    case Result::Repetition:
        return translated("By threefold repetition.");
    default:
        return translated("By insufficient material.");
    }
}

} // namespace

// a count in a small red circle at the top right corner of its parent, hidden at 0
class CornerBadge : public QLabel {
public:
    explicit CornerBadge(QWidget *parent) : QLabel(parent)
    {
        setAlignment(Qt::AlignCenter);
        QFont small = font();
        small.setBold(true);
        small.setPointSizeF(small.pointSizeF() * 0.75);
        setFont(small);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        parent->installEventFilter(this);
        hide();
    }
    void setCount(int count)
    {
        if (count == count_)
            return;
        count_ = count;
        setText(count > 99 ? QStringLiteral("99+") : QString::number(count));
        const int height = fontMetrics().height();
        resize(std::max(height, fontMetrics().horizontalAdvance(text()) + height / 2), height);
        setStyleSheet(QStringLiteral("background: #c83228; color: white; border-radius: %1px;").arg(height / 2));
        place();
        setVisible(count > 0);
    }

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::Resize)
            place();
        return false;
    }

private:
    void place() { move(parentWidget()->width() - width() - 2, 1); }
    int count_ = 0;
};

MainWindow::MainWindow()
{
    setWindowTitle(tr("Chess"));
    loadBoardLook();

    view_ = new BoardView;
    view_->setObjectName("board");

    // the status card: an icon two lines high, then the bold title over the lines under it, in the middle of the card
    statusCard_ = new QFrame;
    statusCard_->setObjectName("statusCard");
    // no higher than its contents, also where a study topic leaves room for the moves free
    statusCard_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    status_ = new QLabel;
    status_->setObjectName("status");
    status_->setWordWrap(true);
    QFont statusFont = status_->font();
    statusFont.setBold(true);
    statusFont.setPointSizeF(statusFont.pointSizeF() * 1.2);
    status_->setFont(statusFont);
    statusDetail_ = new QLabel;
    statusDetail_->setObjectName("statusDetail");
    statusDetail_->setTextFormat(Qt::RichText);
    statusDetail_->setWordWrap(true);
    statusIcon_ = new QLabel;
    statusIcon_->setObjectName("statusIcon");
    const int iconSize = status_->fontMetrics().lineSpacing() + statusDetail_->fontMetrics().lineSpacing();
    statusIcon_->setFixedSize(iconSize, iconSize);
    // for an opened game, a cross at the right of the title that closes it
    closeGame_ = new QToolButton;
    closeGame_->setObjectName("closeGame");
    closeGame_->setAutoRaise(true);
    closeGame_->setText(QStringLiteral("\u00d7"));
    closeGame_->setFont(statusFont);
    const int titleHeight = status_->fontMetrics().lineSpacing();
    closeGame_->setFixedSize(titleHeight, titleHeight);
    closeGame_->setToolTip(tr("Close the game: the analysis board from the usual position"));
    closeGame_->hide();
    connect(closeGame_, &QToolButton::clicked, this, &MainWindow::closeGame);
    auto *titleRow = new QHBoxLayout;
    titleRow->setSpacing(4);
    titleRow->addWidget(status_, 1);
    titleRow->addWidget(closeGame_, 0, Qt::AlignTop);
    auto *statusTexts = new QVBoxLayout;
    statusTexts->setSpacing(0);
    statusTexts->addStretch();
    statusTexts->addLayout(titleRow);
    statusTexts->addWidget(statusDetail_);
    statusTexts->addStretch();
    auto *cardLayout = new QHBoxLayout(statusCard_);
    cardLayout->setContentsMargins(8, 6, 8, 6);
    cardLayout->setSpacing(8);
    cardLayout->addWidget(statusIcon_, 0, Qt::AlignVCenter);
    cardLayout->addLayout(statusTexts, 1);
    // three lines high, the title and two under it, so the panel below does not move between the states
    {
        QLabel title(QStringLiteral("A")), details(QStringLiteral("A<br>A"));
        title.setFont(status_->font());
        details.setFont(statusDetail_->font());
        cardLayout->addStrut(title.sizeHint().height() + details.sizeHint().height());
    }
    // once the game is saved, "Saved" before the save button
    statusSaved_ = new QLabel(tr("Saved"));
    statusSaved_->setObjectName("statusSaved");
    statusSaved_->hide();
    cardLayout->addWidget(statusSaved_, 0, Qt::AlignVCenter);
    // once the game is over, a button for Save game… at the right
    statusSave_ = new QToolButton;
    statusSave_->setObjectName("statusSave");
    statusSave_->setAutoRaise(true);
    statusSave_->setIconSize(QSize(22, 22));
    statusSave_->hide();
    cardLayout->addWidget(statusSave_, 0, Qt::AlignVCenter);

    opening_ = new ElidedLabel;
    opening_->setObjectName("opening");
    // a line high also while empty, so the move list does not move down when the first name appears
    opening_->setMinimumHeight(opening_->fontMetrics().lineSpacing());

    // long texts wrap, or the opening's name is cut short, instead of widening the side panel
    for (QLabel *label : {status_, statusDetail_, opening_}) {
        QSizePolicy policy = label->sizePolicy();
        policy.setHorizontalPolicy(QSizePolicy::Ignored);
        label->setSizePolicy(policy);
    }

    moves_ = new QTableWidget(0, 2);
    moves_->setObjectName("moves");
    moves_->setHorizontalHeaderLabels({tr("White"), tr("Black")});
    moves_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    moves_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    moves_->setSelectionMode(QAbstractItemView::NoSelection);
    moves_->setFocusPolicy(Qt::NoFocus);
    auto *moveDelegate = new MoveDelegate(moves_);
    moves_->setItemDelegate(moveDelegate);
    // as low as its header and a row where the window is full, below its scroll bar's own height
    moves_->setMinimumHeight(moves_->horizontalHeader()->sizeHint().height() + moves_->verticalHeader()->defaultSectionSize() + 2 * moves_->frameWidth());

    maiaInstalled_ = !Maia::program().isEmpty();

    // the ratings of the players Maia-3 learned from
    maiaElo_ = new QComboBox;
    maiaElo_->setObjectName("maiaElo");
    maiaElo_->addItem(QString(), 0);
    for (int elo = 600; elo <= 2600; elo += 100)
        maiaElo_->addItem(QString::number(elo), elo);
    maiaElo_->setCurrentIndex(maiaElo_->findData(1500));

    // the Settings menu's choices and switches
    delay_ = new QActionGroup(this);
    delay_->setObjectName("delay");
    for (const auto &d : botDelays)
        addChoice(delay_, tr(d.name), d.ms);
    delay_->actions()[2]->setChecked(true);
    animation_ = new QActionGroup(this);
    animation_->setObjectName("animation");
    for (const auto &a : animationSpeeds)
        addChoice(animation_, tr(a.name), a.ms);
    animation_->actions()[2]->setChecked(true);
    const auto newSwitch = [this](const QString &text, const char *name, bool on) {
        auto *action = new QAction(text, this);
        action->setObjectName(name);
        action->setCheckable(true);
        action->setChecked(on);
        return action;
    };
    sound_ = newSwitch(tr("Sound"), "sound", true);
    soundSet_ = new QActionGroup(this);
    soundSet_->setObjectName("soundSet");
    pieceIcons_ = newSwitch(tr("Piece icons in moves"), "pieceIcons", false);
    pieceIcons_->setToolTip(tr("Show pieces as images instead of letters"));
    activityTitle_ = newSwitch(tr("Activity in the window title"), "activityTitle", true);
    activityTitle_->setToolTip(tr("What is going on, e.g. \"Your move \u00b7 Play \u00b7 Chess\"; when off, the title is only Chess"));
    boardLook_ = new QAction(tr("Board and pieces…"), this);
    boardLook_->setObjectName("boardLook");
    humanTime_ = newSwitch(tr("Human-like thinking time"), "humanTime", false);
    humanTime_->setToolTip(tr("With a clock, Maia-3 takes as long as a player of its rating"));
    drawsResign_ = newSwitch(tr("Draw offers and resigning"), "drawsResign", false);
    keepGames_ = newSwitch(tr("Keep finished games"), "keepGames", false);
    keepGames_->setToolTip(tr("Keep finished games and their reviews for Insights"));
    askToSave_ = newSwitch(tr("Ask before leaving a game"), "askToSave", true);
    askToSave_->setToolTip(tr("A question before an unsaved game against Maia-3 is lost"));
    askToClose_ = newSwitch(tr("Ask before closing the analysis"), "askToCloseAnalysis", true);
    askToClose_->setToolTip(tr("A question before the analysis board's moves, a review or an opened game in the Analysis tab are closed"));
    liveBar_ = newSwitch(tr("Evaluation bar"), "liveBar", false);
    liveBar_->setToolTip(tr("Stockfish's evaluation beside the board"));
    liveFeedback_ = newSwitch(tr("Move feedback"), "liveFeedback", false);
    liveFeedback_->setToolTip(tr("Each move's label and the review's comment on it"));
    liveBest_ = newSwitch(tr("Best move"), "liveBest", false);
    liveBest_->setToolTip(tr("Stockfish's best move as a blue arrow on your turn"));
    liveThreat_ = newSwitch(tr("Threat"), "liveThreat", false);
    liveThreat_->setToolTip(tr("What Maia-3 threatens as a red arrow on your turn"));
    viewBar_ = newSwitch(tr("Evaluation bar"), "viewBar", true);
    viewBar_->setToolTip(tr("Stockfish's evaluation beside the board"));
    viewBest_ = newSwitch(tr("Best move"), "viewBest", true);
    viewBest_->setToolTip(tr("Stockfish's best move as a blue arrow"));
    viewThreat_ = newSwitch(tr("Threat"), "viewThreat", false);
    viewThreat_->setToolTip(tr("What the side that just moved threatens on the analysis board, as a red arrow and a line"));
    viewNoteArrows_ = newSwitch(tr("Note arrows"), "viewNoteArrows", true);
    viewNoteArrows_->setToolTip(tr("Arrows for what the review's note names"));
    viewLines_ = newSwitch(tr("Stockfish's lines"), "viewLines", true);
    viewLines_->setToolTip(tr("Stockfish's best lines in the analysis box, and the best line and reply in a review"));
    courseCheck_ = newSwitch(tr("Opening check"), "courseCheck", true);
    courseCheck_->setToolTip(tr("At the end of a game, the opening against the courses with a line learned: a learned line left is due in "
                                "Study today, and a due line played to its end counts as practised"));

    takeBack_ = new QPushButton(tr("Take back"));
    takeBack_->setObjectName("takeBack");
    takeBack_->setShortcut(QKeySequence::Undo);
    takeBack_->setToolTip(tr("Take back your last move (%1)").arg(takeBack_->shortcut().toString(QKeySequence::NativeText)));

    resign_ = new QPushButton(tr("Resign"));
    resign_->setObjectName("resign");

    offerDraw_ = new QPushButton(tr("Offer draw"));
    offerDraw_->setObjectName("offerDraw");

    playOn_ = new QPushButton(tr("Play on"));
    playOn_->setObjectName("playOn");
    analysisPlayOn_ = new QPushButton(tr("Play on"));
    analysisPlayOn_->setObjectName("analysisPlayOn");
    for (QPushButton *button : {playOn_, analysisPlayOn_})
        button->setToolTip(tr("Play Maia-3 from this position, as the side at the bottom"));

    flip_ = new QPushButton(tr("Flip board"));
    flip_->setObjectName("flip");
    flip_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_F));
    flip_->setToolTip(tr("Turn the board around (%1)").arg(flip_->shortcut().toString(QKeySequence::NativeText)));

    back_ = new QToolButton;
    back_->setObjectName("back");
    back_->setArrowType(Qt::LeftArrow);
    back_->setToolTip(tr("Show the move before (%1)").arg(QKeySequence(Qt::Key_Left).toString(QKeySequence::NativeText)));
    forward_ = new QToolButton;
    forward_->setObjectName("forward");
    forward_->setArrowType(Qt::RightArrow);
    forward_->setToolTip(tr("Show the next move (%1)").arg(QKeySequence(Qt::Key_Right).toString(QKeySequence::NativeText)));
    for (QToolButton *button : {back_, forward_})
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    // the Game menu
    newGame_ = new QAction(tr("New game"), this);
    newGame_->setObjectName("newGameAction");
    newGame_->setShortcut(QKeySequence::New);
    newGame_->setEnabled(maiaInstalled_);
    open_ = new QAction(tr("Open game…"), this);
    open_->setObjectName("open");
    open_->setShortcut(QKeySequence::Open);
    paste_ = new QAction(tr("Paste game…"), this);
    paste_->setObjectName("paste");
    save_ = new QAction(tr("Save game…"), this);
    save_->setObjectName("save");
    save_->setShortcut(QKeySequence::Save);
    save_->setIconVisibleInMenu(false);
    save_->setToolTip(tr("Save game… (%1)").arg(save_->shortcut().toString(QKeySequence::NativeText)));
    statusSave_->setDefaultAction(save_);
    insightsAction_ = new QAction(tr("Insights…"), this);
    insightsAction_->setObjectName("insights");

    stockfishInstalled_ = !Stockfish::program().isEmpty();
    review_ = new QPushButton(tr("Review game"));
    review_->setObjectName("review");

    // the mode bar: a game against Maia-3, the puzzles, the opening courses or the analysis board, the one shown in the
    // highlight colour
    playButton_ = new QPushButton(tr("Play"));
    playButton_->setObjectName("play");
    playButton_->setToolTip(tr("Play Maia-3"));
    puzzlesButton_ = new QPushButton(tr("Puzzles"));
    puzzlesButton_->setObjectName("puzzles");
    studyButton_ = new QPushButton(tr("Study"));
    studyButton_->setObjectName("study");
    analysisButton_ = new QPushButton(tr("Analysis"));
    analysisButton_->setObjectName("analysis");
    analysisButton_->setToolTip(tr("Analyse positions with Stockfish"));
    auto *modes = new QButtonGroup(this);
    auto *modeBar = new QHBoxLayout;
    modeBar->setSpacing(0);
    for (QPushButton *button : {playButton_, puzzlesButton_, studyButton_, analysisButton_}) {
        button->setCheckable(true);
        QFont font = button->font();
        font.setBold(true);
        button->setFont(font);
        button->setMinimumHeight(button->sizeHint().height() * 4 / 3);
        modes->addButton(button);
        modeBar->addWidget(button);
    }
    playButton_->setChecked(true);
    studyBadge_ = new CornerBadge(studyButton_);
    studyBadge_->setObjectName("studyBadge");
    puzzlesBadge_ = new CornerBadge(puzzlesButton_);
    puzzlesBadge_->setObjectName("puzzlesBadge");

    nextKey_ = new QPushButton(tr("Next key move"));
    nextKey_->setObjectName("nextKey");
    nextKey_->setToolTip(tr("Show the next inaccuracy, mistake, miss or blunder"));

    retry_ = new QPushButton(tr("Retry"));
    retry_->setObjectName("retry");
    retry_->setToolTip(tr("Find a better move than this one"));

    // the review: White's chances over the game, or in a tab of its own each move's time where the game has clock
    // times, then each side's accuracy and how many moves had each label; the tabs go beside the opening's name
    graph_ = new EvalGraph;
    graph_->setObjectName("graph");
    timeGraph_ = new TimeGraph;
    timeGraph_->setObjectName("timeGraph");
    graphs_ = new QStackedWidget;
    graphs_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    graphs_->addWidget(graph_);
    graphs_->addWidget(timeGraph_);
    graphTabs_ = new CompactTabs;
    graphTabs_->setObjectName("graphTabs");
    graphTabs_->setDocumentMode(true);
    graphTabs_->setExpanding(false);
    graphTabs_->addTab(tr("Chances"));
    graphTabs_->addTab(tr("Move times"));
    graphTabs_->setTabToolTip(0, tr("White's chances over the game, by Stockfish"));
    graphTabs_->setTabToolTip(1, tr("How long each move took"));
    connect(graphTabs_, &QTabBar::currentChanged, graphs_, &QStackedWidget::setCurrentIndex);
    auto *summary = new QGridLayout;
    summary->setContentsMargins(0, 0, 0, 0);
    summary->setHorizontalSpacing(2);
    summary->setVerticalSpacing(2);
    summary->addWidget(new QLabel(tr("Accuracy")), 0, 0, 1, 2, Qt::AlignRight);
    badgeSize_ = std::max(16, fontMetrics().height());
    // Brilliant, Great and Tricky come from Maia-3
    maiaReviewInstalled_ = !MaiaReview::python().isEmpty();
    const auto shownLabel = [this](int k) {
        return maiaReviewInstalled_ || (Label(k) != Label::Brilliant && Label(k) != Label::Great && Label(k) != Label::Tricky);
    };
    for (int k = 0; k < labelCount; ++k) {
        auto *header = new QLabel;
        header->setPixmap(badgePixmap(Label(k), badgeSize_, devicePixelRatioF()));
        header->setToolTip(labelName(Label(k)));
        if (!shownLabel(k))
            header->hide();
        summary->addWidget(header, 0, k + 2, Qt::AlignCenter);
    }
    for (Color side : {White, Black}) {
        const QString name = side == White ? QStringLiteral("White") : QStringLiteral("Black");
        summary->addWidget(new QLabel(side == White ? tr("White") : tr("Black")), side + 1, 0);
        accuracyCells_[side] = new QLabel;
        accuracyCells_[side]->setObjectName("accuracy" + name);
        accuracyCells_[side]->setMinimumWidth(accuracyCells_[side]->fontMetrics().horizontalAdvance(QStringLiteral("100.0")));
        summary->addWidget(accuracyCells_[side], side + 1, 1, Qt::AlignRight);
        for (int k = 0; k < labelCount; ++k) {
            countCells_[side][k] = new QLabel;
            countCells_[side][k]->setObjectName(QStringLiteral("count%1%2").arg(name).arg(k));
            countCells_[side][k]->setToolTip(labelName(Label(k)));
            if (!shownLabel(k))
                countCells_[side][k]->hide();
            summary->addWidget(countCells_[side][k], side + 1, k + 2, Qt::AlignCenter);
        }
    }
    summary->setColumnStretch(0, 1);

    // each side's rating as estimated with Maia-3, if it is installed
    rating_ = new QLabel;
    rating_->setObjectName("rating");
    rating_->setTextFormat(Qt::RichText);
    rating_->setWordWrap(true);
    QSizePolicy ratingPolicy = rating_->sizePolicy();
    ratingPolicy.setHorizontalPolicy(QSizePolicy::Ignored);
    rating_->setSizePolicy(ratingPolicy);
    if (!maiaReviewInstalled_)
        rating_->hide();

    // what the review says about the shown move, in a box of one height coloured by the move's label: the badge
    // and the verdict, then the evaluation and why, the best line and the best reply in a box of their own, and the
    // other lines
    // the comment: its badge and title, then a section of rows, why, and a section of the best line and reply, or
    // at the start the phases in the place of the last two
    commentBox_ = new QFrame;
    commentBox_->setObjectName("commentBox");
    commentBadge_ = new QLabel;
    commentBadge_->setObjectName("commentBadge");
    commentBadge_->setFixedSize(badgeSize_, badgeSize_);
    commentTitle_ = new QLabel;
    commentTitle_->setObjectName("commentTitle");
    QFont bold = commentTitle_->font();
    bold.setBold(true);
    commentTitle_->setFont(bold);
    commentTitle_->setTextFormat(Qt::RichText);
    commentTitle_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto *commentHead = new QHBoxLayout;
    commentHead->setSpacing(commentGap);
    commentHead->addWidget(commentBadge_);
    commentHead->addWidget(commentTitle_, 1);
    const auto section = [](const char *name) {
        auto *frame = new QFrame;
        frame->setObjectName(name);
        return frame;
    };
    const auto text = [](const char *name, const QFont &font) {
        auto *label = new QLabel;
        label->setObjectName(name);
        label->setFont(font);
        label->setTextFormat(Qt::PlainText);
        return label;
    };
    // a row: its bold caption in a column as wide as the widest, then its value
    const QFontMetrics boldMetrics(bold);
    int captionWidth = 0;
    QLabel measure;
    measure.setFont(bold);
    for (const QString &caption :
         {tr("Evaluation"), tr("Maia-3 at %1").arg(8888), tr("In practice"), tr("Time"), tr("Course"), tr("Best"), tr("Best reply")}) {
        measure.setText(caption);
        captionWidth = std::max(captionWidth, measure.sizeHint().width());
    }
    const int rowHeight = std::max(fontMetrics().height() + 2, fontMetrics().lineSpacing());
    const auto addRow = [&](QBoxLayout *layout, const char *name, QLabel *&caption, QWidget *value) {
        auto *row = new QWidget;
        row->setObjectName(QString(name) + "Row");
        row->setFixedHeight(rowHeight);
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(commentGap);
        caption = text(qPrintable(QString(name) + "Label"), bold);
        caption->setFixedWidth(captionWidth);
        rowLayout->addWidget(caption);
        rowLayout->addWidget(value, 1, Qt::AlignVCenter);
        layout->addWidget(row);
        return row;
    };
    const auto sectionLayout = [](QFrame *frame) {
        auto *layout = new QVBoxLayout(frame);
        layout->setContentsMargins(sectionSide, sectionPad, sectionSide, sectionPad);
        layout->setSpacing(rowGap);
        return layout;
    };

    factsBox_ = section("factsBox");
    auto *facts = sectionLayout(factsBox_);
    auto *evaluation = new QWidget;
    auto *evaluationLayout = new QHBoxLayout(evaluation);
    evaluationLayout->setContentsMargins(0, 0, 0, 0);
    evaluationLayout->setSpacing(3);
    evaluationBefore_ = text("evaluationBefore", font());
    evaluationArrow_ = text("evaluationArrow", font());
    evaluationArrow_->setText(QStringLiteral("\u2192"));
    evaluationAfter_ = text("evaluationAfter", font());
    evaluationLayout->addWidget(evaluationBefore_);
    evaluationLayout->addWidget(evaluationArrow_);
    evaluationLayout->addWidget(evaluationAfter_);
    evaluationLayout->addStretch(1);
    addRow(facts, "evaluation", evaluationLabel_, evaluation);
    maiaText_ = new ElidedLabel;
    maiaText_->setObjectName("maia");
    maiaRow_ = addRow(facts, "maia", maiaLabel_, maiaText_);
    auto *practical = new QWidget;
    auto *practicalLayout = new QHBoxLayout(practical);
    practicalLayout->setContentsMargins(0, 0, 0, 0);
    practicalLayout->setSpacing(3);
    practical_ = text("practical", font());
    practicalArrow_ = text("practicalArrow", font());
    practicalArrow_->setText(QStringLiteral("\u2192"));
    practicalAfter_ = text("practicalAfter", font());
    practicalLayout->addWidget(practical_);
    practicalLayout->addWidget(practicalArrow_);
    practicalLayout->addWidget(practicalAfter_);
    practicalLayout->addStretch(1);
    practicalRow_ = addRow(facts, "practical", practicalLabel_, practical);
    timeText_ = new ElidedLabel;
    timeText_->setObjectName("time");
    timeRow_ = addRow(facts, "time", timeLabel_, timeText_);
    courseText_ = new ElidedLabel;
    courseText_->setObjectName("openingCourse");
    courseRow_ = addRow(facts, "openingCourse", courseLabel_, courseText_);
    for (QLabel *value : {maiaText_, timeText_, courseText_})
        value->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    // why, after a mark, on two lines
    whyBox_ = section("whyBox");
    auto *whyLayout = new QHBoxLayout(whyBox_);
    whyLayout->setContentsMargins(sectionSide, sectionPad, sectionSide, sectionPad);
    whyLayout->setSpacing(commentGap);
    whyIcon_ = new QLabel;
    whyIcon_->setObjectName("whyIcon");
    whyIcon_->setFixedSize(fontMetrics().height(), fontMetrics().height());
    why_ = text("why", font());
    why_->setTextFormat(Qt::RichText);
    why_->setWordWrap(true);
    why_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    why_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    whyLayout->addWidget(whyIcon_, 0, Qt::AlignTop);
    whyLayout->addWidget(why_, 1);

    bestBox_ = section("bestBox");
    auto *lines = sectionLayout(bestBox_);
    bestLine_ = new MoveLine;
    bestLine_->setObjectName("bestLine");
    replyLine_ = new MoveLine;
    replyLine_->setObjectName("replyLine");
    // in the review the reply after its score
    replyScore_ = text("replyScore", font());
    auto *reply = new QWidget;
    auto *replyLayout = new QHBoxLayout(reply);
    replyLayout->setContentsMargins(0, 0, 0, 0);
    replyLayout->setSpacing(commentGap);
    replyLayout->addWidget(replyScore_);
    replyLayout->addWidget(replyLine_, 1);
    addRow(lines, "best", bestLabel_, bestLine_);
    replyRow_ = addRow(lines, "reply", replyLabel_, reply);

    // the phases: a row of headings, then a row a phase
    phasesBox_ = section("phasesBox");
    auto *phases = new QGridLayout(phasesBox_);
    phases->setContentsMargins(sectionSide, sectionPad, sectionSide, sectionPad);
    phases->setVerticalSpacing(rowGap);
    phases->setHorizontalSpacing(2 * commentGap);
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) {
            phaseCells_[r][c] = text("", r > 0 && c == 0 ? bold : font());
            if (c == 1)
                phaseCells_[r][c]->setTextFormat(Qt::RichText);
            phases->addWidget(phaseCells_[r][c], r, c, c >= 2 ? Qt::AlignRight : Qt::AlignLeft);
        }
    phaseCells_[0][1]->setText(tr("From"));
    phaseCells_[0][2]->setText(tr("White"));
    phaseCells_[0][3]->setText(tr("Black"));
    // the summary's rows under the phases, across the table: a caption, then the tags
    const int tagHeight = fontMetrics().height() + 4;
    for (int r = 0; r < 2; ++r) {
        summaryRows_[size_t(r)] = new QWidget;
        auto *row = new QHBoxLayout(summaryRows_[size_t(r)]);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(rowGap);
        summaryCaptions_[size_t(r)] = text(r == 0 ? "goodCaption" : "workCaption", bold);
        summaryCaptions_[size_t(r)]->setText(r == 0 ? tr("Went well") : tr("To work on"));
        summaryCaptions_[size_t(r)]->setFixedHeight(tagHeight);
        row->addWidget(summaryCaptions_[size_t(r)]);
        summaryNone_[size_t(r)] = text(r == 0 ? "goodNone" : "workNone", font());
        summaryNone_[size_t(r)]->setText(QStringLiteral("\u2013"));
        summaryNone_[size_t(r)]->setFixedHeight(tagHeight);
        row->addWidget(summaryNone_[size_t(r)]);
        for (size_t k = 0; k < summaryLimit; ++k) {
            QWidget *tag;
            if (r == 0) {
                goodTags_[k] = text(qPrintable(QStringLiteral("goodTag%1").arg(k)), font());
                tag = goodTags_[k];
            } else {
                workTags_[k] = new QPushButton;
                workTags_[k]->setObjectName(QStringLiteral("workTag%1").arg(k));
                workTags_[k]->setCursor(Qt::PointingHandCursor);
                connect(workTags_[k], &QPushButton::clicked, this, [this, k] {
                    if (k < shownWork_.size())
                        practise(shownWork_[k]);
                });
                tag = workTags_[k];
            }
            tag->setFixedHeight(tagHeight);
            row->addWidget(tag);
        }
        summaryMore_[size_t(r)] = text(r == 0 ? "goodMore" : "workMore", font());
        summaryMore_[size_t(r)]->setFixedHeight(tagHeight);
        row->addWidget(summaryMore_[size_t(r)]);
        row->addStretch(1);
        phases->addWidget(summaryRows_[size_t(r)], 4 + r, 0, 1, 4);
    }
    phases->setColumnStretch(1, 1);
    phases->setAlignment(Qt::AlignVCenter);

    // in a review with Maia-3, tabs for the move's page and the moves by rating: the chart, and the note under it
    commentTabs_ = new CompactTabs;
    commentTabs_->setObjectName("commentTabs");
    commentTabs_->setDocumentMode(true);
    commentTabs_->setExpanding(false);
    commentTabs_->setDrawBase(false);
    commentTabs_->addTab(tr("Move"));
    commentTabs_->addTab(tr("By rating"));
    commentTabs_->setTabToolTip(1, tr("How often players of each rating play the likely moves here, by Maia-3"));
    commentTabs_->hide();
    connect(commentTabs_, &QTabBar::currentChanged, this, [this](int index) {
        byRatingChosen_ = index == 1;
        refresh();
    });
    ratingBox_ = section("ratingBox");
    auto *ratingLayout = new QVBoxLayout(ratingBox_);
    ratingLayout->setContentsMargins(sectionSide, sectionPad, sectionSide, sectionPad);
    ratingGraph_ = new RatingGraph;
    ratingGraph_->setObjectName("ratingGraph");
    ratingLayout->addWidget(ratingGraph_);
    noteBox_ = section("noteBox");
    auto *noteLayout = new QHBoxLayout(noteBox_);
    noteLayout->setContentsMargins(sectionSide, sectionPad, sectionSide, sectionPad);
    note_ = text("note", font());
    note_->setTextFormat(Qt::RichText);
    note_->setWordWrap(true);
    note_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    note_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    noteLayout->addWidget(note_);
    byRatingPage_ = new QWidget;
    byRatingPage_->setObjectName("byRatingPage");
    auto *byRatingLayout = new QVBoxLayout(byRatingPage_);
    byRatingLayout->setContentsMargins(0, 0, 0, 0);
    byRatingLayout->setSpacing(sectionGap);
    byRatingLayout->addWidget(ratingBox_, 1);
    byRatingLayout->addWidget(noteBox_);
    byRatingPage_->hide();
    // "Loading…" in the sections' place
    loadingBox_ = section("loadingBox");
    auto *loadingLayout = new QVBoxLayout(loadingBox_);
    loading_ = text("loading", font());
    loading_->setTextFormat(Qt::RichText);
    loading_->setAlignment(Qt::AlignCenter);
    loadingLayout->addWidget(loading_);
    loadingBox_->hide();

    auto *commentLayout = new QVBoxLayout(commentBox_);
    commentLayout->setContentsMargins(commentPad, commentPad, commentPad, commentPad);
    commentLayout->setSpacing(sectionGap);
    commentLayout->addLayout(commentHead);
    // the tabs on the sections under them
    auto *tabbed = new QVBoxLayout;
    tabbed->setSpacing(0);
    tabbed->addWidget(commentTabs_);
    auto *sections = new QVBoxLayout;
    sections->setSpacing(sectionGap);
    for (QWidget *part : std::initializer_list<QWidget *>{factsBox_, whyBox_, phasesBox_, bestBox_, byRatingPage_, loadingBox_})
        sections->addWidget(part);
    tabbed->addLayout(sections);
    commentLayout->addLayout(tabbed);
    commentLayout->addStretch(1);
    commentRowHeight_ = rowHeight;
    commentHeadHeight_ = std::max(badgeSize_, boldMetrics.height());
    phasesBox_->hide();
    sizeComment(4, false);

    reviewBox_ = new QWidget;
    reviewBox_->setObjectName("reviewBox");
    auto *reviewLayout = new QVBoxLayout(reviewBox_);
    reviewLayout->setContentsMargins(0, 0, 0, 0);
    reviewLayout->addWidget(graphs_);
    // the estimated ratings right under the accuracy table
    auto *table = new QVBoxLayout;
    table->setSpacing(0);
    table->addLayout(summary);
    table->addWidget(rating_);
    reviewLayout->addLayout(table);

    color_ = new QComboBox;
    color_->setObjectName("color");
    color_->addItem(tr("White"), "white");
    color_->addItem(tr("Black"), "black");
    color_->addItem(tr("Random"), "random");

    time_ = new QComboBox;
    time_->setObjectName("time");
    for (const auto &t : timeControls)
        time_->addItem(tr(t.name), t.base > 0 ? QStringLiteral("%1+%2").arg(t.base).arg(t.increment) : QString());
    time_->setToolTip(tr("Each side's time, plus the seconds added after each move"));

    start_ = new QPushButton(tr("New game"));
    start_->setObjectName("start");
    start_->setEnabled(maiaInstalled_);

    // the puzzles: new or missed ones or the user's mistakes, the difficulties, themes, lengths and phases to pick new
    // ones by, what the puzzle was once it is over, and buttons for the solution and the next puzzle
    newPuzzles_ = new QRadioButton(tr("New"));
    newPuzzles_->setObjectName("newPuzzles");
    newPuzzles_->setToolTip(tr("Puzzles you have not played"));
    newPuzzles_->setChecked(true);
    missedPuzzles_ = new QRadioButton;
    missedPuzzles_->setObjectName("missedPuzzles");
    missedPuzzles_->setToolTip(tr("Puzzles you missed, once they are due"));
    myMistakes_ = new QRadioButton;
    myMistakes_->setObjectName("myMistakes");
    myMistakes_->setToolTip(tr("Positions from your reviewed games where you made a mistake, once they are due"));
    for (QRadioButton *kind : {newPuzzles_, missedPuzzles_, myMistakes_})
        connect(kind, &QRadioButton::toggled, this, [this](bool checked) {
            if (checked)
                nextPuzzle();
        });
    puzzleDifficulty_ = new CheckList(QString(), tr("%1 difficulties"));
    puzzleDifficulty_->setObjectName("puzzleDifficulty");
    puzzleTheme_ = new CheckList(tr("All themes"), tr("%1 themes"));
    puzzleTheme_->setObjectName("puzzleTheme");
    puzzleLength_ = new CheckList(tr("Any length"), tr("%1 lengths"));
    puzzleLength_->setObjectName("puzzleLength");
    puzzlePhase_ = new CheckList(tr("Any phase"), tr("%1 phases"));
    puzzlePhase_->setObjectName("puzzlePhase");
    for (QComboBox *list : std::initializer_list<QComboBox *>{puzzleDifficulty_, puzzleTheme_, puzzleLength_, puzzlePhase_}) {
        list->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        list->setMinimumContentsLength(8);
    }
    // the puzzle's facts in a section as high as its rating, ID and two lines of themes, so that most puzzles' facts
    // take the place of the line shown before the end
    puzzleInfo_ = new QLabel;
    puzzleInfo_->setObjectName("puzzleInfo");
    puzzleInfo_->setTextFormat(Qt::RichText);
    puzzleInfo_->setWordWrap(true);
    puzzleInfo_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    QSizePolicy infoPolicy = puzzleInfo_->sizePolicy();
    infoPolicy.setHorizontalPolicy(QSizePolicy::Ignored);
    puzzleInfo_->setSizePolicy(infoPolicy);
    puzzleInfo_->setMinimumHeight(puzzleInfoLines * puzzleInfo_->fontMetrics().lineSpacing());
    puzzleFacts_ = new QFrame;
    puzzleFacts_->setObjectName("puzzleFacts");
    auto *factsLayout = new QVBoxLayout(puzzleFacts_);
    factsLayout->setContentsMargins(sectionSide, sectionPad, sectionSide, sectionPad);
    factsLayout->addWidget(puzzleInfo_);
    hint_ = new QPushButton(tr("Hint"));
    hint_->setObjectName("hint");
    hint_->setToolTip(tr("Show the piece to move, then the move. The puzzle counts as missed."));
    solution_ = new QPushButton(tr("Solution"));
    solution_->setObjectName("solution");
    solution_->setToolTip(tr("The puzzle counts as missed."));
    nextPuzzle_ = new QPushButton(tr("Next puzzle"));
    nextPuzzle_->setObjectName("nextPuzzle");
    setAccent(start_, true);
    setAccent(nextPuzzle_, true);

    // the opening courses: the line on the board, its note in a section six lines high that scrolls a longer note,
    // and its buttons; then the course, its lines with their states, and the ways to play one
    lineNote_ = new QLabel;
    lineNote_->setObjectName("lineNote");
    lineNote_->setTextFormat(Qt::RichText);
    lineNote_->setWordWrap(true);
    lineNote_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    lineNote_->setSizePolicy(infoPolicy);
    lineNoteScroll_ = new QScrollArea;
    lineNoteScroll_->setObjectName("lineNoteScroll");
    lineNoteScroll_->setWidget(lineNote_);
    lineNote_->setAutoFillBackground(false);
    lineNoteScroll_->setWidgetResizable(true);
    lineNoteScroll_->setFrameShape(QFrame::NoFrame);
    lineNoteScroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    lineNoteScroll_->viewport()->setAutoFillBackground(false);
    lineNoteScroll_->setFixedHeight(6 * lineNote_->fontMetrics().lineSpacing());
    lineFacts_ = new QFrame;
    lineFacts_->setObjectName("lineFacts");
    auto *lineFactsLayout = new QVBoxLayout(lineFacts_);
    lineFactsLayout->setContentsMargins(sectionSide, sectionPad, sectionSide, sectionPad);
    lineFactsLayout->addWidget(lineNoteScroll_);
    lineHintButton_ = new QPushButton(tr("Hint"));
    lineHintButton_->setObjectName("lineHint");
    lineHintButton_->setToolTip(tr("Show the piece to move, then the move. The line counts as missed."));
    lineAgain_ = new QPushButton(tr("Again"));
    lineAgain_->setObjectName("lineAgain");
    lineAgain_->setToolTip(tr("Play this line again from the start"));
    linePlayOn_ = new QPushButton(tr("Play on"));
    linePlayOn_->setObjectName("linePlayOn");
    linePlayOn_->setToolTip(tr("Play Maia-3 from this position"));
    nextLine_ = new QPushButton(tr("Next line"));
    nextLine_->setObjectName("nextLine");
    setAccent(nextLine_, true);
    topicChoice_ = new QComboBox;
    topicChoice_->setObjectName("topic");
    topicChoice_->addItem(tr("Openings"));
    topics_ = {new TacticsTopic(view_, this), new CheckmatesTopic(view_, this), new EndgamesTopic(view_, this), new CoordinatesTopic(view_, this)};
    for (StudyTopic *topic : topics_) {
        topicChoice_->addItem(topic->name());
        connect(topic, &StudyTopic::changed, this, [this, topic] {
            if (topic == topic_)
                refresh();
        });
        connect(topic, &StudyTopic::sound, this, [this](Sound sound) { sounds_->play(sound); });
    }
    topicChoice_->setCurrentIndex(std::max(0, topicChoice_->findText(QSettings().value("studyTopic").toString())));
    courseChoice_ = new CountChoice;
    courseChoice_->setObjectName("course");
    courseLines_ = new QTreeWidget;
    courseLines_->setObjectName("courseLines");
    courseLines_->setColumnCount(2);
    courseLines_->setHeaderHidden(true);
    courseLines_->setRootIsDecorated(false);
    courseLines_->setUniformRowHeights(true);
    courseLines_->header()->setStretchLastSection(false);
    courseLines_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    courseLines_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    courseLines_->setToolTip(tr("Double-click a line to learn it"));
    learnLine_ = new QPushButton(tr("Learn"));
    learnLine_->setObjectName("learnLine");
    learnLine_->setToolTip(tr("Play the line with each of your moves shown and explained"));
    practiseLine_ = new QPushButton(tr("Practise"));
    practiseLine_->setObjectName("practiseLine");
    practiseLine_->setToolTip(tr("Play the line from memory"));
    mixCourse_ = new QPushButton(tr("This course"));
    mixCourse_->setObjectName("mixCourse");
    mixCourse_->setToolTip(tr("A line you learned in this course, picked at random, a due one first"));
    mixAll_ = new QPushButton(tr("All courses"));
    mixAll_->setObjectName("mixAll");
    lineTimer_ = new QTimer(this);
    lineTimer_->setSingleShot(true);

    // side panel: the mode bar, status, the review's graph, summary and comment, moves, buttons to step through them
    // and to flip the board, then the mode's boxes: this game's buttons (the review's while reviewing) and a new
    // game's settings, the puzzle and the lists to pick puzzles by, the analysis or the position editor
    auto *browse = new QHBoxLayout;
    browse->addWidget(back_);
    browse->addWidget(forward_);
    browse->addWidget(flip_);
    auto *gameBox = new QGroupBox;
    gameBox_ = gameBox;
    gameBox_->setObjectName("game");
    auto *gameLayout = new QVBoxLayout(gameBox);
    auto *gameButtons = new QHBoxLayout;
    for (QPushButton *button : {nextKey_, retry_, takeBack_, offerDraw_, resign_, playOn_})
        gameButtons->addWidget(button);
    gameLayout->addLayout(gameButtons);
    // in a review Edit position beside Close review
    reviewEdit_ = new QPushButton(tr("Edit position"));
    reviewEdit_->setObjectName("reviewEdit");
    auto *reviewButtons = new QHBoxLayout;
    reviewButtons->addWidget(reviewEdit_);
    reviewButtons->addWidget(review_);
    gameLayout->addLayout(reviewButtons);
    auto *newGameBox = new QGroupBox;
    newGameBox_ = newGameBox;
    newGameBox_->setObjectName("newGame");
    auto *newGameForm = new QFormLayout(newGameBox);
    newGameForm->addRow(tr("Maia rating:"), maiaElo_);
    newGameForm->addRow(tr("Play as:"), color_);
    newGameForm->addRow(tr("Time:"), time_);
    newGameForm->addRow(start_);
    // the puzzle shown, then the lists that pick the next one
    auto *puzzleBox = new QGroupBox(tr("Puzzle"));
    auto *puzzleLayout = new QVBoxLayout(puzzleBox);
    puzzleLayout->addWidget(puzzleFacts_);
    auto *puzzleButtons = new QHBoxLayout;
    puzzleButtons->addWidget(hint_);
    puzzleButtons->addWidget(solution_);
    puzzleLayout->addLayout(puzzleButtons);
    puzzleLayout->addWidget(nextPuzzle_);
    auto *chooseBox = new QGroupBox(tr("Choose puzzles"));
    auto *puzzleForm = new QFormLayout(chooseBox);
    auto *puzzleKinds = new QHBoxLayout;
    puzzleKinds->addWidget(newPuzzles_);
    puzzleKinds->addWidget(missedPuzzles_);
    puzzleKinds->addStretch();
    puzzleForm->addRow(puzzleKinds);
    puzzleForm->addRow(myMistakes_);
    puzzleForm->addRow(tr("Difficulty:"), puzzleDifficulty_);
    puzzleForm->addRow(tr("Theme:"), puzzleTheme_);
    puzzleForm->addRow(tr("Length:"), puzzleLength_);
    puzzleForm->addRow(tr("Phase:"), puzzlePhase_);
    puzzleBox_ = new QWidget;
    puzzleBox_->setObjectName("puzzleBox");
    auto *puzzleBoxes = new QVBoxLayout(puzzleBox_);
    puzzleBoxes->setContentsMargins(0, 0, 0, 0);
    puzzleBoxes->addWidget(puzzleBox);
    puzzleBoxes->addWidget(chooseBox);
    lineBox_ = new QGroupBox(tr("Line"));
    lineBox_->setObjectName("lineBox");
    auto *lineLayout = new QVBoxLayout(lineBox_);
    lineLayout->addWidget(lineFacts_);
    auto *lineButtons = new QHBoxLayout;
    lineButtons->addWidget(lineHintButton_);
    lineButtons->addWidget(lineAgain_);
    lineButtons->addWidget(linePlayOn_);
    lineLayout->addLayout(lineButtons);
    lineLayout->addWidget(nextLine_);
    // the Study mode: the box to choose in, with the topic, and the openings' course, line and ways to play it, or
    // another topic's choices in the same room, the labels of the topic and the course as wide as each other; over it
    // the line's box or another topic's
    chooseBox_ = new QGroupBox;
    chooseBox_->setObjectName("courseBox");
    auto *chooseLayout = new QVBoxLayout(chooseBox_);
    auto *topicLabel = new QLabel(tr("Topic:"));
    auto *courseLabel = new QLabel(tr("Course:"));
    std::vector<QLabel *> rowLabels{topicLabel, courseLabel};
    for (StudyTopic *topic : topics_)
        for (QLabel *label : topic->chooser()->findChildren<QLabel *>())
            if (label->property("rowLabel").toBool())
                rowLabels.push_back(label);
    int labelWidth = 0;
    for (QLabel *label : rowLabels)
        labelWidth = std::max(labelWidth, label->sizeHint().width());
    auto *topicRow = new QHBoxLayout;
    topicRow->addWidget(topicLabel);
    topicRow->addWidget(topicChoice_, 1);
    chooseLayout->addLayout(topicRow);
    openingsChooser_ = new QWidget;
    auto *courseLayout = new QVBoxLayout(openingsChooser_);
    courseLayout->setContentsMargins(0, 0, 0, 0);
    auto *courseRow = new QHBoxLayout;
    courseRow->addWidget(courseLabel);
    courseRow->addWidget(courseChoice_, 1);
    courseLayout->addLayout(courseRow);
    for (QLabel *label : rowLabels)
        label->setFixedWidth(labelWidth);
    courseLayout->addWidget(courseLines_);
    auto *studyButtons = new QHBoxLayout;
    studyButtons->addWidget(learnLine_);
    studyButtons->addWidget(practiseLine_);
    courseLayout->addLayout(studyButtons);
    auto *mixButtons = new QHBoxLayout;
    mixButtons->addWidget(new QLabel(tr("Mixed practice:")));
    mixButtons->addWidget(mixCourse_);
    mixButtons->addWidget(mixAll_);
    courseLayout->addLayout(mixButtons);
    choosers_ = new QStackedWidget;
    choosers_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    choosers_->addWidget(openingsChooser_);
    chooseLayout->addWidget(choosers_);
    studyBox_ = new QWidget;
    studyBox_->setObjectName("studyBox");
    auto *studyBoxes = new QVBoxLayout(studyBox_);
    studyBoxes->setContentsMargins(0, 0, 0, 0);
    studyBoxes->addWidget(lineBox_);
    for (StudyTopic *topic : topics_) {
        studyBoxes->addWidget(topic->exerciseBox());
        choosers_->addWidget(topic->chooser());
        topic->exerciseBox()->hide();
        for (QPushButton *button : topic->exerciseBox()->findChildren<QPushButton *>())
            if (button->property("accent").toBool())
                setAccent(button, true);
    }
    studyBoxes->addWidget(chooseBox_);

    // the analysis board: Stockfish's depth and best lines, each a line high also while empty and cut to the box's
    // width by refreshAnalysis, so a long one does not widen the panel
    auto *analysisBox = new QGroupBox(tr("Analysis"));
    analysisBox_ = analysisBox;
    analysisBox_->setObjectName("analysisBox");
    auto *analysisLayout = new QVBoxLayout(analysisBox);
    analysisInfo_ = new QLabel;
    analysisInfo_->setObjectName("analysisInfo");
    analysisInfo_->setTextFormat(Qt::RichText);
    analysisInfo_->setWordWrap(true);
    analysisLayout->addWidget(analysisInfo_);
    // the lines in a section, each a chip's height: the chips in a column, the moves after them
    analysisLinesBox_ = new QFrame;
    analysisLinesBox_->setObjectName("analysisLines");
    auto *analysisLines = new QGridLayout(analysisLinesBox_);
    analysisLines->setContentsMargins(sectionSide, sectionPad, sectionSide, sectionPad);
    analysisLines->setHorizontalSpacing(commentGap);
    analysisLines->setVerticalSpacing(rowGap);
    analysisLines->setColumnStretch(1, 1);
    for (int k = 0; k < 3; ++k) {
        auto *score = new QLabel;
        score->setObjectName(QStringLiteral("analysisScore%1").arg(k));
        score->setTextFormat(Qt::PlainText);
        analysisScoreLabels_[size_t(k)] = score;
        analysisLines->addWidget(score, k, 0, Qt::AlignLeft | Qt::AlignVCenter);
        auto *line = new QLabel;
        line->setObjectName(QStringLiteral("analysisLine%1").arg(k));
        line->setTextFormat(Qt::RichText);
        line->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        line->setMinimumHeight(line->fontMetrics().height());
        analysisLineLabels_[size_t(k)] = line;
        analysisLines->addWidget(line, k, 1);
        analysisLines->setRowMinimumHeight(k, std::max(fontMetrics().height() + 2, fontMetrics().lineSpacing()));
    }
    analysisLayout->addWidget(analysisLinesBox_);
    // the threat's line beside its box, while it is ticked
    showThreat_ = new QCheckBox(tr("Show threat"));
    showThreat_->setObjectName("showThreat");
    showThreat_->setToolTip(tr("What the side that just moved threatens, as a red arrow"));
    showThreat_->setEnabled(stockfishInstalled_);
    analysisThreatLine_ = new QLabel;
    analysisThreatLine_->setObjectName("analysisThreat");
    analysisThreatLine_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    auto *threatRow = new QHBoxLayout;
    threatRow->addWidget(showThreat_);
    threatRow->addWidget(analysisThreatLine_, 1);
    analysisLayout->addLayout(threatRow);
    connect(showThreat_, &QCheckBox::toggled, this, &MainWindow::refresh);
    // Review game for an opened game, over Edit position and Play on
    analysisReview_ = new QPushButton(tr("Review game"));
    analysisReview_->setObjectName("analysisReview");
    analysisLayout->addWidget(analysisReview_);
    editPosition_ = new QPushButton(tr("Edit position"));
    editPosition_->setObjectName("editPosition");
    auto *analysisButtons = new QHBoxLayout;
    analysisButtons->addWidget(editPosition_);
    analysisButtons->addWidget(analysisPlayOn_);
    analysisLayout->addLayout(analysisButtons);
    // a game or position to analyse: pasted into the field and loaded with Enter or Load, or opened from a file
    analysisInput_ = new QLineEdit;
    analysisInput_->setObjectName("analysisInput");
    analysisInput_->setPlaceholderText(tr("Paste a game (PGN) or position (FEN)"));
    analysisInput_->setClearButtonEnabled(true);
    auto *analysisLoad = new QPushButton(tr("Load"));
    analysisLoad->setObjectName("analysisLoad");
    analysisLoad->setToolTip(tr("Analyse the game or position in the field"));
    analysisLoad->setEnabled(false);
    auto *analysisOpen = new QPushButton(tr("Open…"));
    analysisOpen->setObjectName("analysisOpen");
    analysisOpen->setToolTip(tr("Analyse a game from a PGN file"));
    connect(analysisInput_, &QLineEdit::textChanged, analysisLoad, [analysisLoad](const QString &text) { analysisLoad->setEnabled(!text.trimmed().isEmpty()); });
    connect(analysisInput_, &QLineEdit::returnPressed, this, &MainWindow::loadInput);
    connect(analysisLoad, &QPushButton::clicked, this, &MainWindow::loadInput);
    connect(analysisOpen, &QPushButton::clicked, this, &MainWindow::openClicked);
    analysisLayout->addWidget(analysisInput_);
    auto *loadButtons = new QHBoxLayout;
    loadButtons->addWidget(analysisLoad);
    loadButtons->addWidget(analysisOpen);
    analysisLayout->addLayout(loadButtons);

    // the position editor: the piece to place, the side to move, castling, and the usual position or an empty board
    auto *editorBox = new QGroupBox(tr("Edit position"));
    editorBox_ = editorBox;
    editorBox_->setObjectName("editorBox");
    auto *editorLayout = new QVBoxLayout(editorBox);
    auto *palette = new QGridLayout;
    palette->setSpacing(2);
    editPieces_ = new QButtonGroup(this);
    const char *const pieceNames[] = {"", QT_TR_NOOP("pawn"), QT_TR_NOOP("knight"), QT_TR_NOOP("bishop"), QT_TR_NOOP("rook"), QT_TR_NOOP("queen"), QT_TR_NOOP("king")};
    for (Color side : {White, Black})
        for (int type = King; type >= Pawn; --type) {
            const int piece = makePiece(side, PieceType(type));
            const QChar letter = QStringLiteral("PNBRQK")[type - 1];
            auto *button = new QPushButton;
            button->setObjectName(QStringLiteral("edit") + (side == White ? letter : letter.toLower()));
            button->setCheckable(true);
            button->setFixedSize(34, 34);
            button->setIconSize(QSize(28, 28));
            button->setToolTip((side == White ? tr("White %1") : tr("Black %1")).arg(tr(pieceNames[type])));
            editPieces_->addButton(button, piece);
            palette->addWidget(button, side == White ? 0 : 1, King - type);
        }
    paletteIcons();
    editPieces_->button(makePiece(White, Pawn))->setChecked(true);
    editorLayout->addLayout(palette);
    editSide_ = new QComboBox;
    editSide_->setObjectName("editSide");
    editSide_->addItem(tr("White"));
    editSide_->addItem(tr("Black"));
    auto *editForm = new QFormLayout;
    editForm->addRow(tr("To move:"), editSide_);
    editorLayout->addLayout(editForm);
    auto *castling = new QGridLayout;
    const char *const castleNames[] = {"castleK", "castleQ", "castlek", "castleq"};
    const QString castleTexts[] = {tr("White O-O"), tr("White O-O-O"), tr("Black O-O"), tr("Black O-O-O")};
    for (size_t k = 0; k < castle_.size(); ++k) {
        castle_[k] = new QCheckBox(castleTexts[k]);
        castle_[k]->setObjectName(castleNames[k]);
        castle_[k]->setToolTip(tr("Only with the king and rook on their first squares"));
        castling->addWidget(castle_[k], int(k / 2), int(k % 2));
    }
    editorLayout->addLayout(castling);
    auto *editStart = new QPushButton(tr("Start position"));
    editStart->setObjectName("editStart");
    auto *editEmpty = new QPushButton(tr("Empty board"));
    editEmpty->setObjectName("editEmpty");
    auto *editDone = new QPushButton(tr("Done"));
    editDone->setObjectName("editDone");
    editDone->setToolTip(tr("Analyse this position"));
    auto *editCancel = new QPushButton(tr("Cancel"));
    editCancel->setObjectName("editCancel");
    editCancel->setToolTip(tr("Back to the analysis as it was"));
    auto *editButtons = new QGridLayout;
    editButtons->addWidget(editStart, 0, 0);
    editButtons->addWidget(editEmpty, 0, 1);
    editButtons->addWidget(editDone, 1, 0);
    editButtons->addWidget(editCancel, 1, 1);
    editorLayout->addLayout(editButtons);
    connect(editStart, &QPushButton::clicked, this, [this] {
        setEditPosition(Board());
        refresh();
    });
    connect(editEmpty, &QPushButton::clicked, this, [this] {
        editSquares_.fill(0);
        editError_.clear();
        refreshEditor();
        refresh();
    });
    connect(editDone, &QPushButton::clicked, this, &MainWindow::editDone);
    connect(editCancel, &QPushButton::clicked, this, [this] {
        editing_ = false;
        view_->setEditing(false);
        view_->setPosition(shownBoard(), false);
        refresh();
    });

    auto *panel = new QWidget;
    panel->setObjectName("panel");
    panel->setMinimumWidth(320);
    panel->setMaximumWidth(340);
    auto *side = new QVBoxLayout(panel);
    side->setContentsMargins(0, 0, 0, 0);
    side->addLayout(modeBar);
    side->addSpacing(4);
    side->addWidget(statusCard_);
    // in a review, the graphs' tabs at the end of the opening's line, over the graph
    auto *openingRow = new QHBoxLayout;
    openingRow->addWidget(opening_, 1);
    openingRow->addWidget(graphTabs_, 0, Qt::AlignBottom);
    side->addLayout(openingRow);
    side->addWidget(reviewBox_);
    side->addWidget(commentBox_);
    side->addWidget(moves_, 1);
    side->addLayout(browse);
    side->addWidget(gameBox);
    side->addWidget(newGameBox);
    side->addWidget(puzzleBox_);
    // a study topic's sheet, which may take the room over the topic's boxes
    for (StudyTopic *topic : topics_)
        if (topic->sheet())
            side->addWidget(topic->sheet(), 1);
    // the room of the moves where a study topic has none, over the topic's boxes
    side->addStretch();
    side->addWidget(studyBox_);
    side->addWidget(analysisBox);
    side->addWidget(editorBox);

    // the menus: the game and the files, the settings, and the help pages
    auto *menuBar = new QMenuBar;
    QMenu *gameMenu = menuBar->addMenu(tr("&Game"));
    gameMenu->addAction(newGame_);
    gameMenu->addSeparator();
    gameMenu->addActions({open_, paste_, save_});
    gameMenu->addSeparator();
    gameMenu->addAction(insightsAction_);
    gameMenu->addSeparator();
    QAction *quit = gameMenu->addAction(tr("Quit"), this, &QWidget::close);
    quit->setObjectName("quit");
    quit->setShortcut(QKeySequence::Quit);
    QMenu *settingsMenu = menuBar->addMenu(tr("&Settings"));
    settingsMenu->setToolTipsVisible(true);
    settingsMenu->addActions({boardLook_, sound_});
    soundSetMenu_ = settingsMenu->addMenu(tr("Sound set"));
    soundSetMenu_->setObjectName("soundSetMenu");
    soundSetMenu_->setToolTipsVisible(true);
    soundSetMenu_->menuAction()->setToolTip(tr("The built-in sounds or imported ones"));
    settingsMenu->addActions({pieceIcons_, activityTitle_});
    QMenu *animationMenu = settingsMenu->addMenu(tr("Animation"));
    animationMenu->addActions(animation_->actions());
    animationMenu->menuAction()->setToolTip(tr("How fast pieces slide"));
    QMenu *delayMenu = settingsMenu->addMenu(tr("Reply delay"));
    delayMenu->addActions(delay_->actions());
    delayMenu->menuAction()->setToolTip(tr("The shortest wait for Maia-3's reply"));
    settingsMenu->addSeparator();
    settingsMenu->addActions({humanTime_, drawsResign_});
    QMenu *liveMenu = settingsMenu->addMenu(tr("While playing"));
    liveMenu->setToolTipsVisible(true);
    liveMenu->addActions({liveBar_, liveFeedback_, liveBest_, liveThreat_});
    liveMenu->menuAction()->setToolTip(tr("Games with any of these on do not change Your level"));
    QMenu *viewMenu = settingsMenu->addMenu(tr("Analysis and review"));
    viewMenu->setToolTipsVisible(true);
    viewMenu->addActions({viewBar_, viewBest_, viewThreat_, viewNoteArrows_, viewLines_});
    viewMenu->addSeparator();
    viewMenu->addAction(courseCheck_);
    viewMenu->menuAction()->setToolTip(tr("What the analysis board, opened games and reviews show"));
    settingsMenu->addSeparator();
    settingsMenu->addActions({keepGames_, askToSave_, askToClose_});
    QAction *resetProgress = settingsMenu->addAction(tr("Reset progress…"), this, &MainWindow::resetProgress);
    resetProgress->setObjectName("resetProgress");
    resetProgress->setToolTip(tr("Delete the puzzle rating, what was learned in Study, or Your level"));
    QMenu *helpMenu = menuBar->addMenu(tr("&Help"));
    for (const HelpPage &p : helpPages()) {
        const QString file = p.file;
        helpMenu->addAction(QCoreApplication::translate("Help", p.title), this, [this, file] {
            auto *window = findChild<HelpWindow *>();
            if (!window)
                window = new HelpWindow(this);
            window->showPage(file);
            window->show();
            window->raise();
            window->activateWindow();
        });
    }
    helpMenu->addSeparator();
    helpMenu->addAction(tr("About Chess"), this, &MainWindow::about);

    auto *layout = new QHBoxLayout(this);
    layout->setMenuBar(menuBar);
    layout->addWidget(view_, 1);
    layout->addWidget(panel);
    resize(1100, 880);

    sounds_ = new Sounds(this);
    botDelay_ = new QTimer(this);
    botDelay_->setSingleShot(true);
    botDelay_->setTimerType(Qt::PreciseTimer);
    premoveDelay_ = new QTimer(this);
    premoveDelay_->setSingleShot(true);
    puzzleTimer_ = new QTimer(this);
    puzzleTimer_->setSingleShot(true);
    wrongTimer_ = new QTimer(this);
    wrongTimer_->setSingleShot(true);
    clockTimer_ = new QTimer(this);
    clockTimer_->setSingleShot(true);
    clockTimer_->setTimerType(Qt::PreciseTimer);
    maia_ = new Maia(this);
    stockfish_ = new Stockfish(Stockfish::defaultCount(), this);
    explainer_ = new MoveExplainer(this);
    judge_ = new Stockfish(1, this);
    connect(judge_, &Stockfish::evaluated, this, [this](int id, const std::vector<Stockfish::Line> &lines) {
        if (id == judgeId_ && judging_ != Judging::None)
            judged(lines.empty() ? std::nullopt : std::optional(lines.front().score));
    });
    connect(judge_, &Stockfish::failed, this, [this] {
        if (judging_ != Judging::None)
            judged(std::nullopt);
    });
    maiaReview_ = new MaiaReview(this);

    connect(view_, &BoardView::moveChosen, this, &MainWindow::moveChosen);
    connect(view_, &BoardView::premoveChosen, this, [this](int from, int to) {
        if (waiting_ && !closeAnalysis(Closing::NewGame)) {
            refresh();
            return;
        }
        for (Move m : board_.premoves(user_, premoves_))
            if (m.from == from && m.to == to) {
                premoves_.push_back(m);
                break;
            }
        sounds_->play(Sound::Premove);
        // a premove starts the waiting game, the opponent moving first
        if (waiting_) {
            beginGame();
            startBotIfItsTurn();
        }
        refresh();
    });
    connect(view_, &BoardView::premovesCancelled, this, [this] {
        premoveDelay_->stop();
        premoves_.clear();
        refresh();
    });
    connect(premoveDelay_, &QTimer::timeout, this, &MainWindow::playPremove);
    connect(botDelay_, &QTimer::timeout, this, [this] { play(botMove_); });
    connect(clockTimer_, &QTimer::timeout, this, &MainWindow::tickClock);
    connect(maia_, &Maia::loaded, this, &MainWindow::refresh);
    connect(maia_, &Maia::moveFound, this, [this](const QString &uci) {
        for (Move m : board_.legalMoves())
            if (QString::fromStdString(uciName(m)) == uci) {
                botMoved(m);
                return;
            }
        maiaError_ = tr("Maia-3 sent an illegal move: %1").arg(uci);
        refresh();
    });
    connect(maia_, &Maia::failed, this, [this](const QString &message) {
        maiaError_ = message;
        refresh();
    });
    connect(maiaElo_, &QComboBox::currentIndexChanged, this, [this] { maia_->setElo(maiaElo()); });
    connect(view_, &BoardView::illegalDrop, this, [this] { sounds_->play(Sound::Illegal); });
    connect(animation_, &QActionGroup::triggered, this, [this](QAction *choice) { view_->setAnimationMs(choice->data().toInt()); });
    connect(sound_, &QAction::toggled, this, [this](bool on) { sounds_->setEnabled(on); });
    connect(soundSet_, &QActionGroup::triggered, this, [this](QAction *choice) {
        const QString set = choice->data().toString();
        sounds_->setSoundSet(set);
        QSettings().setValue("soundSet", set);
    });
    connect(activityTitle_, &QAction::toggled, this, &MainWindow::refresh);
    connect(pieceIcons_, &QAction::toggled, this, [this, moveDelegate](bool on) {
        moveDelegate->pieceIcons = on;
        moves_->viewport()->update();
        bestLine_->setPieceIcons(on);
        replyLine_->setPieceIcons(on);
        ratingGraph_->setPieceIcons(on);
        refresh();
    });
    connect(boardLook_, &QAction::triggered, this, [this] {
        auto *dialog = findChild<BoardLookDialog *>();
        if (!dialog) {
            dialog = new BoardLookDialog(this);
            connect(dialog, &BoardLookDialog::changed, this, &MainWindow::boardLookChanged);
        }
        dialog->show();
        dialog->raise();
        dialog->activateWindow();
    });
    connect(takeBack_, &QPushButton::clicked, this, &MainWindow::takeBack);
    connect(resign_, &QPushButton::clicked, this, &MainWindow::resign);
    connect(offerDraw_, &QPushButton::clicked, this, &MainWindow::offerDrawClicked);
    for (QPushButton *button : {playOn_, analysisPlayOn_})
        connect(button, &QPushButton::clicked, this, &MainWindow::playOn);
    connect(flip_, &QPushButton::clicked, this, [this] {
        view_->setFlipped(!view_->flipped());
        if (replay_ && opened_)
            opened_->flipped = view_->flipped();
        // the summary is the bottom side's
        if (reviewing_ && (replay_ || analysis_))
            refresh();
    });
    connect(start_, &QPushButton::clicked, this, [this] { startClicked(); });
    connect(newGame_, &QAction::triggered, this, [this] { startClicked(); });
    for (QComboBox *list : {color_, time_})
        connect(list, &QComboBox::currentIndexChanged, this, [this] {
            if (waiting_ && !gameOver())
                setUpGame(true);
        });
    connect(back_, &QToolButton::clicked, this, [this] {
        if (branchShown_ > 0)
            showBranch(branchShown_ - 1);
        else
            showPly(shownPly() - 1);
    });
    connect(forward_, &QToolButton::clicked, this, [this] {
        if (branchShown_ > 0)
            showBranch(branchShown_ + 1);
        else
            showPly(shownPly() + 1);
    });
    for (auto [key, button] : {std::pair{Qt::Key_Left, back_}, std::pair{Qt::Key_Right, forward_}})
        connect(new QShortcut(QKeySequence(key), this), &QShortcut::activated, button, &QToolButton::click);
    connect(moves_, &QTableWidget::cellClicked, this, [this](int row, int column) {
        // the branch's row takes clicks by where they are
        const int branch = branchRow();
        if (row == branch)
            return;
        if (branch >= 0 && row > branch)
            --row;
        const int index = row * 2 + column - (firstSide_ == Black ? 1 : 0);
        if (index >= 0 && index < int(sans_.size()))
            showPly(index + 1);
    });
    moves_->viewport()->installEventFilter(new ReleaseFilter(this, [this](QPoint pos) {
        for (int k = 0; k < int(branch_.size()); ++k)
            if (branchMoveRect(k).contains(pos)) {
                showBranch(k + 1);
                return;
            }
    }));
    // queued, as the header has not set the new widths yet when it says so
    connect(moves_->horizontalHeader(), &QHeaderView::sectionResized, this, &MainWindow::fitBranchRow, Qt::QueuedConnection);
    connect(bestLine_, &MoveLine::moveClicked, this, [this](int index) { lineClicked(false, index); });
    connect(replyLine_, &MoveLine::moveClicked, this, [this](int index) { lineClicked(true, index); });
    connect(bestLine_, &MoveLine::moveHovered, this, [this](int index) { lineHovered(false, index); });
    connect(replyLine_, &MoveLine::moveHovered, this, [this](int index) { lineHovered(true, index); });
    connect(save_, &QAction::triggered, this, &MainWindow::saveClicked);
    connect(open_, &QAction::triggered, this, &MainWindow::openClicked);
    connect(paste_, &QAction::triggered, this, &MainWindow::pasteClicked);
    connect(review_, &QPushButton::clicked, this, &MainWindow::reviewClicked);
    connect(analysisReview_, &QPushButton::clicked, this, &MainWindow::reviewClicked);
    connect(reviewEdit_, &QPushButton::clicked, this, &MainWindow::editClicked);
    connect(nextKey_, &QPushButton::clicked, this, &MainWindow::nextKeyMove);
    connect(retry_, &QPushButton::clicked, this, &MainWindow::retryClicked);
    connect(playButton_, &QPushButton::clicked, this, [this] {
        if (puzzles_ || studying() || analysis_ || replay_) {
            // an opened game's review and the analysis board kept, the game in Play back
            if (reviewing_)
                leaveReview();
            keepAnalysis();
            if (keptPlay_)
                restorePlay();
            else
                setUpGame(true);
        } else if (reviewing_) {
            leaveReview();
            refresh();
        }
    });
    connect(puzzlesButton_, &QPushButton::clicked, this, &MainWindow::puzzlesClicked);
    connect(studyButton_, &QPushButton::clicked, this, &MainWindow::studyClicked);
    connect(courseChoice_, &QComboBox::currentIndexChanged, this, [this] { showCourse(chosenCourse()); });
    connect(topicChoice_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (studying())
            showTopic(index);
        else
            QSettings().setValue("studyTopic", topicName(index));
    });
    const auto chosenLine = [this] { return courseLines_->indexOfTopLevelItem(courseLines_->currentItem()); };
    connect(learnLine_, &QPushButton::clicked, this, [this, chosenLine] { startLine(chosenCourse(), chosenLine(), Study::Learn); });
    connect(practiseLine_, &QPushButton::clicked, this, [this, chosenLine] { startLine(chosenCourse(), chosenLine(), Study::Practise); });
    connect(courseLines_, &QTreeWidget::itemDoubleClicked, this,
            [this](QTreeWidgetItem *item) { startLine(chosenCourse(), courseLines_->indexOfTopLevelItem(item), Study::Learn); });
    connect(courseLines_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
        if (item)
            previewLine(courseLines_->indexOfTopLevelItem(item));
    });
    connect(courseLines_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item) { previewLine(courseLines_->indexOfTopLevelItem(item)); });
    connect(mixCourse_, &QPushButton::clicked, this, [this] { mixLine(false); });
    connect(mixAll_, &QPushButton::clicked, this, [this] { mixLine(true); });
    connect(lineHintButton_, &QPushButton::clicked, this, &MainWindow::lineHintClicked);
    connect(lineAgain_, &QPushButton::clicked, this, [this] { startLine(lineCourse_, lineIndex_, study_); });
    connect(nextLine_, &QPushButton::clicked, this, &MainWindow::nextLineClicked);
    connect(linePlayOn_, &QPushButton::clicked, this, [this] {
        if (lineDone_ && maiaInstalled_ && closeAnalysis(Closing::NewGame) && leaveGame())
            newGame(user_, Board::startFen, courses()[size_t(lineCourse_)].lines[size_t(lineIndex_)].moves);
    });
    connect(lineTimer_, &QTimer::timeout, this, &MainWindow::lineStep);
    connect(analysisButton_, &QPushButton::clicked, this, &MainWindow::analysisClicked);
    connect(insightsAction_, &QAction::triggered, this, &MainWindow::insightsClicked);
    connect(editPosition_, &QPushButton::clicked, this, &MainWindow::editClicked);
    connect(view_, &BoardView::squareClicked, this, &MainWindow::editSquare);
    connect(hint_, &QPushButton::clicked, this, &MainWindow::hintClicked);
    connect(solution_, &QPushButton::clicked, this, &MainWindow::solutionClicked);
    connect(nextPuzzle_, &QPushButton::clicked, this, &MainWindow::nextPuzzle);
    connect(puzzleTimer_, &QTimer::timeout, this, &MainWindow::puzzleStep);
    connect(wrongTimer_, &QTimer::timeout, this, [this] {
        wrongMove_ = {};
        refresh();
    });
    connect(graph_, &EvalGraph::positionClicked, this, &MainWindow::showPly);
    connect(timeGraph_, &TimeGraph::positionClicked, this, &MainWindow::showPly);
    // a review position's lines, a branch position's or what a branch move threatens, what a move or its best move
    // threatens, its lines for the practical chances, or those of the position after a move tried again
    // why a puzzle's move is good or bad, or the last wrong move
    connect(explainer_, &MoveExplainer::explained, this, [this](int id, const MoveExplainer::Explanation &explanation) {
        if (id < wrongTryIds)
            puzzleNotes_[id] = explanation;
        else if (wrongTry_ && id == wrongTryIds + wrongTries_) {
            wrongTry_->explanation = explanation;
            mistakeJudged();
        }
        refresh();
    });
    connect(stockfish_, &Stockfish::evaluated, this, [this](int id, const std::vector<Stockfish::Line> &lines) {
        if (id >= 0 && (reviewing_ || helping()) && id < int(evals_.size())) {
            if (!reviewing_)
                stockfishError_.clear();
            evaluated(id, toEvaluation(positionAt(id), lines));
        } else if (id == liveThreatIds + liveThreatId_) {
            if (!liveThreatRequest_.isEmpty()) {
                Board passed;
                passed.setFen(liveThreatRequest_.toStdString());
                liveThreatEval_ = toEvaluation(passed, lines);
                refresh();
            }
        } else if (id >= bestThreatIds) {
            const int ply = id - bestThreatIds;
            if (reviewing_ && ply < int(bestThreatEvals_.size()) && evals_[ply]) {
                bestThreatEvals_[ply] = toEvaluation(*threatPosition(positionAt(ply), evals_[ply]->front().moves.front()), lines);
                updateReview();
                refresh();
            }
        } else if (id >= chartIds) {
            if (reviewing_ && id - chartIds < int(chartEvals_.size())) {
                chartEvals_[id - chartIds] = toEvaluation(positionAt(id - chartIds), lines);
                refresh();
            }
        } else if (id >= branchIds) {
            // none for moves since cut from the branch
            for (size_t k = 0; k < branch_.size(); ++k) {
                BranchMove &b = branch_[k];
                if (b.evalId == id)
                    b.eval = toEvaluation(branchPosition(int(k) + 1), lines);
                else if (b.threatId == id)
                    b.threat = toEvaluation(*threatPosition(branchPosition(int(k)), b.move), lines);
                else
                    continue;
                updateBranch();
                refresh();
                break;
            }
        } else if (id >= threatIds && (reviewing_ || helping()) && id - threatIds < int(threatEvals_.size())) {
            const int ply = id - threatIds;
            threatEvals_[ply] = toEvaluation(*threatPosition(positionAt(ply), positionAt(ply + 1).lastMove()), lines);
            updateReview();
            refresh();
        } else if (id >= practicalIds && reviewing_ && id - practicalIds < int(practicalEvals_.size())) {
            practicalEvals_[id - practicalIds] = toEvaluation(positionAt(id - practicalIds), lines);
            updateReview();
            refresh();
        } else if (id < 0 && id == retryId_ && retryPly_ >= 0 && !retryMove_.isNull()) {
            Board tried = positionAt(retryPly_);
            tried.makeMove(retryMove_);
            evaluated(id, toEvaluation(tried, lines));
        }
    });
    connect(maiaReview_, &MaiaReview::scored, this, [this](const MaiaScores &scores) {
        maiaScoring_ = false;
        maiaScores_ = scores;
        for (Color side : {White, Black})
            if (sideMoves_[side] >= ratingMinMoves)
                ratings_[side] = estimatedRating(side == White ? scores.white : scores.black);
        showRating();
        // Stockfish scores the likely moves it has not yet, where it has evaluated the position: those for the
        // practical chances first
        practicalEvals_.assign(scores.chances.size(), std::nullopt);
        chartEvals_.assign(scores.chances.size(), std::nullopt);
        for (int i = 0; i < int(practicalEvals_.size()); ++i)
            askPractical(i);
        for (int i = 0; i < int(chartEvals_.size()); ++i)
            askChart(i);
        updateReview();
        refresh();
    });
    connect(maiaReview_, &MaiaReview::failed, this, [this](const QString &message) {
        maiaScoring_ = false;
        maiaReviewError_ = message;
        showRating();
        refresh();
        keepReview();
        keepMistakes();
    });
    connect(stockfish_, &Stockfish::failed, this, [this](const QString &message) {
        if (!reviewing_ && !helping())
            return;
        stockfishError_ = message;
        refresh();
    });

    // settings from the last run, each saved again when it changes; values not in a list leave the default
    QSettings saved;
    maiaRating_ = {saved.value("maiaRating", maiaRating_.value).toDouble(), saved.value("maiaDeviation", maiaRating_.deviation).toDouble()};
    refreshLevel();
    const std::pair<QComboBox *, const char *> lists[] = {{maiaElo_, "maiaElo"}, {color_, "playAs"}, {time_, "timeControl"}};
    for (auto [list, key] : lists) {
        const int i = list->findData(saved.value(key));
        if (i >= 0 && list->model()->flags(list->model()->index(i, 0)) & Qt::ItemIsEnabled)
            list->setCurrentIndex(i);
        connect(list, &QComboBox::currentIndexChanged, this, [list, key] { QSettings().setValue(key, list->currentData()); });
    }
    // Maia-3's name beside the board
    connect(maiaElo_, &QComboBox::currentIndexChanged, this, &MainWindow::refresh);
    for (auto [choices, key] : {std::pair{delay_, "botDelayMs"}, std::pair{animation_, "animationMs"}}) {
        for (QAction *choice : choices->actions())
            if (saved.contains(key) && choice->data().toInt() == saved.value(key).toInt())
                choice->setChecked(true);
        connect(choices, &QActionGroup::triggered, this, [key](QAction *choice) { QSettings().setValue(key, choice->data()); });
    }
    view_->setAnimationMs(animation_->checkedAction()->data().toInt());
    // Maia-3 loads its model while the user thinks about the first move
    if (maiaInstalled_)
        maia_->start();
    // the settings of the opening list and drills that New game had
    saved.remove("opening");
    saved.remove("drillMissed");
    for (const QString &entry : saved.value("courseLines").toStringList()) {
        const QStringList fields = entry.split('\t');
        const std::pair<std::string, std::string> key{fields[0].toStdString(), fields.value(1).toStdString()};
        for (const Course &course : courses())
            for (const CourseLine &line : course.lines)
                if (course.name == key.first && line.name == key.second)
                    lineReviews_[key] = fields.size() >= 4 ? std::optional(savedReview(fields, 2)) : std::nullopt;
    }
    puzzleRating_ = {saved.value("puzzleRating", puzzleRating_.value).toDouble(), saved.value("puzzleDeviation", puzzleRating_.deviation).toDouble()};
    for (const QString &id : saved.value("puzzlesPlayed").toStringList())
        puzzlesPlayed_.insert(id.toStdString());
    for (const QString &entry : saved.value("puzzleReviews").toStringList()) {
        const QStringList fields = entry.split('\t');
        puzzleReviews_[fields[0].toStdString()] = savedReview(fields, 1);
    }
    for (const QString &entry : saved.value("mistakes").toStringList())
        if (std::optional<Mistake> mistake = readMistake(entry.toStdString())) {
            mistake->review = savedReview(entry.split('\t'), 6);
            mistakes_.push_back(*mistake);
        }
    mistakesPlayed_ = saved.value("mistakesPlayed").toBool();
    const std::pair<QAction *, const char *> switches[] = {{sound_, "sound"},
                                                           {pieceIcons_, "pieceIcons"},
                                                           {activityTitle_, "activityTitle"},
                                                           {humanTime_, "humanTime"},
                                                           {drawsResign_, "drawsAndResigning"},
                                                           {keepGames_, "keepGames"},
                                                           {askToSave_, "askToSave"},
                                                           {askToClose_, "askToCloseAnalysis"},
                                                           {liveBar_, "liveBar"},
                                                           {liveFeedback_, "liveFeedback"},
                                                           {liveBest_, "liveBest"},
                                                           {liveThreat_, "liveThreat"},
                                                           {viewBar_, "viewBar"},
                                                           {viewBest_, "viewBest"},
                                                           {viewThreat_, "viewThreat"},
                                                           {viewNoteArrows_, "viewNoteArrows"},
                                                           {viewLines_, "viewLines"},
                                                           {courseCheck_, "courseCheck"}};
    for (auto [action, key] : switches) {
        action->setChecked(saved.value(key, action->isChecked()).toBool());
        connect(action, &QAction::toggled, this, [key](bool on) { QSettings().setValue(key, on); });
    }
    fillSoundSets();
    sounds_->setSoundSet(soundSet_->checkedAction()->data().toString());
    connect(keepGames_, &QAction::toggled, this, [this] {
        if (insights_)
            insights_->reload();
    });
    // draw offers and resigning need Stockfish; without it the setting stays as it was saved
    if (stockfishInstalled_) {
        drawsResign_->setToolTip(tr("Maia-3 resigns lost games and offers draws in level endgames"));
    } else {
        const QSignalBlocker blocker(drawsResign_);
        drawsResign_->setChecked(false);
        drawsResign_->setEnabled(false);
        drawsResign_->setToolTip(tr("Stockfish is not installed, see the README."));
    }
    connect(drawsResign_, &QAction::toggled, this, [this] {
        clearDrawOffers();
        refresh();
    });
    // the help while playing needs Stockfish too, as does what analysis and reviews show
    for (QAction *action : {liveBar_, liveFeedback_, liveBest_, liveThreat_, viewBar_, viewBest_, viewThreat_, viewNoteArrows_, viewLines_}) {
        if (!stockfishInstalled_) {
            const QSignalBlocker blocker(action);
            action->setChecked(false);
            action->setEnabled(false);
            action->setToolTip(tr("Stockfish is not installed, see the README."));
        }
        if (action != viewThreat_)
            connect(action, &QAction::toggled, this, &MainWindow::refresh);
    }
    // Threat and Show threat as one
    showThreat_->setChecked(viewThreat_->isChecked());
    connect(viewThreat_, &QAction::toggled, showThreat_, &QCheckBox::setChecked);
    connect(showThreat_, &QCheckBox::toggled, viewThreat_, &QAction::setChecked);

    // one width for the panel, the widest its contents want: in play, while reviewing, in the puzzles, the analysis
    // board and its editor, and with each text of the buttons that change it
    int width = 0;
    for (const std::string mode : {"play", "review", "puzzles", "analysis", "editor"})
        for (bool second : {false, true}) {
            for (QWidget *widget : std::array<QWidget *, 6>{reviewBox_, commentBox_, nextKey_, retry_, playOn_, reviewEdit_})
                widget->setVisible(mode == "review");
            for (QWidget *widget : std::array<QWidget *, 4>{newGameBox_, takeBack_, resign_, offerDraw_})
                widget->setVisible(mode == "play");
            for (QWidget *widget : std::array<QWidget *, 2>{gameBox_, review_})
                widget->setVisible(mode == "play" || mode == "review");
            puzzleBox_->setVisible(mode == "puzzles");
            analysisBox_->setVisible(mode == "analysis");
            analysisReview_->setVisible(mode == "analysis");
            editorBox_->setVisible(mode == "editor");
            review_->setText(second ? tr("Close review") : tr("Review game"));
            retry_->setText(second ? tr("Try again") : tr("Retry"));
            offerDraw_->setText(second ? tr("Accept draw") : tr("Offer draw"));
            // each box measured afresh, not from its layout's cache
            for (QLayout *layout : panel->findChildren<QLayout *>()) {
                layout->invalidate();
                layout->parentWidget()->updateGeometry();
            }
            width = std::max(width, panel->sizeHint().width());
        }
    panel->setFixedWidth(std::clamp(width, panel->minimumWidth(), panel->maximumWidth()));

    setUpGame(true);
    // wide enough for the board to fill the height, also beside the evaluation bar
    ensurePolished();
    this->layout()->activate();
    resize(this->width() + std::max(0, view_->widthToFillHeight() - view_->width()), height());
}

MainWindow::~MainWindow()
{
    stopBot();
    // the move list's header resizes its sections while the window's widgets are deleted
    disconnect(moves_->horizontalHeader(), nullptr, this, nullptr);
}

void MainWindow::newGame(Color user, const std::string &fen, const std::vector<Move> &moves, bool wait)
{
    keptPlay_.reset();
    courseResult_.reset();
    courseChecked_ = false;
    savedPgn_.clear();
    savedPlainPgn_.clear();
    stopAnalysis();
    stopPuzzles();
    stopStudy();
    stopBot();
    stopReview();
    stopClock();
    rated_ = false;
    askedElo_ = ratedElo_ = -1;
    clocks_.clear();
    // the clocks of the chosen time control, full until each side has made a move after the opening
    const auto &control = timeControls[time_->currentIndex()];
    baseMs_ = control.base * 1000;
    incrementMs_ = control.increment * 1000;
    increment_ = control.increment;
    timeLeft_ = {baseMs_, baseMs_};
    flagged_.reset();
    warned_ = false;
    thinkingMs_.reset();
    gameRatings_ = {0, 0};
    board_ = Board();
    board_.setFen(fen);
    user_ = user;
    resigned_.reset();
    drawAgreed_ = false;
    clearDrawOffers();
    keptPath_.clear();
    historyError_.clear();
    replay_ = false;
    viewPly_ = -1;
    firstSide_ = board_.sideToMove();
    firstMoveNumber_ = board_.fullmoveNumber();
    sans_.clear();
    for (Move m : moves) {
        sans_.push_back(QString::fromStdString(board_.san(m)));
        board_.makeMove(m);
        if (baseMs_ > 0)
            clocks_.push_back(control.base);
    }
    openingPlies_ = int(moves.size());
    view_->setFlipped(user == Black);
    view_->clearMarks();
    view_->setPosition(board_, false);
    waiting_ = wait;
    if (!wait)
        beginGame();
    refresh();
    startBotIfItsTurn();
}

void MainWindow::startClicked()
{
    // the waiting game keeps the side drawn for it
    if (waiting_ && !gameOver()) {
        if (!closeAnalysis(Closing::NewGame))
            return;
        beginGame();
        refresh();
        startBotIfItsTurn();
        return;
    }
    if (closeAnalysis(Closing::NewGame) && leaveGame())
        setUpGame(false);
}

void MainWindow::setUpGame(bool wait)
{
    Color user = color_->currentIndex() == 1 ? Black : White;
    if (color_->currentIndex() == 2)
        user = QRandomGenerator::global()->bounded(2) ? Black : White;
    newGame(user, Board::startFen, {}, wait);
    rated_ = true;
}

// the start of the waiting game: its sound, and the clocks; the opened game and the analysis board are no longer kept
void MainWindow::beginGame()
{
    waiting_ = false;
    opened_.reset();
    keptAnalysis_.reset();
    leftReview_.reset();
    sounds_->play(Sound::GameStart);
    startClock();
}

const PuzzleSet &MainWindow::puzzleSet()
{
    static const PuzzleSet set = [] {
        PuzzleSet s;
        QFile file(QStringLiteral(":/puzzles/puzzles.qz"));
        if (file.open(QIODevice::ReadOnly))
            s.load(qUncompress(file.readAll()).toStdString());
        return s;
    }();
    return set;
}

// The puzzle left for another tab, as it was, else the next one
void MainWindow::puzzlesClicked()
{
    if (puzzles_)
        return;
    if (reviewing_)
        leaveReview();
    keepAnalysis();
    fillPuzzleFilters();
    if (!keptPuzzle_) {
        nextPuzzle();
        return;
    }
    const KeptPuzzle kept = *std::exchange(keptPuzzle_, std::nullopt);
    showPuzzle(kept.index, kept.mistake);
    puzzleTimer_->stop();
    for (Move m : kept.moves) {
        sans_.push_back(QString::fromStdString(board_.san(m)));
        board_.makeMove(m);
    }
    puzzleFailed_ = kept.failed;
    puzzleHinted_ = kept.hinted;
    puzzleDone_ = kept.done;
    showingSolution_ = kept.solution;
    lastMoveWrong_ = kept.lastWrong;
    puzzleReview_ = kept.review;
    noneMissed_ = kept.noneMissed;
    noneMistake_ = kept.noneMistake;
    puzzleHint_ = kept.hint;
    // the opponent's move to come, and why the moves are good or bad, again from the searches before
    if (!puzzleDone_ && board_.sideToMove() != user_)
        puzzleTimer_->start(puzzleDelayMs);
    wrongTry_ = kept.wrongTry;
    if (wrongTry_ && !wrongTry_->explanation && stockfishInstalled_)
        explainer_->explain(wrongTryIds + ++wrongTries_, board_, wrongTry_->move, true);
    explainPuzzle();
    view_->setPosition(board_, false);
    refresh();
}

// The difficulty, theme, length and phase lists, once: lichess's difficulties, the themes by name, other than lengths
// and phases, which have lists of their own, each with how many puzzles it has; ticked as in the last run. Also the
// names of the openings the puzzles come from, for the line under the status.
void MainWindow::fillPuzzleFilters()
{
    if (puzzleTheme_->count() > 1)
        return;
    const PuzzleSet &set = puzzleSet();
    std::vector<int> themeCounts(set.themes().size()), familyOf(set.openings().size(), -1);
    std::array<int, longestLength + 1> lengthCounts{};
    for (size_t i = 0; i < set.size(); ++i) {
        const Puzzle &puzzle = set[i];
        for (size_t t = 0; t < themeCounts.size(); ++t)
            themeCounts[t] += puzzle.themes[t];
        ++lengthCounts[size_t(std::min(puzzle.length, longestLength))];
        if (puzzle.variation >= 0)
            familyOf[size_t(puzzle.variation)] = puzzle.family;
    }
    // each list's ticks kept for the next run, and new puzzles by them
    const auto keep = [this](CheckList *list, const QString &key) {
        list->tick(savedList(QSettings().value(key)));
        connect(list, &CheckList::changed, this, [this, list, key] {
            QSettings().setValue(key, list->ticked());
            nextPuzzle();
        });
    };

    static const std::array<const char *, 3> phases{"opening", "middlegame", "endgame"};
    // the themes in their groups, each with how many puzzles have any of its themes
    puzzleTheme_->setItemData(0, puzzleCount(int(set.size())), Qt::ToolTipRole);
    for (const ThemeGroup &group : themeGroups()) {
        const std::vector<int> indexes = themeIndexes(set, group.themes);
        int count = 0;
        for (size_t i = 0; i < set.size(); ++i)
            count += std::any_of(indexes.begin(), indexes.end(), [&](int t) { return set[i].themes[size_t(t)]; });
        puzzleTheme_->addEntry(tr(group.name), QString(group.key), puzzleCount(count));
    }
    // the list as wide as its longest name beside its scroll bar
    QAbstractItemView *themeList = puzzleTheme_->view();
    themeList->setMinimumWidth(themeList->sizeHintForColumn(0) + style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 2 * themeList->frameRect().x() + 8);
    keep(puzzleTheme_, "puzzleTheme");

    // lichess's difficulties, by how far from the solver's rating the puzzles are, each named with its range of
    // ratings; Normal if none was kept
    for (int offset : difficultyOffsets) {
        const int near = offset - difficultySpread, far = offset + difficultySpread;
        puzzleDifficulty_->addEntry(QString(), QString::number(offset),
                                    offset == 0  ? tr("Puzzles rated within %1 of your rating").arg(difficultySpread)
                                    : offset < 0 ? tr("Puzzles rated %1 to %2 below your rating").arg(-far).arg(-near)
                                                 : tr("Puzzles rated %1 to %2 above your rating").arg(near).arg(far));
    }
    showDifficultyRanges();
    keep(puzzleDifficulty_, "puzzleDifficulty");
    if (puzzleDifficulty_->ticked().isEmpty())
        puzzleDifficulty_->tick({QStringLiteral("0")});

    // lengths by the solver's moves, the last for that many or more, and the phases by lichess's names
    puzzleLength_->setItemData(0, puzzleCount(int(set.size())), Qt::ToolTipRole);
    for (int length = 1; length <= longestLength; ++length)
        puzzleLength_->addEntry(length == longestLength ? tr("%1 or more moves").arg(length) : length == 1 ? tr("1 move") : tr("%1 moves").arg(length),
                                QString::number(length), puzzleCount(lengthCounts[size_t(length)]));
    puzzlePhase_->setItemData(0, puzzleCount(int(set.size())), Qt::ToolTipRole);
    const std::array<const char *, 3> phaseNames{QT_TR_NOOP("Opening"), QT_TR_NOOP("Middlegame"), QT_TR_NOOP("Endgame")};
    for (size_t k = 0; k < phases.size(); ++k) {
        const auto found = std::find(set.themes().begin(), set.themes().end(), phases[k]);
        puzzlePhase_->addEntry(tr(phaseNames[k]), QString(phases[k]), puzzleCount(found == set.themes().end() ? 0 : themeCounts[size_t(found - set.themes().begin())]));
    }
    keep(puzzleLength_, "puzzleLength");
    keep(puzzlePhase_, "puzzlePhase");

    // the tags' names as the opening names have them: a family's is the name before the colon, a variation's goes on
    // to the first comma; tags not among them (older names) with spaces for underscores, a variation's after its
    // family's name and a colon
    QHash<QString, QString> names;
    for (const OpeningLine &line : openingBook().lines()) {
        const QString name = QString::fromStdString(line.opening.name), family = name.section(':', 0, 0);
        names.insert(openingTag(family), family);
        if (name.contains(':')) {
            const QString variation = family + QStringLiteral(": ") + name.section(':', 1).section(',', 0, 0).trimmed();
            names.insert(openingTag(variation), variation);
        }
    }
    const std::vector<std::string> &tags = set.openings();
    puzzleTagNames_.assign(tags.size(), QString());
    for (size_t i = 0; i < tags.size(); ++i) {
        const QString tag = QString::fromStdString(tags[i]);
        const int family = familyOf[i];
        const QString familyTag = family >= 0 ? QString::fromStdString(tags[size_t(family)]) : QString();
        if (names.contains(tag))
            puzzleTagNames_[i] = names.value(tag);
        else if (family >= 0 && tag.startsWith(familyTag + '_'))
            puzzleTagNames_[i] = names.value(familyTag, QString(familyTag).replace('_', ' ')) + QStringLiteral(": ") +
                                 tag.mid(familyTag.size() + 1).replace('_', ' ');
        else
            puzzleTagNames_[i] = QString(tag).replace('_', ' ');
    }
    // the openings once ticked to pick puzzles by
    QSettings().remove("puzzleOpening");
}

void MainWindow::fillSoundSets()
{
    const QString saved = QSettings().value("soundSet").toString();
    QStringList sets = soundSets();
    sets.prepend(QString());
    for (QAction *action : soundSet_->actions())
        delete action;
    soundSetMenu_->clear();
    for (const QString &set : sets) {
        QAction *action = soundSet_->addAction(set.isEmpty() ? tr("Built-in") : shownName(set));
        action->setCheckable(true);
        action->setData(set);
        action->setChecked(set == saved || (set.isEmpty() && !sets.contains(saved)));
    }
    soundSetMenu_->addActions(soundSet_->actions());
    soundSetMenu_->addSeparator();
    QAction *import = soundSetMenu_->addAction(tr("Import sounds…"), this, [this] {
        const QString folder = QFileDialog::getExistingDirectory(this, tr("Import sounds"));
        if (const QString error = folder.isEmpty() ? QString() : importSoundSet(folder); !error.isEmpty())
            QMessageBox::warning(this, tr("Import sounds"), error);
    });
    import->setObjectName("importSounds");
    import->setToolTip(tr("Add a sound set: a folder of sound files named after the sounds, as capture.mp3"));
}

QString MainWindow::importSoundSet(const QString &folder)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QString error = importSounds(folder);
    QApplication::restoreOverrideCursor();
    if (!error.isEmpty())
        return error;
    const QString set = QDir(folder).dirName();
    QSettings().setValue("soundSet", set);
    sounds_->setSoundSet(set);
    fillSoundSets();
    return {};
}

void MainWindow::about()
{
    const auto found = [this](bool yes) { return yes ? tr("installed") : tr("not installed"); };
    QMessageBox::about(this, tr("About Chess"),
                       tr("<p><b>Chess %5</b></p>"
                          "<p>Made by FlamingLeo, 2026<br><a href=\"https://github.com/FlamingLeo/chess\">github.com/FlamingLeo/chess</a></p>"
                          "<p>Stockfish: %1<br>Maia-3: %2<br>Tablebases: %3<br>Qt %4</p>"
                          "<p>Pieces by Cburnett (3-clause BSD licence). Icon from the Nuvola icon set by David Vignoni (LGPL 2.1). "
                          "Sounds from freesound.org (CC0). Opening names and puzzles from lichess (CC0).</p>")
                           .arg(found(stockfishInstalled_), found(maiaInstalled_),
                                Stockfish::tablebases().isEmpty() ? tr("not found") : tr("found"), QString(qVersion()),
                                QCoreApplication::applicationVersion()));
}

void MainWindow::resetProgress()
{
    // a box for each kind of progress, Reset enabled while one is ticked
    QDialog dialog(this);
    dialog.setObjectName("resetProgress");
    dialog.setWindowTitle(tr("Reset progress"));
    auto *layout = new QVBoxLayout(&dialog);
    layout->setSpacing(4);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    QPushButton *reset = buttons->addButton(tr("Reset"), QDialogButtonBox::DestructiveRole);
    reset->setObjectName("reset");
    reset->setEnabled(false);
    reset->setAutoDefault(false);
    std::vector<QCheckBox *> boxes;
    const auto addBox = [&](const char *name, const QString &text) {
        auto *box = new QCheckBox(text);
        box->setObjectName(name);
        layout->addWidget(box);
        boxes.push_back(box);
        connect(box, &QCheckBox::toggled, reset, [&boxes, reset] {
            reset->setEnabled(std::any_of(boxes.begin(), boxes.end(), [](const QCheckBox *b) { return b->isChecked(); }));
        });
        return box;
    };
    QCheckBox *puzzles = addBox("puzzles", tr("Puzzles: the puzzle rating, the puzzles played and the missed ones"));
    QCheckBox *mistakes = addBox("mistakes", tr("My mistakes: the positions from your reviewed games"));
    QCheckBox *openings = addBox("openings", tr("Opening courses: the lines learned"));
    std::vector<std::pair<StudyTopic *, QCheckBox *>> topics;
    for (StudyTopic *topic : topics_)
        topics.push_back({topic, addBox(qPrintable(topic->name().toLower()), topic->progress())});
    QCheckBox *level = addBox("level", tr("Your level against Maia-3"));
    layout->addSpacing(8);
    layout->addWidget(buttons);
    connect(reset, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;
    // delete the ticked progress from the program and the settings
    QSettings saved;
    if (puzzles->isChecked()) {
        puzzleRating_ = {};
        puzzlesPlayed_.clear();
        puzzleReviews_.clear();
        for (const char *key : {"puzzleRating", "puzzleDeviation", "puzzlesPlayed", "puzzleReviews"})
            saved.remove(key);
        showDifficultyRanges();
    }
    if (mistakes->isChecked()) {
        mistakes_.clear();
        saved.remove("mistakes");
    }
    if (openings->isChecked()) {
        lineReviews_.clear();
        saved.remove("courseLines");
    }
    for (auto [topic, box] : topics)
        if (box->isChecked())
            topic->forgetProgress();
    if (level->isChecked()) {
        maiaRating_ = {};
        saved.remove("maiaRating");
        saved.remove("maiaDeviation");
        refreshLevel();
    }
    refresh();
}

// Each difficulty's name with the range of ratings it picks from, around the puzzle rating.
void MainWindow::showDifficultyRanges()
{
    const int rating = int(std::lround(puzzleRating_.value));
    const char *const names[] = {QT_TR_NOOP("Easiest"), QT_TR_NOOP("Easier"), QT_TR_NOOP("Normal"), QT_TR_NOOP("Harder"), QT_TR_NOOP("Hardest")};
    static_assert(std::size(names) == std::size(difficultyOffsets));
    for (int k = 0; k < puzzleDifficulty_->count(); ++k) {
        const int middle = rating + difficultyOffsets[size_t(k)];
        puzzleDifficulty_->setItemText(k, tr("%1 (%2–%3)").arg(tr(names[k])).arg(middle - difficultySpread).arg(middle + difficultySpread));
    }
    puzzleDifficulty_->update();
}

// In Missed, the missed puzzle due longest other than the one shown, and in My mistakes the mistake; with none, New,
// saying so. In New, one from the range of ratings of one of the difficulties ticked, with one of the themes, lengths
// and phases ticked in each list, one not played if there is one.
void MainWindow::nextPuzzle()
{
    const PuzzleSet &set = puzzleSet();
    bool noneMissed = false, noneMistake = false;
    if (myMistakes_->isChecked()) {
        if (const int due = dueMistake(mistakes_, today(), shownMistake()); due >= 0) {
            showPuzzle(-1, mistakes_[size_t(due)]);
            return;
        }
        noneMistake = true;
    } else if (missedPuzzles_->isChecked()) {
        if (const int review = set.dueReview(puzzleReviews_, today(), puzzleIndex_); review >= 0) {
            showPuzzle(review);
            return;
        }
        noneMissed = true;
    }
    if (noneMissed || noneMistake) {
        const QSignalBlocker blocker(newPuzzles_);
        newPuzzles_->setChecked(true);
    }
    // the ticked themes' groups' themes, and the phases, which are themes of their own
    std::vector<std::string> ticked, phases;
    for (const QString &key : puzzleTheme_->ticked())
        for (const ThemeGroup &group : themeGroups())
            if (key == QLatin1String(group.key))
                ticked.insert(ticked.end(), group.themes.begin(), group.themes.end());
    for (const QString &phase : puzzlePhase_->ticked())
        phases.push_back(phase.toStdString());
    PuzzleFilter filter{themeIndexes(set, ticked), themeIndexes(set, phases), {}};
    for (const QString &length : puzzleLength_->ticked())
        filter.lengths.push_back(length.toInt());
    const QStringList offsets = puzzleDifficulty_->ticked();
    const int offset = offsets.isEmpty() ? 0 : offsets[int(QRandomGenerator::global()->bounded(qsizetype(offsets.size())))].toInt();
    std::unordered_set<std::string> skipped = puzzlesPlayed_;
    if (puzzleIndex_ >= 0)
        skipped.insert(set[size_t(puzzleIndex_)].id);
    const int middle = int(std::lround(puzzleRating_.value)) + offset;
    showPuzzle(set.pickBetween(middle - difficultySpread, middle + difficultySpread, filter, skipped, QRandomGenerator::global()->generate64()));
    if (noneMissed || noneMistake) {
        noneMissed_ = noneMissed;
        noneMistake_ = noneMistake;
        refresh();
    }
}

void MainWindow::showPuzzle(int index, const std::optional<Mistake> &mistake)
{
    // its position, the user playing the side that moves after the opponent's first move, which comes after a moment;
    // in a mistake the side to move
    keepPlay();
    stopAnalysis();
    stopBot();
    stopReview();
    puzzleTimer_->stop();
    wrongTimer_->stop();
    stopStudy();
    fillPuzzleFilters();
    puzzles_ = true;
    if (mistake && !mistakesPlayed_) {
        mistakesPlayed_ = true;
        QSettings().setValue("mistakesPlayed", true);
    }
    puzzleIndex_ = index;
    mistake_ = mistake;
    puzzleMoves_ = mistake ? std::vector<Move>{mistake->best} : index >= 0 ? puzzleMoves(puzzleSet()[size_t(index)]) : std::vector<Move>{};
    puzzleFailed_ = puzzleHinted_ = showingSolution_ = lastMoveWrong_ = false;
    const auto review = index >= 0 ? puzzleReviews_.find(puzzleSet()[size_t(index)].id) : puzzleReviews_.end();
    puzzleReview_ = review != puzzleReviews_.end() && review->second.due <= today();
    noneMissed_ = noneMistake_ = false;
    puzzleHint_ = 0;
    puzzleDone_ = puzzleMoves_.empty();
    wrongMove_ = {};
    explainer_->clear();
    puzzleNotes_.clear();
    notesMeasured_ = 0;
    puzzleInfo_->setMinimumHeight(puzzleInfoLines * puzzleInfo_->fontMetrics().lineSpacing());
    wrongTry_.reset();
    clocks_.clear();
    stopClock();
    baseMs_ = 0;
    flagged_.reset();
    gameRatings_ = {0, 0};
    resigned_.reset();
    drawAgreed_ = false;
    clearDrawOffers();
    keptPath_.clear();
    historyError_.clear();
    replay_ = false;
    viewPly_ = -1;
    openingPlies_ = 0;
    rated_ = false;
    sans_.clear();
    board_ = Board();
    if (mistake)
        board_.setFen(mistake->fen);
    else if (!puzzleMoves_.empty())
        board_.setFen(puzzleSet()[size_t(index)].fen);
    firstSide_ = board_.sideToMove();
    firstMoveNumber_ = board_.fullmoveNumber();
    user_ = mistake ? firstSide_ : puzzleMoves_.empty() ? White : opposite(firstSide_);
    view_->setFlipped(user_ == Black);
    view_->clearMarks();
    view_->setPosition(board_, false);
    if (!puzzleMoves_.empty() && !mistake)
        puzzleTimer_->start(puzzleDelayMs);
    explainPuzzle();
    refresh();
}

// The user's move in a puzzle: the solution's move, or any mate, plays on; another is shown, then taken back, and
// Stockfish searches why it is wrong.
void MainWindow::puzzleMove(Move m)
{
    if (mistake_) {
        mistakeMove(m);
        return;
    }
    if (solves(board_, m, puzzleMoves_[size_t(board_.plies())])) {
        lastMoveWrong_ = false;
        puzzleHint_ = 0;
        play(m);
        puzzleDone_ = board_.plies() == int(puzzleMoves_.size()) || board_.result() == Result::Checkmate;
        if (puzzleDone_ && !puzzleFailed_)
            puzzleResult(true);
        else if (!puzzleDone_)
            puzzleTimer_->start(puzzleDelayMs);
        explainPuzzle();
        refresh();
        return;
    }
    if (!puzzleFailed_) {
        puzzleFailed_ = true;
        puzzleResult(false);
    }
    lastMoveWrong_ = true;
    wrongTry_ = WrongTry{m, QString::fromStdString(board_.san(m)), std::nullopt};
    if (stockfishInstalled_)
        explainer_->explain(wrongTryIds + ++wrongTries_, board_, m, true);
    showWrongMove(m);
}

// a wrong move of the user's on the board, with its sounds, until it is taken back after a moment
void MainWindow::showWrongMove(Move m)
{
    wrongMove_ = m;
    Board tried = board_;
    tried.makeMove(m);
    for (Sound s : soundsAfterMove(tried, true))
        sounds_->play(s);
    wrongTimer_->start(puzzleDelayMs);
    refresh();
}

// A move tried in one of the user's mistakes: the review's best move counts at once, the game's move is wrong at once.
// Another stays on the board while Stockfish judges it as a move tried again in a review: good or better counts.
// Without Stockfish only the best move counts.
void MainWindow::mistakeMove(Move m)
{
    if (m == mistake_->best) {
        lastMoveWrong_ = false;
        puzzleHint_ = 0;
        wrongTry_.reset();
        play(m);
        puzzleDone_ = true;
        if (!puzzleFailed_)
            puzzleResult(true);
        explainPuzzle();
        refresh();
        return;
    }
    wrongTry_ = WrongTry{m, QString::fromStdString(board_.san(m)), std::nullopt};
    if (stockfishInstalled_)
        explainer_->explain(wrongTryIds + ++wrongTries_, board_, m, true);
    if (m != mistake_->move && stockfishInstalled_) {
        lastMoveWrong_ = false;
        wrongMove_ = m;
        Board tried = board_;
        tried.makeMove(m);
        for (Sound s : soundsAfterMove(tried, true))
            sounds_->play(s);
        refresh();
        return;
    }
    if (!puzzleFailed_) {
        puzzleFailed_ = true;
        puzzleResult(false);
    }
    lastMoveWrong_ = true;
    showWrongMove(m);
}

// Stockfish's judgement of the move on the board in a mistake: good or better plays on, worse is taken back after a
// moment, and without one the move is taken back at once without counting.
void MainWindow::mistakeJudged()
{
    if (!mistakeChecking() || !wrongTry_ || !wrongTry_->explanation)
        return;
    const MoveExplainer::Explanation explanation = *wrongTry_->explanation;
    const Move m = std::exchange(wrongMove_, {});
    if (!explanation.label)
        return;
    if (*explanation.label > Label::Good) {
        if (!puzzleFailed_) {
            puzzleFailed_ = true;
            puzzleResult(false);
        }
        lastMoveWrong_ = true;
        wrongMove_ = m;
        wrongTimer_->start(puzzleDelayMs);
        return;
    }
    puzzleHint_ = 0;
    wrongTry_.reset();
    puzzleNotes_[0] = explanation;
    sans_.push_back(QString::fromStdString(board_.san(m)));
    board_.makeMove(m);
    puzzleDone_ = true;
    if (!puzzleFailed_)
        puzzleResult(true);
}

bool MainWindow::mistakeChecking() const
{
    return mistake_ && !wrongMove_.isNull() && !lastMoveWrong_;
}

int MainWindow::shownMistake() const
{
    if (!mistake_)
        return -1;
    const auto found = std::find_if(mistakes_.begin(), mistakes_.end(), [this](const Mistake &m) { return m.fen == mistake_->fen && m.move == mistake_->move; });
    return found == mistakes_.end() ? -1 : int(found - mistakes_.begin());
}

// The user's moves labelled Mistake, Miss or Blunder in a game played here or one with "You" as a player, once the
// review is done: from the moves the user played, with the opponent, the date and the review's best move.
void MainWindow::keepMistakes()
{
    const std::optional<Color> user = replay_ ? replayUser_ : std::optional(user_);
    if (!user || !reviewing_ || !reviewFinished() || maiaScoring_ || practicalScoring() || threatsSearching())
        return;
    std::string fen;
    const std::vector<Move> moves = movesFromStart(board_, fen);
    Board start;
    start.setFen(fen);
    std::vector<Move> best;
    for (size_t i = 0; i < moves.size(); ++i) {
        const std::optional<Evaluation> &lines = evals_[i];
        best.push_back(lines && !lines->empty() && !lines->front().moves.empty() ? lines->front().moves.front() : Move{});
    }
    std::vector<Mistake> found = gameMistakes(start, moves, labels_, best, *user, replay_ ? 0 : openingPlies_);
    const std::string opponent = replay_ ? replayNames_[opposite(*user)].toStdString() : gameRecord(false).tag(*user == White ? "Black" : "White");
    const std::string played = (replay_ ? replayDate_ : QDate::currentDate().toString(Qt::ISODate)).toStdString();
    for (Mistake &mistake : found) {
        mistake.played = played;
        mistake.opponent = opponent;
    }
    if (addMistakes(mistakes_, found, today()) > 0)
        saveMistakes();
}

void MainWindow::saveMistakes()
{
    QStringList entries;
    for (const Mistake &mistake : mistakes_)
        entries << QString::fromStdString(mistakeEntry(mistake)) + '\t' + reviewFields(mistake.review);
    QSettings saved;
    if (entries.isEmpty())
        saved.remove("mistakes");
    else
        saved.setValue("mistakes", entries);
}

// the opponent's move in a puzzle, or while the solution is shown, its next move
void MainWindow::puzzleStep()
{
    if (!puzzles_ || puzzleDone_ || board_.plies() >= int(puzzleMoves_.size()) || (!showingSolution_ && board_.sideToMove() == user_))
        return;
    wrongTimer_->stop();
    wrongMove_ = {};
    play(puzzleMoves_[size_t(board_.plies())]);
    puzzleDone_ = board_.plies() == int(puzzleMoves_.size());
    if (showingSolution_ && !puzzleDone_)
        puzzleTimer_->start(puzzleDelayMs);
    explainPuzzle();
    refresh();
}

// The piece of the solution's next move, or once it is shown the move; the puzzle counts as not solved.
void MainWindow::hintClicked()
{
    if (!puzzleTurn() || puzzleHint_ >= 2)
        return;
    if (!puzzleFailed_) {
        puzzleFailed_ = true;
        puzzleResult(false);
    }
    puzzleHinted_ = true;
    ++puzzleHint_;
    refresh();
}

// Plays out the rest of the solution; the puzzle counts as not solved.
void MainWindow::solutionClicked()
{
    if (!puzzles_ || puzzleDone_ || showingSolution_)
        return;
    if (!puzzleFailed_) {
        puzzleFailed_ = true;
        puzzleResult(false);
    }
    showingSolution_ = true;
    lastMoveWrong_ = false;
    wrongTimer_->stop();
    wrongMove_ = {};
    viewPly_ = -1;
    if (!puzzleTimer_->isActive())
        puzzleTimer_->start(0);
    refresh();
}

// The puzzle's result each time it is shown: for when it comes back, and for the rating the first time it is
// played; kept for the next run.
void MainWindow::puzzleResult(bool solved)
{
    if (mistake_) {
        if (const int shown = shownMistake(); shown >= 0) {
            if (const std::optional<Review> next = reviewed(mistakes_[size_t(shown)].review, solved, today()))
                mistakes_[size_t(shown)].review = *next;
            else
                mistakes_.erase(mistakes_.begin() + shown);
            saveMistakes();
        }
        return;
    }
    const Puzzle &puzzle = puzzleSet()[size_t(puzzleIndex_)];
    const auto review = puzzleReviews_.find(puzzle.id);
    const std::optional<Review> next = reviewed(review == puzzleReviews_.end() ? std::nullopt : std::optional(review->second), solved, today());
    if (next)
        puzzleReviews_[puzzle.id] = *next;
    else
        puzzleReviews_.erase(puzzle.id);
    QStringList reviews;
    for (const auto &[id, r] : puzzleReviews_)
        reviews << QString::fromStdString(id) + '\t' + reviewFields(r);
    QSettings saved;
    if (reviews.isEmpty())
        saved.remove("puzzleReviews");
    else
        saved.setValue("puzzleReviews", reviews);
    if (!puzzlesPlayed_.insert(puzzle.id).second)
        return;
    puzzleRating_ = rated(puzzleRating_, puzzle.rating, puzzle.deviation, solved);
    QStringList ids;
    for (const std::string &id : puzzlesPlayed_)
        ids << QString::fromStdString(id);
    saved.setValue("puzzleRating", puzzleRating_.value);
    saved.setValue("puzzleDeviation", puzzleRating_.deviation);
    saved.setValue("puzzlesPlayed", ids);
    showDifficultyRanges();
}

void MainWindow::stopPuzzles()
{
    // the puzzle shown, with the whole solution if it was being shown
    if (puzzles_ && (puzzleIndex_ >= 0 || mistake_)) {
        std::string fen;
        KeptPuzzle kept{puzzleIndex_, showingSolution_ ? puzzleMoves_ : movesFromStart(board_, fen)};
        kept.failed = puzzleFailed_;
        kept.hinted = puzzleHinted_;
        kept.done = puzzleDone_ || showingSolution_;
        kept.solution = showingSolution_;
        kept.lastWrong = lastMoveWrong_;
        kept.review = puzzleReview_;
        kept.noneMissed = noneMissed_;
        kept.hint = puzzleHint_;
        kept.wrongTry = mistakeChecking() ? std::nullopt : wrongTry_;
        kept.mistake = mistake_;
        kept.noneMistake = noneMistake_;
        keptPuzzle_ = kept;
    }
    puzzles_ = false;
    puzzleIndex_ = -1;
    mistake_.reset();
    puzzleMoves_.clear();
    puzzleTimer_->stop();
    wrongTimer_->stop();
    wrongMove_ = {};
    explainer_->clear();
    puzzleNotes_.clear();
    wrongTry_.reset();
    showNoteArrows({});
}

void MainWindow::explainPuzzle()
{
    if (!puzzles_ || !stockfishInstalled_ || puzzleMoves_.empty())
        return;
    std::string fen;
    const std::vector<Move> played = movesFromStart(board_, fen);
    Board board;
    board.setFen(fen);
    if (puzzleDone_) {
        for (size_t k = 0; k < played.size(); ++k) {
            if (!puzzleNotes_.count(int(k)))
                explainer_->explain(int(k), board, played[k], false);
            board.makeMove(played[k]);
        }
        return;
    }
    board = board_;
    for (size_t k = played.size(); k < puzzleMoves_.size(); ++k) {
        explainer_->prepare(board);
        board.makeMove(puzzleMoves_[k]);
    }
    explainer_->prepare(board);
}

bool MainWindow::puzzleTurn() const
{
    return puzzles_ && !puzzleDone_ && !showingSolution_ && wrongMove_.isNull() && !puzzleTimer_->isActive() && viewPly_ < 0 &&
           board_.sideToMove() == user_;
}

MainWindow::Status MainWindow::puzzleStatus() const
{
    if (puzzleMoves_.empty())
        return {tr("No puzzle fits the choices"), {}, Tone::Neutral, QStringLiteral("i")};
    if (mistake_ && !puzzleDone_ && !showingSolution_) {
        if (mistakeChecking())
            return {tr("Checking your move"), {tr("Stockfish is looking at %1\u2026").arg(lineText(board_, {wrongMove_}, 1))}, Tone::Busy, {}, user_};
        if (lastMoveWrong_)
            return {tr("Wrong move"),
                    {stockfishInstalled_ ? tr("Try something else.") : tr("Without Stockfish, only the review's best move counts.")},
                    Tone::Bad,
                    QStringLiteral("\u00d7")};
        if (wrongTry_ && wrongTry_->explanation && !wrongTry_->explanation->label)
            return {tr("Not checked"), {tr("Stockfish could not judge %1. Try again.").arg(lineText(board_, {wrongTry_->move}, 1))}, Tone::Neutral,
                    QStringLiteral("i")};
        return {tr("Your move"), {tr("Find a better move than %1.").arg(lineText(board_, {mistake_->move}, 1))}, Tone::Good, {}, user_};
    }
    if (!puzzleDone_) {
        if (showingSolution_)
            return {tr("The solution…"), {}, Tone::Busy, {}, user_};
        if (lastMoveWrong_)
            return {tr("Wrong move"), {tr("Try something else.")}, Tone::Bad, QStringLiteral("\u00d7")};
        if (board_.plies() >= 2)
            return {tr("Best move!"), {tr("Keep going…")}, Tone::Good, QStringLiteral("\u2713")};
        QStringList details{tr("Find the best move for %1.").arg(user_ == White ? tr("White") : tr("Black"))};
        if (noneMissed_)
            details << tr("No other missed puzzle is due.");
        else if (noneMistake_)
            details << tr("No other mistake of yours is due.");
        else if (puzzleReview_)
            details << tr("This is a puzzle you missed earlier.");
        return {tr("Your move"), details, Tone::Good, {}, user_};
    }
    Status status = showingSolution_ ? Status{tr("The solution"), {}, Tone::Bad, QStringLiteral("\u00d7")}
                    : puzzleHinted_  ? Status{tr("Solved with a hint"), {}, Tone::Draw, QStringLiteral("\u2713")}
                    : puzzleFailed_  ? Status{tr("Solved after a wrong move"), {}, Tone::Draw, QStringLiteral("\u2713")}
                                     : Status{tr("Solved!"), {}, Tone::Good, QStringLiteral("\u2713")};
    // then when the puzzle comes back if it was missed now or before, or the mistake
    const Review *review = nullptr;
    if (mistake_) {
        if (const int shown = shownMistake(); shown >= 0)
            review = &mistakes_[size_t(shown)].review;
    } else if (const auto found = puzzleReviews_.find(puzzleSet()[size_t(puzzleIndex_)].id); found != puzzleReviews_.end()) {
        review = &found->second;
    }
    if (review) {
        const long long days = review->due - today();
        status.details << (days <= 1 ? tr("Due again tomorrow.") : tr("Due again in %1 days.").arg(days));
    } else if (puzzleReview_ || mistake_) {
        status.details << tr("Not due again.");
    }
    return status;
}

// The badges on Study and Puzzles: the opening lines due, and the missed puzzles due with, once My mistakes was
// played, the mistakes due; the tooltips break them down, and the Openings topic has the lines' count.
void MainWindow::refreshDue()
{
    int lines = 0;
    QStringList byCourse;
    for (int c = 0; c < int(courses().size()); ++c)
        if (const int due = dueLines(c); due > 0) {
            lines += due;
            byCourse << tr("%1 %2").arg(QString::fromStdString(courses()[size_t(c)].name)).arg(due);
        }
    studyBadge_->setCount(lines);
    const QString study = tr("Learn and practise openings, tactics, checkmates, endgames and coordinates");
    studyButton_->setToolTip(lines == 0   ? study
                             : lines == 1 ? study + '\n' + tr("1 opening line due: %1").arg(byCourse.front())
                                          : study + '\n' + tr("%1 opening lines due: %2").arg(lines).arg(byCourse.join(QStringLiteral(", "))));
    if (const QString openings = topicName(0) + (lines == 0 ? QString() : tr(" (%1 due)").arg(lines)); topicChoice_->itemText(0) != openings)
        topicChoice_->setItemText(0, openings);
    // the missed puzzles counted without loading the puzzle set
    const long long now = today();
    const int missed = int(std::count_if(puzzleReviews_.begin(), puzzleReviews_.end(), [now](const auto &entry) { return entry.second.due <= now; }));
    const int mistakes = mistakesPlayed_ ? dueMistakes(mistakes_, now) : 0;
    puzzlesBadge_->setCount(missed + mistakes);
    QStringList puzzles{tr("Solve puzzles")};
    if (missed > 0)
        puzzles << (missed == 1 ? tr("1 missed puzzle due") : tr("%1 missed puzzles due").arg(missed));
    if (mistakes > 0)
        puzzles << (mistakes == 1 ? tr("1 mistake of yours due") : tr("%1 mistakes of yours due").arg(mistakes));
    puzzlesButton_->setToolTip(puzzles.join('\n'));
}

int MainWindow::dueLines(int course) const
{
    const Course &c = courses()[size_t(course)];
    return int(std::count_if(c.lines.begin(), c.lines.end(), [&](const CourseLine &line) {
        const auto found = lineReviews_.find({c.name, line.name});
        return found != lineReviews_.end() && found->second && found->second->due <= today();
    }));
}

// the Study topic's name without its count, as kept for the next run
QString MainWindow::topicName(int index) const
{
    return index == 0 ? tr("Openings") : topics_[size_t(index - 1)]->name();
}

// the puzzle box, and on the board the hint and the last try: a wrong move crossed out, a right one with a star
void MainWindow::refreshPuzzle()
{
    if (!puzzles_)
        return;
    hint_->setEnabled(puzzleTurn() && puzzleHint_ < 2);
    solution_->setEnabled(!puzzleDone_ && !showingSolution_);
    // Missed and My mistakes with how many are due, and the lists for new puzzles only
    const bool missed = missedPuzzles_->isChecked(), mine = myMistakes_->isChecked();
    const int due = puzzleSet().dueCount(puzzleReviews_, today()), mistakesDue = dueMistakes(mistakes_, today());
    missedPuzzles_->setText(tr("Missed (%1 due)").arg(due));
    missedPuzzles_->setEnabled(due > 0 || missed);
    myMistakes_->setText(tr("My mistakes (%1 due)").arg(mistakesDue));
    myMistakes_->setEnabled(mistakesDue > 0 || mine);
    for (QWidget *list : std::initializer_list<QWidget *>{puzzleDifficulty_, puzzleTheme_, puzzleLength_, puzzlePhase_})
        list->setEnabled(!missed && !mine);
    nextPuzzle_->setToolTip(mine     ? tr("The next mistake of yours that is due")
                            : missed ? tr("The next missed puzzle that is due")
                                     : tr("A puzzle you have not played, picked by the lists"));
    // what the puzzle was once it is over, as its themes could give it away before: each fact after its bold caption
    // a mistake's game and move, and once it is over the review's best move
    QString info = tr("The rating and themes are hidden until the puzzle is finished.").toHtmlEscaped();
    const auto fact = [](const QString &caption, const QString &value) {
        return QStringLiteral("<b>%1</b> %2").arg(caption.toHtmlEscaped(), value.toHtmlEscaped());
    };
    if (mistake_) {
        Board before;
        before.setFen(mistake_->fen);
        const QString kind = mistake_->label == Label::Blunder ? tr("a blunder") : mistake_->label == Label::Miss ? tr("a miss") : tr("a mistake");
        QStringList facts{fact(tr("Opponent:"), QString::fromStdString(mistake_->opponent))};
        if (!mistake_->played.empty())
            facts << fact(tr("Date:"), QString::fromStdString(mistake_->played));
        facts << fact(tr("Played:"), tr("%1, %2").arg(lineText(before, {mistake_->move}, 1), kind));
        if (puzzleDone_)
            facts << fact(tr("Best move in the review:"), lineText(before, {mistake_->best}, 1));
        info = facts.join(QStringLiteral("<br>"));
    } else if (puzzleIndex_ < 0) {
        info.clear();
    } else if (puzzleDone_) {
        const Puzzle &puzzle = puzzleSet()[size_t(puzzleIndex_)];
        QStringList themes;
        for (size_t t = 0; t < puzzleSet().themes().size(); ++t)
            if (puzzle.themes[t])
                themes << themeName(puzzleSet().themes()[t]);
        themes.sort(Qt::CaseInsensitive);
        info = QStringList{fact(tr("Rating:"), QString::number(puzzle.rating)), fact(tr("Lichess ID:"), QString::fromStdString(puzzle.id)),
                           fact(tr("Themes:"), themes.join(QStringLiteral(", ")))}
                   .join(QStringLiteral("<br>"));
    }
    // why: while solving, the last wrong move, with the move as a grey arrow; once the puzzle is over, the shown move, a
    // verdict only on the opponent's moves that lose chances
    const TextLook look = textLook(puzzleInfo_, palette().color(QPalette::Base));
    const auto noteAt = [this](int k, const MoveExplainer::Explanation &explanation) {
        return MoveExplainer::puzzleNote(sans_[size_t(k)], sideAt(k) == user_ || !explanation.label || *explanation.label <= Label::Good, explanation);
    };
    QString note;
    std::vector<ReasonArrow> arrows;
    Move tried{};
    if (!puzzleDone_ && !showingSolution_ && lastMoveWrong_ && wrongTry_ && stockfishInstalled_) {
        if (wrongTry_->explanation) {
            note = MoveExplainer::puzzleNote(wrongTry_->san, false, *wrongTry_->explanation);
            arrows = wrongTry_->explanation->arrows;
            tried = wrongTry_->move;
        } else if (mistake_) {
            note = tr("%1 is the move from the game. Checking why\u2026").arg(markMove(wrongTry_->san));
        } else {
            note = tr("%1 is not the puzzle's move. Checking why\u2026").arg(markMove(wrongTry_->san));
        }
    } else if (puzzleDone_) {
        const int k = shownPly() - 1;
        if (const auto found = puzzleNotes_.find(k); k >= 0 && found != puzzleNotes_.end()) {
            note = noteAt(k, found->second);
            arrows = found->second.arrows;
        }
        // the box as tall as the facts with the tallest note, measured as the notes come, so that the buttons above
        // stay in place while stepping through the moves
        if (puzzleNotes_.size() != notesMeasured_) {
            notesMeasured_ = puzzleNotes_.size();
            int tallest = puzzleInfo_->minimumHeight();
            for (const auto &[at, explanation] : puzzleNotes_)
                if (const QString atNote = noteAt(at, explanation); !atNote.isEmpty()) {
                    puzzleInfo_->setText(info + QStringLiteral("<br><br>") + richText(atNote, look));
                    tallest = std::max(tallest, puzzleInfo_->heightForWidth(puzzleInfo_->width()));
                }
            puzzleInfo_->setMinimumHeight(tallest);
        }
    }
    if (!note.isEmpty())
        info = puzzleDone_ ? info + QStringLiteral("<br><br>") + richText(note, look) : richText(note, look);
    puzzleInfo_->setText(info);
    showNoteArrows(arrows, tried);
    if (const QString sheet = sectionSheet("puzzleFacts"); puzzleFacts_->styleSheet() != sheet)
        puzzleFacts_->setStyleSheet(sheet);
    if (puzzleHint_ > 0 && puzzleTurn()) {
        const Move next = puzzleMoves_[size_t(board_.plies())];
        view_->setHint(next.from, puzzleHint_ >= 2 ? next.to : next.from);
    }
    // a mistake's right move with Stockfish's label
    if (!wrongMove_.isNull() && viewPly_ < 0 && !mistakeChecking()) {
        view_->setBadge(wrongMove_.to, Label::Miss);
    } else if (viewPly_ < 0 && !showingSolution_ && board_.plies() >= (mistake_ ? 1 : 2) && sideAt(board_.plies() - 1) == user_) {
        const auto note = puzzleNotes_.find(board_.plies() - 1);
        view_->setBadge(board_.lastMove().to, mistake_ && note != puzzleNotes_.end() && note->second.label ? *note->second.label : Label::Best);
    }
}

const std::vector<Course> &MainWindow::courses()
{
    static const std::vector<Course> read = [] {
        std::vector<Course> c;
        QFile file(QStringLiteral(":/courses/courses.txt"));
        if (file.open(QIODevice::ReadOnly) && !readCourses(file.readAll().toStdString(), c).empty())
            c.clear();
        return c;
    }();
    return read;
}

// The courses' list once, at the course of the last run, then the usual position without a line.
// the Study mode's topic last chosen
void MainWindow::studyClicked()
{
    if (studying())
        return;
    if (reviewing_)
        leaveReview();
    keepAnalysis();
    showTopic(topicChoice_->currentIndex());
}

// The Study mode's topic: the openings, or another topic's boxes and board, with no game; kept for the next run.
void MainWindow::showTopic(int index)
{
    QSettings().setValue("studyTopic", topicName(index));
    if (index == 0) {
        openingsClicked();
        return;
    }
    StudyTopic *topic = topics_[size_t(index - 1)];
    if (topic == topic_)
        return;
    keepLine();
    clearGame();
    stopStudy();
    view_->setPosition(board_, false);
    view_->setHint(-1, -1);
    view_->setThreat(-1, -1);
    view_->setBadge(-1);
    view_->setEvaluationBar(false);
    view_->setPlayers({}, std::nullopt);
    view_->setLighter(false);
    view_->clearMarks();
    showClocks();
    topic_ = topic;
    topic_->start();
    refresh();
}

void MainWindow::keepLine()
{
    if (!openings_ || lineIndex_ < 0 || keptLine_)
        return;
    std::string fen;
    keptLine_ = KeptLine{lineCourse_, lineIndex_, study_,      linePreview_, movesFromStart(board_, fen),
                         lineWrong_,  lineHint_,  lineHinted_, lineDone_};
}

void MainWindow::stopTopic()
{
    if (!topic_)
        return;
    topic_->stop();
    topic_ = nullptr;
}

// A study topic other than the openings: its status, the mode bar and the panel; the board is the topic's. Nothing
// to save or review.
void MainWindow::refreshTopic()
{
    showStatus(topic_->status(), false);
    refreshModeBar();
    refreshPanel();
    save_->setEnabled(false);
    statusSave_->setVisible(false);
    statusSaved_->setVisible(false);
    QFrame *notes = topic_->notesSection();
    if (const QString sheet = sectionSheet(qPrintable(notes->objectName())); notes->styleSheet() != sheet)
        notes->setStyleSheet(sheet);
    if (QLabel *label = topic_->notesLabel())
        label->setText(richText(topic_->notes(), textLook(label, palette().color(QPalette::Base))));
}

void MainWindow::refreshModeBar()
{
    QPushButton *mode = puzzles_ ? puzzlesButton_ : studying() ? studyButton_ : analysis_ || replay_ || reviewing_ ? analysisButton_ : playButton_;
    for (QPushButton *button : {playButton_, puzzlesButton_, studyButton_, analysisButton_}) {
        button->setChecked(button == mode);
        setAccent(button, button == mode);
    }
}

void MainWindow::openingsClicked()
{
    if (openings_)
        return;
    if (courseChoice_->count() == 0) {
        const QString savedName = QSettings().value("course").toString();
        const QSignalBlocker blocker(courseChoice_);
        std::string group;
        for (int c = 0; c < int(courses().size()); ++c) {
            const Course &course = courses()[size_t(c)];
            // a heading where the group changes, in bold, not to be chosen
            if (!course.group.empty() && course.group != group) {
                courseChoice_->addItem(QString::fromStdString(course.group));
                QStandardItem *heading = static_cast<QStandardItemModel *>(courseChoice_->model())->item(courseChoice_->count() - 1);
                heading->setFlags(Qt::NoItemFlags);
                QFont bold = courseChoice_->font();
                bold.setBold(true);
                heading->setFont(bold);
            }
            group = course.group;
            courseChoice_->addItem(sideMark(course.side), QString::fromStdString(course.name), c);
            courseChoice_->setItemData(courseChoice_->count() - 1, course.side == White ? tr("For White") : tr("For Black"), Qt::ToolTipRole);
        }
        const int saved = courseChoice_->findText(savedName);
        courseChoice_->setCurrentIndex(saved >= 0 ? saved : courseChoice_->findData(0));
    }
    // the line left before, as it was, the opponent's move to come after a moment
    if (keptLine_) {
        const KeptLine kept = *std::exchange(keptLine_, std::nullopt);
        startLine(kept.course, kept.line, kept.study, kept.preview);
        lineTimer_->stop();
        for (Move m : kept.moves) {
            sans_.push_back(QString::fromStdString(board_.san(m)));
            board_.makeMove(m);
        }
        lineWrong_ = kept.wrong;
        lineHint_ = kept.hint;
        lineHinted_ = kept.hinted;
        lineDone_ = kept.done;
        view_->setPosition(board_, false);
        if (!lineDone_ && !linePreview_ && board_.sideToMove() != user_)
            lineTimer_->start(puzzleDelayMs);
        refresh();
        return;
    }
    startLine(chosenCourse(), -1, Study::Learn);
    showCourse(chosenCourse());
}

int MainWindow::chosenCourse() const
{
    const QVariant course = courseChoice_->currentData();
    return course.isValid() ? course.toInt() : -1;
}

void MainWindow::chooseCourse(int course)
{
    if (const int row = courseChoice_->findData(course); row >= 0 && row != courseChoice_->currentIndex())
        courseChoice_->setCurrentIndex(row);
}

// A course's lines in the list, the first due one chosen, else the first new one, else the first; kept for the next
// run. A line only previewed gives way to the course's start.
void MainWindow::showCourse(int course)
{
    if (course < 0 || course >= int(courses().size()))
        return;
    const Course &shown = courses()[size_t(course)];
    QSettings().setValue("course", QString::fromStdString(shown.name));
    const QSignalBlocker blocker(courseLines_);
    courseLines_->clear();
    int chosen = -1, firstNew = -1;
    for (int i = 0; i < int(shown.lines.size()); ++i) {
        auto *item = new QTreeWidgetItem(courseLines_, {QString::fromStdString(shown.lines[size_t(i)].name), lineState(course, i)});
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        if (const auto found = lineReviews_.find({shown.name, shown.lines[size_t(i)].name});
            chosen < 0 && found != lineReviews_.end() && found->second && found->second->due <= today())
            chosen = i;
        if (firstNew < 0 && !learned(course, i))
            firstNew = i;
    }
    courseLines_->setCurrentItem(courseLines_->topLevelItem(chosen >= 0 ? chosen : std::max(firstNew, 0)));
    // high enough for the most lines of any course, up to 9 so that the column fits the default window; longer courses
    // scroll
    size_t most = 0;
    for (const Course &c : courses())
        most = std::max(most, c.lines.size());
    courseLines_->setFixedHeight(int(std::min<size_t>(most, 9)) * courseLines_->sizeHintForRow(0) + 2 * courseLines_->frameWidth());
    choosers_->setFixedHeight(openingsChooser_->sizeHint().height());
    if (openings_ && linePreview_ && lineCourse_ != course)
        startLine(course, -1, Study::Learn);
    else
        refresh();
}

// A line from the usual position, the user playing the course's side, the opponent's first move after a moment if it
// moves first; -1 for none, the board only. A line learned or practised is the one chosen in the list.
void MainWindow::startLine(int course, int line, Study study, bool preview)
{
    if (course < 0 || course >= int(courses().size()) || line >= int(courses()[size_t(course)].lines.size()))
        return;
    stopTopic();
    clearGame();
    openings_ = true;
    lineCourse_ = course;
    lineIndex_ = line;
    study_ = study;
    lineWrong_ = lineHint_ = 0;
    lineHinted_ = lineDone_ = false;
    linePreview_ = preview;
    user_ = courses()[size_t(course)].side;
    view_->setFlipped(user_ == Black);
    view_->clearMarks();
    view_->setPosition(board_, false);
    if (line >= 0 && (study == Study::Learn || study == Study::Practise)) {
        chooseCourse(course);
        const QSignalBlocker blocker(courseLines_);
        courseLines_->setCurrentItem(courseLines_->topLevelItem(line));
    }
    if (line >= 0 && user_ != board_.sideToMove() && !preview)
        lineTimer_->start(puzzleDelayMs);
    refresh();
}

void MainWindow::previewLine(int line)
{
    const int course = chosenCourse();
    if (line < 0 || (openings_ && linePreview_ && lineCourse_ == course && lineIndex_ == line))
        return;
    startLine(course, line, Study::Learn, true);
}

// no game, puzzle, review or analysis running: the usual position without moves
void MainWindow::clearGame()
{
    keepPlay();
    stopAnalysis();
    stopBot();
    stopReview();
    stopPuzzles();
    lineTimer_->stop();
    wrongTimer_->stop();
    wrongMove_ = {};
    clocks_.clear();
    stopClock();
    baseMs_ = 0;
    flagged_.reset();
    gameRatings_ = {0, 0};
    resigned_.reset();
    drawAgreed_ = false;
    clearDrawOffers();
    keptPath_.clear();
    historyError_.clear();
    replay_ = false;
    viewPly_ = -1;
    openingPlies_ = 0;
    rated_ = false;
    sans_.clear();
    board_ = Board();
    firstSide_ = board_.sideToMove();
    firstMoveNumber_ = board_.fullmoveNumber();
}

// A line learned in the chosen course, or in any, picked at random: of those due if any are.
void MainWindow::mixLine(bool all)
{
    std::vector<std::pair<int, int>> known, due;
    for (int c = 0; c < int(courses().size()); ++c) {
        if (!all && c != chosenCourse())
            continue;
        for (int l = 0; l < int(courses()[size_t(c)].lines.size()); ++l) {
            const auto found = lineReviews_.find({courses()[size_t(c)].name, courses()[size_t(c)].lines[size_t(l)].name});
            if (found == lineReviews_.end())
                continue;
            known.emplace_back(c, l);
            if (found->second && found->second->due <= today())
                due.emplace_back(c, l);
        }
    }
    const std::vector<std::pair<int, int>> &from = due.empty() ? known : due;
    if (from.empty())
        return;
    const auto [course, line] = from[size_t(QRandomGenerator::global()->bounded(int(from.size())))];
    startLine(course, line, all ? Study::MixAll : Study::MixCourse);
}

// The user's move in a line: the line's move plays on, the opponent's reply after a moment; another is shown, then
// taken back, and shows more of the line's move.
void MainWindow::lineMove(Move m)
{
    linePreview_ = false;
    const std::vector<Move> &moves = courses()[size_t(lineCourse_)].lines[size_t(lineIndex_)].moves;
    if (m != moves[size_t(board_.plies())]) {
        ++lineWrong_;
        lineHint_ = std::min(lineHint_ + 1, 2);
        showWrongMove(m);
        return;
    }
    lineHint_ = 0;
    play(m);
    if (board_.plies() == int(moves.size()))
        lineFinished();
    else
        lineTimer_->start(puzzleDelayMs);
    refresh();
}

// the opponent's move in a line
void MainWindow::lineStep()
{
    if (!openings_ || lineIndex_ < 0 || lineDone_ || board_.sideToMove() == user_)
        return;
    const std::vector<Move> &moves = courses()[size_t(lineCourse_)].lines[size_t(lineIndex_)].moves;
    wrongTimer_->stop();
    wrongMove_ = {};
    play(moves[size_t(board_.plies())]);
    if (board_.plies() == int(moves.size()))
        lineFinished();
    refresh();
}

// The line's result, for when it comes back: learned, or practised the first time, comes back after the first wait;
// practised again, it goes on as a missed puzzle does, right without a wrong move or a hint. Kept for the next run;
// the line chosen in the list.
void MainWindow::lineFinished()
{
    lineDone_ = true;
    const Course &course = courses()[size_t(lineCourse_)];
    const std::pair<std::string, std::string> key{course.name, course.lines[size_t(lineIndex_)].name};
    const auto found = lineReviews_.find(key);
    lineReviews_[key] = study_ == Study::Learn || found == lineReviews_.end() ? reviewed(std::nullopt, false, today())
                                                                              : reviewed(found->second, lineWrong_ == 0 && !lineHinted_, today());
    saveLineReviews();
    if (study_ != Study::Learn && board_.result() == Result::Ongoing)
        sounds_->play(Sound::Notify);
    chooseCourse(lineCourse_);
    const QSignalBlocker blocker(courseLines_);
    courseLines_->setCurrentItem(courseLines_->topLevelItem(lineIndex_));
}

void MainWindow::saveLineReviews()
{
    QStringList entries;
    for (const auto &[name, review] : lineReviews_)
        entries << QString::fromStdString(name.first) + '\t' + QString::fromStdString(name.second) + (review ? '\t' + reviewFields(*review) : QString());
    QSettings().setValue("courseLines", entries);
}

// The opening of a game played here against the courses of the user's side with a line learned, once per game, with
// Settings > Analysis and review > Opening check on: where the user's move left them, the first learned line of each
// course there is due in Study today; a due line played to its end counts as practised without a mistake.
void MainWindow::checkOpenings()
{
    if (courseChecked_ || !courseCheck_->isChecked() || puzzles_ || studying() || analysis_ || replay_)
        return;
    courseChecked_ = true;
    std::vector<int> chosen;
    for (int c = 0; c < int(courses().size()); ++c)
        for (int l = 0; l < int(courses()[size_t(c)].lines.size()); ++l)
            if (courses()[size_t(c)].side == user_ && learned(c, l)) {
                chosen.push_back(c);
                break;
            }
    std::string fen;
    CourseResult result{movesFromStart(board_, fen), openingPlies_, {}, {}};
    Board start;
    start.setFen(fen);
    result.follow = followCourses(courses(), chosen, user_, start, result.moves, openingPlies_);
    if (result.follow.following.empty())
        return;
    const auto key = [](int c, int l) { return std::pair{courses()[size_t(c)].name, courses()[size_t(c)].lines[size_t(l)].name}; };
    if (result.follow.left >= 0 && sideAt(result.follow.left) == user_)
        for (const auto &[c, lines] : result.follow.leftLines)
            for (int l : lines)
                if (const auto found = lineReviews_.find(key(c, l)); found != lineReviews_.end()) {
                    found->second = Review{today(), 0};
                    result.due.push_back({c, l});
                    break;
                }
    bool practised = false;
    for (const CourseFollow::Finished &f : result.follow.finished)
        if (const auto found = lineReviews_.find(key(f.course, f.line)); found != lineReviews_.end() && found->second && found->second->due <= today()) {
            found->second = reviewed(found->second, true, today());
            practised = true;
        }
    if (!result.due.empty() || practised)
        saveLineReviews();
    courseResult_ = result;
}

const MainWindow::CourseResult *MainWindow::reviewedCourses() const
{
    if (!reviewing_ || replay_ || !courseResult_)
        return nullptr;
    std::string fen;
    return movesFromStart(board_, fen) == courseResult_->moves ? &*courseResult_ : nullptr;
}

void MainWindow::addCourseFacts(Comment &comment, int i) const
{
    const CourseResult *result = reviewedCourses();
    if (!result || i < result->startPly || i - result->startPly >= int(result->follow.following.size()))
        return;
    const CourseFollow &follow = result->follow;
    const auto name = [](int c) { return QString::fromStdString(courses()[size_t(c)].name); };
    const auto lineName = [](int c, int l) { return QString::fromStdString(courses()[size_t(c)].lines[size_t(l)].name); };
    const Board before = positionAt(i);
    if (i == follow.left && sideAt(i) == user_) {
        // each course's move there, its first line's, with the note and its arrows; then the lines made due
        QStringList moves, tips;
        for (const auto &[c, lines] : follow.leftLines) {
            const Course &course = courses()[size_t(c)];
            const CourseLine &line = course.lines[size_t(lines.front())];
            Board board;
            if (!line.fen.empty())
                board.setFen(line.fen);
            Move m{};
            for (Move next : line.moves) {
                if (positionKey(board) == positionKey(before)) {
                    m = next;
                    break;
                }
                board.makeMove(next);
            }
            const QString move = lineText(before, {m}, 1);
            moves << tr("%1 %2").arg(name(c), move);
            const std::string note = course.note(before, m);
            tips << tr("The %1 course plays %2 here.").arg(name(c), move) + (note.empty() ? QString() : ' ' + QString::fromStdString(note));
            for (const NoteArrow &a : course.noteArrows(before, m))
                comment.arrows.push_back({a.color == 'R' ? ReasonArrow::Kind::Threat : a.color == 'G' ? ReasonArrow::Kind::Defence : ReasonArrow::Kind::Plan,
                                          a.from, a.to});
            if (follow.leftLines.size() == 1)
                moves = QStringList{tr("%1 plays %2").arg(name(c), move)};
        }
        comment.course = moves.join(QStringLiteral(", "));
        for (const auto &[c, l] : result->due)
            tips << tr("The line \u201c%1\u201d of the %2 course is due in Study today.").arg(lineName(c, l), name(c));
        comment.courseTip = tips.join('\n');
    } else if (i == follow.left) {
        QStringList names;
        for (const auto &left : follow.leftLines)
            names << name(left.first);
        const QString move = lineText(before, {result->moves[size_t(i)]}, 1);
        comment.course = tr("Maia-3 left %1").arg(names.join(QStringLiteral(", ")));
        comment.courseTip = names.size() == 1 ? tr("%1 is not in the %2 course. Nothing is counted against you.").arg(move, names.front())
                                              : tr("%1 is not in the courses %2. Nothing is counted against you.").arg(move, names.join(QStringLiteral(", ")));
    } else if (const std::vector<int> &following = follow.following[size_t(i - result->startPly)]; !following.empty()) {
        // the courses the game is in, and the lines it reached the end of
        QStringList names, ends;
        for (int c : following)
            names << name(c);
        comment.course = names.join(QStringLiteral(", "));
        for (const CourseFollow::Finished &f : follow.finished)
            if (f.ply == i)
                ends << tr("The end of the line \u201c%1\u201d of the %2 course.").arg(lineName(f.course, f.line), name(f.course));
        if (!ends.isEmpty()) {
            comment.course = tr("%1 (end of a line)").arg(comment.course);
            comment.courseTip = ends.join('\n');
        }
    }
}

// Learning, the next new line after this one, or the next if all are learned; practising, the next; mixed, another.
void MainWindow::nextLineClicked()
{
    if (lineIndex_ < 0)
        return;
    if (study_ == Study::MixCourse || study_ == Study::MixAll) {
        mixLine(study_ == Study::MixAll);
        return;
    }
    const int count = int(courses()[size_t(lineCourse_)].lines.size());
    int next = (lineIndex_ + 1) % count;
    for (int i = 1; study_ == Study::Learn && i <= count; ++i)
        if (!learned(lineCourse_, (lineIndex_ + i) % count)) {
            next = (lineIndex_ + i) % count;
            break;
        }
    startLine(lineCourse_, next, study_);
}

// The piece of the line's next move, or once it is shown the move; the line counts as missed.
void MainWindow::lineHintClicked()
{
    if (!lineTurn() || study_ == Study::Learn || lineHint_ >= 2)
        return;
    lineHinted_ = true;
    ++lineHint_;
    refresh();
}

// out of the Study mode: no line, no other topic
void MainWindow::stopStudy()
{
    keepLine();
    stopTopic();
    view_->setNoteArrows({});
    openings_ = false;
    lineCourse_ = lineIndex_ = -1;
    lineDone_ = false;
    lineTimer_->stop();
    wrongTimer_->stop();
    wrongMove_ = {};
}

bool MainWindow::lineTurn() const
{
    return openings_ && lineIndex_ >= 0 && !lineDone_ && wrongMove_.isNull() && !lineTimer_->isActive() && viewPly_ < 0 &&
           board_.sideToMove() == user_;
}

MainWindow::Status MainWindow::lineStatus() const
{
    if (lineIndex_ < 0)
        return {tr("Choose a line"), {tr("Learn a new line or practise one you know.")}, Tone::Neutral, QStringLiteral("i")};
    const bool learn = study_ == Study::Learn;
    if (lineDone_) {
        const Course &course = courses()[size_t(lineCourse_)];
        const std::optional<Review> &review = lineReviews_.at({course.name, course.lines[size_t(lineIndex_)].name});
        const long long days = review ? review->due - today() : 0;
        const QString back = !review ? tr("Mastered.") : days <= 1 ? tr("Due again tomorrow.") : tr("Due again in %1 days.").arg(days);
        if (learn)
            return {tr("Line learned"), {tr("Next: practise the line from memory."), back}, Tone::Good, QStringLiteral("\u2713")};
        if (lineWrong_ == 0 && !lineHinted_)
            return {tr("Line done!"), {tr("Without a wrong move."), back}, Tone::Good, QStringLiteral("\u2713")};
        const QString how = lineWrong_ == 0 ? tr("With a hint.") : lineWrong_ == 1 ? tr("With 1 wrong move.") : tr("With %1 wrong moves.").arg(lineWrong_);
        return {tr("Line done"), {how, back}, Tone::Draw, QStringLiteral("\u2713")};
    }
    const QString hinted = lineHint_ >= 2 ? tr("Hint: the move is marked with an arrow.") : tr("Hint: the piece is circled.");
    if (!wrongMove_.isNull())
        return {tr("Wrong move"), {learn ? tr("Play the move marked with the arrow.") : hinted}, Tone::Bad, QStringLiteral("\u00d7")};
    if (board_.sideToMove() != user_)
        return board_.plies() > 0 ? Status{tr("Right"), {tr("Keep going…")}, Tone::Good, QStringLiteral("\u2713")}
               : linePreview_     ? Status{tr("Press Learn or Practise"), {tr("The opponent moves first in this line.")}, Tone::Neutral, QStringLiteral("i")}
                                  : Status{tr("Your opponent's move…"), {}, Tone::Busy, {}, opposite(user_)};
    QStringList details;
    if (learn)
        details << tr("Play the move marked with the arrow.");
    else if (lineHint_ > 0)
        details << hinted;
    else if (study_ == Study::Practise)
        details << tr("Play the line's move from memory.");
    else
        details << tr("Play the %1.").arg(QString::fromStdString(courses()[size_t(lineCourse_)].name)) << tr("The line is picked from those you learned.");
    return {tr("Your move"), details, Tone::Good, {}, user_};
}

QString MainWindow::lineNoteText(const Course &course, const CourseLine &line, int first) const
{
    QStringList notes;
    Board board;
    for (int i = 0; i <= first + 1 && i < int(line.moves.size()); ++i) {
        const Move m = line.moves[size_t(i)];
        if (i >= first)
            if (const std::string note = course.note(board, m); !note.empty())
                notes << markMove(QStringLiteral("%1%2 %3")
                                      .arg(board.fullmoveNumber())
                                      .arg(board.sideToMove() == White ? "." : "...")
                                      .arg(QString::fromStdString(board.san(m)))) +
                             ' ' + QString::fromStdString(note);
        board.makeMove(m);
    }
    return notes.join('\n');
}

std::vector<NoteArrow> MainWindow::lineNoteArrows(const Course &course, const CourseLine &line, int first) const
{
    std::vector<NoteArrow> arrows;
    Board board;
    for (int i = 0; i <= first + 1 && i < int(line.moves.size()); ++i) {
        if (i >= first)
            for (const NoteArrow &a : course.noteArrows(board, line.moves[size_t(i)]))
                arrows.push_back(a);
        board.makeMove(line.moves[size_t(i)]);
    }
    return arrows;
}

int MainWindow::lineNoteFirst() const
{
    return board_.plies() - (study_ == Study::Learn && !lineDone_ && board_.sideToMove() == user_ ? 1 : 2);
}

QString MainWindow::lineState(int course, int line) const
{
    const auto found = lineReviews_.find({courses()[size_t(course)].name, courses()[size_t(course)].lines[size_t(line)].name});
    if (found == lineReviews_.end())
        return tr("New");
    if (!found->second)
        return tr("Mastered");
    const long long days = found->second->due - today();
    return days <= 0 ? tr("Due") : days == 1 ? tr("Tomorrow") : tr("In %1 days").arg(days);
}

bool MainWindow::learned(int course, int line) const
{
    return lineReviews_.contains({courses()[size_t(course)].name, courses()[size_t(course)].lines[size_t(line)].name});
}

// The line box, the courses with how many of their lines are learned and the chosen course's lines with their
// states, and the note: the line's notes, else what the line is about, or in a mixed line before its end or without
// a line what the course is about. On the board a wrong move crossed out, the line's move made with the book's
// badge, and the move to play: its arrow while learning, else after wrong tries or hints its piece, then the move.
void MainWindow::refreshOpenings()
{
    if (!openings_)
        return;
    const bool running = lineIndex_ >= 0, mixed = study_ == Study::MixCourse || study_ == Study::MixAll;
    lineHintButton_->setEnabled(lineTurn() && study_ != Study::Learn && lineHint_ < 2);
    lineAgain_->setEnabled(running);
    nextLine_->setEnabled(lineDone_);
    nextLine_->setToolTip(study_ == Study::Learn ? tr("Learn the next new line")
                          : mixed                ? tr("Another line you learned, picked at random")
                                                 : tr("Practise the next line"));
    linePlayOn_->setEnabled(lineDone_ && maiaInstalled_);
    bool anyLearned = false;
    int allDue = 0;
    for (int c = 0; c < int(courses().size()); ++c) {
        const Course &course = courses()[size_t(c)];
        int count = 0;
        for (int l = 0; l < int(course.lines.size()); ++l)
            count += learned(c, l);
        anyLearned = anyLearned || count > 0;
        const int due = dueLines(c);
        allDue += due;
        const QString name = QString::fromStdString(course.name);
        courseChoice_->setItemText(courseChoice_->findData(c), due == 0 ? tr("%1 (%2 of %3)").arg(name).arg(count).arg(course.lines.size())
                                               : tr("%1 (%2 of %3, %4 due)").arg(name).arg(count).arg(course.lines.size()).arg(due));
        if (c == chosenCourse())
            mixCourse_->setEnabled(count > 0);
    }
    // the open list as wide as its longest entry, measured as the style measures a menu item with an icon
    int widest = 0;
    for (int i = 0; i < courseChoice_->count(); ++i) {
        QStyleOptionMenuItem item;
        item.initFrom(courseChoice_->view());
        item.text = courseChoice_->itemText(i);
        item.icon = courseChoice_->itemIcon(i);
        item.maxIconWidth = courseChoice_->iconSize().width() + 4;
        const QSize text(courseChoice_->view()->fontMetrics().horizontalAdvance(item.text), courseChoice_->view()->fontMetrics().height());
        widest = std::max(widest, style()->sizeFromContents(QStyle::CT_MenuItem, &item, text, courseChoice_->view()).width());
    }
    auto *popup = static_cast<QFrame *>(courseChoice_->view()->parentWidget());
    popup->setMinimumWidth(widest + 2 * (popup->frameWidth() + courseChoice_->view()->frameWidth()));
    mixAll_->setEnabled(anyLearned);
    const QString mixAll = tr("A line you learned in any course, picked at random, a due one first");
    mixAll_->setToolTip(allDue == 0 ? mixAll : allDue == 1 ? mixAll + '\n' + tr("1 line due") : mixAll + '\n' + tr("%1 lines due").arg(allDue));
    const int shownCourse = chosenCourse();
    for (int i = 0; shownCourse >= 0 && i < courseLines_->topLevelItemCount(); ++i)
        courseLines_->topLevelItem(i)->setText(1, lineState(shownCourse, i));

    const Course &course = courses()[size_t(running ? lineCourse_ : std::max(shownCourse, 0))];
    QString note = QString::fromStdString(course.about);
    if (running) {
        const CourseLine &line = course.lines[size_t(lineIndex_)];
        if (const QString notes = lineNoteText(course, line, lineNoteFirst()); !notes.isEmpty())
            note = notes;
        else if (!mixed || lineDone_)
            note = QString::fromStdString(line.about);
    }
    if (const QString text = richText(note, textLook(lineNote_, palette().color(QPalette::Base))); lineNote_->text() != text) {
        lineNote_->setText(text);
        lineNoteScroll_->verticalScrollBar()->setValue(0);
    }
    if (const QString sheet = sectionSheet("lineFacts"); lineFacts_->styleSheet() != sheet)
        lineFacts_->setStyleSheet(sheet);
    // the notes' arrows, faint under the move to play, while the board shows the line's latest position: green
    // protects, red attacks, yellow is a plan
    std::vector<BoardView::Arrow> arrows;
    if (running && viewPly_ < 0)
        for (const NoteArrow &a : lineNoteArrows(course, course.lines[size_t(lineIndex_)], lineNoteFirst()))
            arrows.push_back({a.from, a.to,
                              a.color == 'G'   ? QColor(21, 120, 27, 75)
                              : a.color == 'R' ? QColor(200, 40, 40, 75)
                              : a.color == 'Y' ? QColor(225, 160, 0, 90)
                                               : QColor(40, 110, 200, 75)});
    view_->setNoteArrows(arrows);
    if (!running || viewPly_ >= 0)
        return;
    if (!wrongMove_.isNull())
        view_->setBadge(wrongMove_.to, Label::Miss);
    else if (board_.plies() > 0 && sideAt(board_.plies() - 1) == user_)
        view_->setBadge(board_.lastMove().to, Label::Book);
    if (lineTurn()) {
        const Move next = course.lines[size_t(lineIndex_)].moves[size_t(board_.plies())];
        const int shown = study_ == Study::Learn ? 2 : lineHint_;
        if (shown > 0)
            view_->setHint(next.from, shown >= 2 ? next.to : next.from, true);
    }
}

bool MainWindow::botThinking() const
{
    return botDelay_->isActive() || maia_->busy() || judging_ != Judging::None;
}

void MainWindow::moveChosen(int from, int to)
{
    // a move of the game, one tried again in an earlier position of the review, or one in the review's shown position
    if (topic_)
        return;
    const bool retrying = retryPly_ >= 0;
    if (puzzles_     ? !puzzleTurn()
        : openings_ ? !lineTurn()
        : analysis_ ? editing_
        : retrying  ? !retryMove_.isNull()
        : reviewing_ || replay_ ? false
                    : botThinking() || resigned_ || drawAgreed_ || !wrongMove_.isNull() || board_.sideToMove() != user_)
        return;
    Board position = retrying ? positionAt(retryPly_) : analysis_ || reviewing_ || replay_ ? shownBoard() : board_;
    std::vector<Move> matching;
    for (Move m : position.legalMoves())
        if (m.from == from && m.to == to)
            matching.push_back(m);
    if (matching.empty())
        return;
    Move move = matching.front();
    if (matching.size() > 1) {
        const int promotion = askPromotion(to, position.sideToMove());
        if (!promotion) {
            refresh();
            return;
        }
        for (Move m : matching)
            if (m.promotion == promotion)
                move = m;
    }
    if (puzzles_) {
        puzzleMove(move);
        return;
    }
    if (openings_) {
        lineMove(move);
        return;
    }
    if (retrying) {
        tryMove(move);
        return;
    }
    if (analysis_) {
        analysisMove(move);
        return;
    }
    if (reviewing_) {
        branchMove(move);
        return;
    }
    // a move in an opened game: the analysis board from the shown position
    if (replay_) {
        startAnalysis(false);
        analysisMove(move);
        return;
    }
    // the time may have run out while the promotion menu was open; the first move starts the waiting game
    if (gameOver())
        return;
    if (waiting_) {
        if (!closeAnalysis(Closing::NewGame)) {
            view_->setPosition(board_, false);
            refresh();
            return;
        }
        beginGame();
    }
    userMove(move);
}

// the user's move in a game, and the opponent's reply
void MainWindow::userMove(Move m)
{
    opponentOffer_ = userOffered_ = false;
    play(m);
    startBotIfItsTurn();
}

int MainWindow::askPromotion(int to, Color side)
{
    // a column of square-sized buttons starting on the promotion square, the queen there, going toward the middle of
    // the board: up from the bottom row
    QMenu menu(this);
    menu.setObjectName("promotion");
    const QRectF square = view_->squareRect(to);
    auto *column = new QWidget;
    auto *layout = new QVBoxLayout(column);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    int chosen = NoPiece;
    const struct {
        PieceType type;
        QString name;
    } choices[] = {{Queen, tr("Queen")}, {Rook, tr("Rook")}, {Bishop, tr("Bishop")}, {Knight, tr("Knight")}};
    const bool up = (rankOf(to) == 0) != view_->flipped();
    for (int k = 0; k < 4; ++k) {
        const auto &c = choices[up ? 3 - k : k];
        auto *button = new QToolButton;
        button->setAutoRaise(true);
        button->setToolTip(c.name);
        button->setIcon(QIcon(piecePixmap(makePiece(side, c.type), int(square.width()), devicePixelRatioF())));
        button->setIconSize(square.size().toSize() * 0.9);
        connect(button, &QToolButton::clicked, &menu, [&menu, &chosen, type = c.type] {
            chosen = type;
            menu.close();
        });
        layout->addWidget(button);
    }
    auto *action = new QWidgetAction(&menu);
    action->setDefaultWidget(column);
    menu.addAction(action);
    menu.exec(view_->mapToGlobal(square.topLeft().toPoint()) - QPoint(0, up ? menu.sizeHint().height() - int(square.height()) : 0));
    return chosen;
}

void MainWindow::play(Move m)
{
    // any move ends the wait of a premove; the opponent's starts the wait of the next one
    premoveDelay_->stop();
    // the mover's clock stops, and gets the increment unless the move comes after its time ran out
    const Color mover = board_.sideToMove();
    const bool timed = clockSide_ == mover;
    stopClock();
    if (timed && timeLeft_[mover] <= 0) {
        flag(mover);
        return;
    }
    sans_.push_back(QString::fromStdString(board_.san(m)));
    // on the analysis board the side at the bottom sounds as the user's
    const bool byUser = analysis_ ? mover == (view_->flipped() ? Black : White) : mover == user_;
    board_.makeMove(m);
    if (timed)
        timeLeft_[mover] += incrementMs_;
    if (baseMs_ > 0)
        clocks_.push_back(double(timeLeft_[mover]) / 1000);
    if (!byUser && askedElo_ >= 0)
        ratedElo_ = ratedElo_ < 0 || ratedElo_ == askedElo_ ? askedElo_ : 0;
    startClock();
    if (board_.result() != Result::Ongoing) {
        rateGame();
        keepGame();
        checkOpenings();
    }
    for (Sound s : soundsAfterMove(board_, byUser))
        sounds_->play(s);
    // the premoves that can no longer be made go, with the ones after them
    premoves_.resize(size_t(board_.possiblePremoves(user_, premoves_)));
    refresh();
    if (!byUser && !premoves_.empty())
        premoveDelay_->start(view_->animating() ? animation_->checkedAction()->data().toInt() : 0);
}

// the first premove, once the opponent's piece has landed, if it is legal now; if not, all of them go
void MainWindow::playPremove()
{
    if (premoves_.empty())
        return;
    const Move premove = premoves_.front();
    premoves_.erase(premoves_.begin());
    if (!gameOver() && viewPly_ < 0 && board_.sideToMove() == user_ && !botThinking())
        for (Move m : board_.legalMoves())
            if (m.from == premove.from && m.to == premove.to && (m.promotion == NoPiece || m.promotion == Queen)) {
                userMove(m);
                return;
            }
    premoves_.clear();
    refresh();
}

void MainWindow::startBotIfItsTurn()
{
    if (waiting_ || botThinking() || board_.sideToMove() == user_ || gameOver())
        return;
    botClock_.start();
    maiaError_.clear();
    thinkingMs_.reset();
    if (drawsOn())
        judge(Judging::Turn);
    std::string fen;
    QStringList moves;
    for (Move m : movesFromStart(board_, fen))
        moves << QString::fromStdString(uciName(m));
    askedElo_ = maiaElo();
    // a lichess player's time for the move, at most a quarter of the clock
    if (humanTime_->isChecked() && baseMs_ > 0) {
        const Color side = board_.sideToMove();
        const double z = std::normal_distribution<double>()(*QRandomGenerator::global());
        const double seconds = humanMoveSeconds(double(timeLeft(side)) / 1000, board_.plies(), askedElo_, int(board_.legalMoves().size()),
                                                board_.inCheck(), z);
        thinkingMs_ = std::min<qint64>(std::llround(seconds * 1000), timeLeft(side) / 4);
    }
    maia_->go(QString::fromStdString(fen), moves);
    refresh();
}

// Maia-3's move, held back until the reply delay has passed, or within its clock until the delay or its time for a
// move; with human-like thinking time until that has passed
void MainWindow::botMoved(Move m)
{
    // held until Stockfish has judged the position
    if (judging_ == Judging::Turn) {
        heldMove_ = m;
        return;
    }
    const qint64 shortest = thinkingMs_ ? *thinkingMs_ : std::min<qint64>(delay_->checkedAction()->data().toInt(), moveBudgetMs());
    const qint64 wait = shortest - botClock_.elapsed();
    if (wait > 0) {
        botMove_ = m;
        botDelay_->start(int(wait));
        return;
    }
    play(m);
}

void MainWindow::stopBot()
{
    botDelay_->stop();
    premoveDelay_->stop();
    premoves_.clear();
    maia_->cancel();
    judge_->clear();
    judging_ = Judging::None;
    heldMove_.reset();
}

void MainWindow::takeBack()
{
    stopBot();
    clearDrawOffers();
    viewPly_ = -1;
    if (userMoves() == 0) {
        refresh();
        return;
    }
    rated_ = false;
    // back to the user's last move, taking back the bot's reply too
    do {
        board_.unmakeMove();
        sans_.pop_back();
    } while (board_.sideToMove() != user_);
    // the clocks as they were after the moves before
    if (baseMs_ > 0) {
        stopClock();
        clocks_.resize(std::min(clocks_.size(), size_t(board_.plies())));
        timeLeft_ = {baseMs_, baseMs_};
        for (int i = 0; i < int(clocks_.size()); ++i)
            timeLeft_[sideAt(i)] = std::llround(clocks_[i] * 1000);
        flagged_.reset();
        startClock();
    }
    refresh();
}

void MainWindow::resign()
{
    if (gameOver())
        return;
    const auto answer = QMessageBox::question(this, tr("Resign"), tr("Resign this game?"),
                                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    // the bot may have ended the game while the question was open
    if (answer != QMessageBox::Yes || gameOver())
        return;
    stopBot();
    stopClock();
    resigned_ = user_;
    rateGame();
    keepGame();
    checkOpenings();
    sounds_->play(Sound::GameEnd);
    refresh();
}

bool MainWindow::drawsOn() const
{
    return drawsResign_->isChecked();
}

void MainWindow::judge(Judging kind)
{
    std::string fen;
    QStringList moves;
    for (Move m : movesFromStart(board_, fen))
        moves << QString::fromStdString(uciName(m));
    judging_ = kind;
    judge_->evaluateLine(++judgeId_, QString::fromStdString(fen), moves);
}

void MainWindow::judged(std::optional<Score> score)
{
    const Judging kind = std::exchange(judging_, Judging::None);
    const int pieces = pieceCount(board_);
    // the user's offer, judged with the user to move: taken where the score is level or better for the user
    if (kind == Judging::Offer) {
        if (score && acceptsDraw({score->mate, -score->value}, pieces)) {
            agreeDraw();
            return;
        }
        userOffered_ = score.has_value();
        refresh();
        return;
    }
    // the opponent's turn: it resigns instead of moving, or offers a draw with its move
    const DrawOrResign::Verdict verdict = score ? drawOrResign_.turn(*score, pieces) : DrawOrResign::Verdict::Play;
    if (verdict == DrawOrResign::Verdict::Resign) {
        resigned_ = board_.sideToMove();
        endByDecision();
        return;
    }
    opponentOffer_ = verdict == DrawOrResign::Verdict::OfferDraw;
    if (heldMove_)
        botMoved(*std::exchange(heldMove_, std::nullopt));
    refresh();
}

void MainWindow::offerDrawClicked()
{
    if (opponentOffer_) {
        agreeDraw();
        return;
    }
    userOffered_ = true;
    judge(Judging::Offer);
    refresh();
}

void MainWindow::agreeDraw()
{
    drawAgreed_ = true;
    endByDecision();
}

void MainWindow::endByDecision()
{
    stopBot();
    stopClock();
    clearDrawOffers();
    rateGame();
    keepGame();
    checkOpenings();
    sounds_->play(Sound::GameEnd);
    refresh();
}

void MainWindow::clearDrawOffers()
{
    opponentOffer_ = userOffered_ = false;
    drawOrResign_ = {};
}

void MainWindow::rateGame()
{
    if (!rated_ || ratedElo_ <= 0 || userMoves() == 0)
        return;
    rated_ = false;
    const double score = userScore();
    maiaRating_ = rated(maiaRating_, ratedElo_, 0, score);
    QSettings saved;
    saved.setValue("maiaRating", maiaRating_.value);
    saved.setValue("maiaDeviation", maiaRating_.deviation);
    refreshLevel();
}

int MainWindow::maiaElo() const
{
    const int chosen = maiaElo_->currentData().toInt();
    return chosen > 0 ? chosen : std::clamp(int(std::lround(maiaRating_.value)), 600, 2600);
}

// the user's level as a choice of rating, and Maia-3's rating if it plays at it
void MainWindow::refreshLevel()
{
    const bool provisional = maiaRating_.deviation >= provisionalDeviation;
    maiaElo_->setItemText(0, tr("Your level (%1%2)").arg(std::lround(maiaRating_.value)).arg(provisional ? QStringLiteral("?") : QString()));
    maiaElo_->setToolTip(tr("Maia-3 plays like a player of this rating. Your level follows your results against Maia-3, and a "
                            "question mark after the rating means the rating is still provisional."));
    if (maiaElo_->currentData().toInt() == 0)
        maia_->setElo(maiaElo());
}

bool MainWindow::gameOver()
{
    return replay_ || puzzles_ || studying() || analysis_ || resigned_ || drawAgreed_ || flagged_ || board_.result() != Result::Ongoing;
}

double MainWindow::userScore()
{
    if (resigned_)
        return *resigned_ == user_ ? 0 : 1;
    if (drawAgreed_)
        return 0.5;
    if (flagged_)
        return !board_.canMate(opposite(*flagged_)) ? 0.5 : *flagged_ == user_ ? 0 : 1;
    if (board_.result() == Result::Checkmate)
        return board_.sideToMove() == user_ ? 0 : 1;
    return 0.5;
}

qint64 MainWindow::timeLeft(Color side) const
{
    return timeLeft_[side] - (clockSide_ == side ? turnClock_.elapsed() : 0);
}

void MainWindow::setTimeLeft(Color side, qint64 ms)
{
    timeLeft_[side] = ms + (clockSide_ == side ? turnClock_.elapsed() : 0);
    tickClock();
}

void MainWindow::startClock()
{
    stopClock();
    if (baseMs_ > 0 && !replay_ && !puzzles_ && !gameOver() && board_.plies() >= openingPlies_ + 2) {
        clockSide_ = board_.sideToMove();
        turnClock_.start();
    }
    tickClock();
}

void MainWindow::stopClock()
{
    if (clockSide_)
        timeLeft_[*clockSide_] = timeLeft(*clockSide_);
    clockSide_.reset();
    clockTimer_->stop();
}

void MainWindow::tickClock()
{
    if (clockSide_) {
        const qint64 left = timeLeft(*clockSide_);
        if (left <= 0) {
            flag(*clockSide_);
            return;
        }
        // again when its face changes: each second, under 10 s each tenth
        clockTimer_->start(int(left < 10000 ? left % 100 + 1 : left % 1000 + 1));
        if (*clockSide_ == user_ && left < 10000 && !warned_) {
            warned_ = true;
            sounds_->play(Sound::TenSeconds);
        }
    }
    if (timeLeft(user_) > 15000)
        warned_ = false;
    showClocks();
}

// the clocks of the game being played; while reviewing or replaying a game with clock times, each side's after its
// last move before the shown position, the time control's before its first
void MainWindow::showClocks()
{
    const bool past = replay_ || reviewing_;
    if (puzzles_ || (past ? clocks_.empty() : baseMs_ == 0)) {
        view_->setClocks(std::nullopt);
        return;
    }
    if (!past) {
        view_->setClocks(std::array{timeLeft(White), timeLeft(Black)}, clockSide_);
        return;
    }
    std::array<qint64, 2> left{baseMs_ > 0 ? baseMs_ : -1, baseMs_ > 0 ? baseMs_ : -1};
    for (int i = 0; i < std::min(shownPly(), int(clocks_.size())); ++i)
        if (clocks_[i] >= 0)
            left[sideAt(i)] = std::llround(clocks_[i] * 1000);
    view_->setClocks(left);
}

void MainWindow::flag(Color side)
{
    stopBot();
    stopClock();
    timeLeft_[side] = 0;
    flagged_ = side;
    rateGame();
    keepGame();
    checkOpenings();
    sounds_->play(Sound::GameEnd);
    refresh();
}

qint64 MainWindow::moveBudgetMs() const
{
    return clockSide_ && *clockSide_ != user_ ? searchBudgetMs(timeLeft_[*clockSide_], incrementMs_) : std::numeric_limits<qint64>::max();
}

// the user's moves after the opening's
int MainWindow::userMoves() const
{
    int count = 0;
    for (int ply = openingPlies_; ply < board_.plies(); ++ply)
        count += (ply % 2 == 0 ? firstSide_ : opposite(firstSide_)) == user_;
    return count;
}

// how a label shows marked texts and moves, on that background
TextLook MainWindow::textLook(const QLabel *label, const QColor &background) const
{
    return {label->font(), label->palette().color(label->foregroundRole()), background, devicePixelRatioF(), pieceIcons_->isChecked()};
}

// The status in its card: the border in the tone's colour over a tint of it, neutral in a review, and the mark in a
// circle of the tone's colour, or the king on a round light square.
void MainWindow::showStatus(const Status &status, bool review)
{
    const QColor base = palette().color(QPalette::Base);
    const auto color = [&](Tone tone) {
        switch (tone) {
        case Tone::Good:
            return QColor(61, 154, 70);
        case Tone::Busy:
            return QColor(92, 139, 176);
        case Tone::Bad:
            return QColor(211, 58, 58);
        case Tone::Draw:
            return QColor(140, 140, 140);
        default:
            return mix(base, palette().color(QPalette::Text), 0.4);
        }
    };
    const QColor edge = color(review ? Tone::Neutral : status.tone);
    const QString sheet = QStringLiteral("#statusCard { border: %1px solid %2; border-radius: 6px; background-color: %3; }")
                              .arg(commentBorder)
                              .arg(edge.name(), mix(base, edge, 0.15).name());
    if (statusCard_->styleSheet() != sheet)
        statusCard_->setStyleSheet(sheet);
    const int size = statusIcon_->width();
    statusIcon_->setPixmap(status.mark.isEmpty() ? BoardView::circlePixmap(makePiece(status.king, King), size, devicePixelRatioF())
                                                 : markPixmap(status.mark, color(status.tone), Qt::white, size, devicePixelRatioF()));
    status_->setText(status.title);
    statusDetail_->setText(richText(status.details.join('\n'), textLook(statusDetail_, mix(base, edge, 0.15))));
    statusDetail_->setVisible(!status.details.isEmpty());
    // the title: what is going on, without a trailing ellipsis, then the tab or Study topic and the program's name
    QString title = tr("Chess");
    if (activityTitle_->isChecked()) {
        QString activity = review ? tr("Game review") : status.title;
        if (activity.endsWith(QChar(0x2026)))
            activity.chop(1);
        const QString tab = puzzles_                         ? tr("Puzzles")
                            : studying()                     ? topicChoice_->currentText()
                            : analysis_ || replay_ || review ? tr("Analysis")
                                                             : tr("Play");
        title = QStringLiteral("%1 \u00b7 %2 \u00b7 %3").arg(activity, tab, title);
    }
    setWindowTitle(title);
}

void MainWindow::showNoteArrows(const std::vector<ReasonArrow> &arrows, Move tried)
{
    if (arrows.empty() && tried.isNull() && !noteArrowsShown_)
        return;
    std::vector<BoardView::Arrow> shown;
    if (!tried.isNull())
        shown.push_back({tried.from, tried.to, QColor(110, 110, 110, 150)});
    for (const ReasonArrow &a : arrows)
        shown.push_back({a.from, a.to,
                         a.kind == ReasonArrow::Kind::Threat    ? QColor(200, 40, 40, 120)
                         : a.kind == ReasonArrow::Kind::Defence ? QColor(21, 120, 27, 120)
                                                                : QColor(225, 160, 0, 140)});
    view_->setNoteArrows(shown);
    noteArrowsShown_ = !shown.empty();
}

void MainWindow::boardLookChanged()
{
    paletteIcons();
    bestLine_->update();
    replyLine_->update();
    ratingGraph_->update();
    refresh();
}

void MainWindow::paletteIcons()
{
    save_->setIcon(floppyPixmap(palette().color(QPalette::WindowText), statusSave_->iconSize().width(), devicePixelRatioF()));
    // so that both colours show in a dark look
    for (QAbstractButton *button : editPieces_->buttons()) {
        QIcon icon;
        for (bool chosen : {false, true})
            icon.addPixmap(BoardView::squarePixmap(editPieces_->id(button), 28, devicePixelRatioF(), chosen), QIcon::Normal, chosen ? QIcon::On : QIcon::Off);
        button->setIcon(icon);
    }
}

void MainWindow::refresh()
{
    refreshDue();
    // a review that took a while, done
    if (reviewClock_.isValid() && reviewFinished() && !maiaScoring_ && !practicalScoring() && !threatsSearching()) {
        if (reviewClock_.elapsed() >= notifyAfterMs)
            sounds_->play(Sound::Notify);
        reviewClock_.invalidate();
    }
    if (topic_) {
        refreshTopic();
        return;
    }
    // the opened game's shown move, for when the Analysis tab comes back
    if (replay_ && opened_)
        opened_->viewPly = viewPly_;
    // the board at the shown move, the later moves taken back, or the position of a move tried again, or a wrong move
    // in a puzzle or opening line, or the position being edited; it only takes moves at the latest position, the move
    // to try, or on the analysis board or in a review at the shown position
    Board shown = shownBoard();
    if (!wrongMove_.isNull() && viewPly_ < 0)
        shown.makeMove(wrongMove_);
    askLive();
    if (helping() && !gameOver())
        rated_ = false;
    // Start for the game waiting for its first move, else New game
    const bool waits = waiting_ && !gameOver();
    start_->setText(waits ? tr("Start") : tr("New game"));
    start_->setToolTip((waits ? tr("Start the game (%1)") : tr("Start a new game (%1)")).arg(newGame_->shortcut().toString(QKeySequence::NativeText)));
    // the user's premoves are kept only in a game going on, at its latest position, without a wrong move shown or
    // Maia-3 failing
    const bool keepsPremoves = maiaInstalled_ && !gameOver() && viewPly_ < 0 && wrongMove_.isNull() && maiaError_.isEmpty();
    if (!keepsPremoves) {
        premoveDelay_->stop();
        premoves_.clear();
    }
    const std::optional<std::pair<Board, Board>> preview = previewBoards();
    if (editing_) {
        view_->setPieces(editSquares_);
    } else if (preview) {
        // only the move under the mouse slides: the position before it first, at once, where the board does not show
        // the move yet
        bool shows = true;
        for (int sq = 0; sq < 64; ++sq)
            shows = shows && view_->pieceAt(sq) == preview->second.at(sq);
        if (!shows)
            view_->setPosition(preview->first, false);
        view_->setPosition(preview->second);
    } else {
        // back from the move under the mouse at once
        view_->setPosition(shown, !previewShown_, premoves_);
    }
    previewShown_ = preview.has_value();
    view_->setLighter(branchShown_ > 0 || preview);
    showClocks();
    const Result result = board_.result();
    const bool over = gameOver();
    const bool userTurn = maiaInstalled_ && !over && viewPly_ < 0 && board_.sideToMove() == user_ && !botThinking() && wrongMove_.isNull() &&
                          premoves_.empty();
    const bool retryTurn = retryPly_ >= 0 && retryMove_.isNull();
    const bool analysisTurn = analysisShown();
    const bool branchTurn = reviewing_ && retryPly_ < 0;
    // premoves while the opponent is to move, also before its first move in a waiting game, or while the first of them
    // waits for the opponent's piece to land
    const bool premoveTurn = keepsPremoves && (board_.sideToMove() != user_ || !premoves_.empty());
    view_->setMovable(retryTurn || analysisTurn || branchTurn ? shown.legalMoves() : userTurn || puzzleTurn() || lineTurn() ? board_.legalMoves() : std::vector<Move>{},
                      premoveTurn ? board_.premoves(user_, premoves_) : std::vector<Move>{}, user_);
    // while reviewing, the comment says which move is shown
    Status status = analysis_ ? analysisStatus(shown) : gameStatus(result);
    // a draw offered, or the opponent's answer to the user's offer, until the user's next move
    if (!over && !reviewing_ && board_.sideToMove() == user_) {
        if (judging_ == Judging::Offer)
            status.details << tr("You offer a draw…");
        else if (opponentOffer_)
            status.details << tr("Maia-3 offers a draw.");
        else if (userOffered_)
            status.details << tr("Maia-3 declines the draw.");
    }
    if (!historyError_.isEmpty())
        status.details << historyError_;
    if (reviewing_ && !stockfishError_.isEmpty()) {
        status.details << stockfishError_;
    } else if (reviewing_ && !reviewFinished()) {
        const auto done = std::count_if(evals_.begin(), evals_.end(), [](const auto &e) { return e.has_value(); });
        status.details << tr("Reviewing: %1 of %2 positions.").arg(done).arg(evals_.size());
    } else if (reviewing_ && (maiaScoring_ || practicalScoring() || threatsSearching())) {
        // what can still change labels and notes
        status.details << (maiaScoring_         ? tr("Finishing: Maia-3 is scoring moves…")
                           : practicalScoring() ? tr("Finishing: scoring practical chances…")
                                                : tr("Finishing: checking threats…"));
    } else if (helping() && !stockfishError_.isEmpty()) {
        status.details << stockfishError_;
    }
    showStatus(status, reviewing_);
    // the players beside the board in games; the side to move highlighted in a game going on, and in a replayed or
    // reviewed one up to its last position
    std::array<QString, 2> names{};
    if (replay_) {
        names = replayNames_;
    } else if (!puzzles_ && !openings_ && !analysis_) {
        const int chosen = maiaElo_->currentData().toInt();
        names[user_] = tr("You");
        names[opposite(user_)] = chosen > 0 ? tr("Maia-3 (%1)").arg(chosen) : QStringLiteral("Maia-3");
    }
    const bool live = !replay_ && !reviewing_;
    std::optional<Color> turn;
    if (!names[White].isEmpty() && (live ? !over : shown.result() == Result::Ongoing && !(over && shownPly() == board_.plies())))
        turn = live ? board_.sideToMove() : shown.sideToMove();
    view_->setPlayers(names, turn);
    // the opening of the shown position, or the last named one before it, without a wrong move shown; in the puzzles
    // the opening of the game the puzzle comes from
    const Opening *opening = puzzles_ || editing_ ? nullptr : openingBook().find(wrongMove_.isNull() ? shown : board_);
    opening_->setText(opening ? QString::fromStdString(opening->name) : QString());
    opening_->setToolTip(opening ? tr("ECO code %1").arg(QString::fromStdString(opening->eco)) : QString());
    if (puzzles_ && puzzleIndex_ >= 0) {
        const Puzzle &puzzle = puzzleSet()[size_t(puzzleIndex_)];
        const int tag = puzzle.variation >= 0 ? puzzle.variation : puzzle.family;
        opening_->setText(tag >= 0 ? puzzleTagNames_[size_t(tag)] : QString());
        opening_->setToolTip(tag >= 0 ? tr("The opening of the game the puzzle comes from") : QString());
    }
    takeBack_->setEnabled(!replay_ && !puzzles_ && !openings_ && !resigned_ && !drawAgreed_ && userMoves() > 0);
    resign_->setEnabled(!over && !waiting_);
    const bool offered = opponentOffer_ && board_.sideToMove() == user_;
    offerDraw_->setText(offered ? tr("Accept draw") : tr("Offer draw"));
    offerDraw_->setToolTip(offered ? tr("Accept Maia-3's draw offer, or make a move to decline it")
                                   : tr("Maia-3 accepts when it is not ahead and at most %1 pieces are left")
                                         .arg(drawPieces));
    offerDraw_->setEnabled(userTurn && !waiting_ && (offered || !userOffered_));
    save_->setEnabled(!replay_ && !puzzles_ && !openings_ && !editing_);
    statusSave_->setVisible(over && save_->isEnabled() && !analysis_);
    closeGame_->setVisible(replay_ && !editing_);
    statusSaved_->setVisible(statusSave_->isVisibleTo(this) && !savedPgn_.empty() &&
                             (savedPgn_ == writePgn(gameRecord()) || (!reviewing_ && savedPlainPgn_ == writePgn(gameRecord(false)))));
    review_->setText(reviewing_ ? tr("Close review") : tr("Review game"));
    review_->setEnabled(reviewing_ || (stockfishInstalled_ && over && !puzzles_ && !openings_ && !analysis_));
    review_->setToolTip(reviewing_             ? tr("Leave the review, back to the game")
                        : stockfishInstalled_ ? tr("Stockfish judges every move")
                                              : tr("Stockfish is not installed, see the README."));
    analysisReview_->setEnabled(stockfishInstalled_ && replay_);
    analysisReview_->setToolTip(review_->toolTip());
    setAccent(analysisReview_, analysisReview_->isEnabled());
    back_->setEnabled(!editing_ && (shownPly() > 0 || branchShown_ > 0));
    forward_->setEnabled(!editing_ && (branchShown_ > 0 ? branchShown_ < int(branch_.size()) : viewPly_ >= 0));
    moves_->setEnabled(!editing_);
    for (QPushButton *button : {playOn_, analysisPlayOn_})
        button->setEnabled(canPlayOn());
    setAccent(review_, !reviewing_ && review_->isEnabled());
    refreshModeBar();

    // move list, one row per move number, and the branch's row without a number under the row of the move it starts
    // after
    const int offset = firstSide_ == Black ? 1 : 0;
    const int gameRows = (int(sans_.size()) + offset + 1) / 2;
    const int branchAt = branchRow();
    moves_->clearContents();
    moves_->clearSpans();
    moves_->setRowCount(gameRows + (branchAt >= 0 ? 1 : 0));
    QStringList numbers;
    for (int row = 0; row < gameRows; ++row)
        numbers << QString::number(firstMoveNumber_ + row);
    if (branchAt >= 0)
        numbers.insert(branchAt, QString());
    moves_->setVerticalHeaderLabels(numbers);
    for (int row = 0; row < moves_->rowCount(); ++row)
        if (row != branchAt && moves_->rowHeight(row) != moves_->verticalHeader()->defaultSectionSize())
            moves_->setRowHeight(row, moves_->verticalHeader()->defaultSectionSize());
    // the cell before Black's first move
    if (offset && gameRows)
        moves_->setItem(moveCell(-1).first, 0, new QTableWidgetItem(QStringLiteral("\u2026")));
    for (int i = 0; i < int(sans_.size()); ++i) {
        auto *item = new QTableWidgetItem(sans_[i]);
        if ((reviewing_ || (helping() && liveFeedback_->isChecked())) && i < int(labels_.size()) && labels_[i]) {
            item->setData(labelRole, int(*labels_[i]));
            item->setToolTip(QStringLiteral("%1 (%2 \u2192 %3)")
                                 .arg(labelName(*labels_[i]), scoreText(evals_[i]->front().score, sideAt(i)),
                                      scoreText(evals_[i + 1]->front().score, sideAt(i + 1))));
        }
        if (i + 1 == int(sans_.size())) {
            QFont bold = item->font();
            bold.setBold(true);
            item->setFont(bold);
        }
        // the move shown while looking back
        if (i + 1 == viewPly_ && branchShown_ == 0) {
            item->setBackground(palette().highlight());
            item->setForeground(palette().highlightedText());
        }
        moves_->setItem(moveCell(i).first, moveCell(i).second, item);
    }
    if (branchAt >= 0) {
        // the branch's moves numbered as in a line, with their badges once judged
        Board board = positionAt(branchPly_);
        QStringList texts;
        QVariantList labels;
        for (size_t k = 0; k < branch_.size(); ++k) {
            const QString san = QString::fromStdString(board.san(branch_[k].move));
            texts << (board.sideToMove() == White ? QStringLiteral("%1. %2").arg(board.fullmoveNumber()).arg(san)
                      : k == 0                    ? QStringLiteral("%1... %2").arg(board.fullmoveNumber()).arg(san)
                                                  : san);
            labels << (branch_[k].label ? int(*branch_[k].label) : -1);
            board.makeMove(branch_[k].move);
        }
        auto *item = new QTableWidgetItem(texts.join(' '));
        item->setData(branchRole, texts);
        item->setData(branchLabelsRole, labels);
        item->setData(branchShownRole, branchShown_ - 1);
        moves_->setSpan(branchAt, 0, 1, 2);
        moves_->setItem(branchAt, 0, item);
        fitBranchRow();
    }
    // by pixels while it has a branch's row, which can be taller than the list
    moves_->setVerticalScrollMode(branchAt >= 0 ? QAbstractItemView::ScrollPerPixel : QAbstractItemView::ScrollPerItem);
    // again once a change in the status' height has laid out the list
    scrollToShown();
    QTimer::singleShot(0, moves_, [this] { scrollToShown(); });
    askAnalysis(shown);
    refreshReview(shown);
    refreshPuzzle();
    refreshOpenings();
    if (analysisShown())
        refreshAnalysis(shown);
    if (preview) {
        view_->setHint(-1, -1);
        view_->setThreat(-1, -1);
        view_->setBadge(-1);
        showNoteArrows({});
    }
}

void MainWindow::showPly(int ply)
{
    ply = std::clamp(ply, 0, board_.plies());
    const int from = shownPly();
    const bool fromBranch = branchShown_ > 0;
    viewPly_ = ply == board_.plies() ? -1 : ply;
    branchShown_ = 0;
    retryPly_ = -1;
    retryMove_ = {};
    retryLabel_.reset();
    retryEval_.reset();
    // back one move, out of the branch or to the start is a plain move
    if (ply != from || fromBranch)
        showSound(positionAt(ply), ply == from - 1 || ply == from || ply == 0);
    refresh();
}

void MainWindow::showSound(Board shown, bool back)
{
    // the side at the bottom sounds as the user's
    const Color bottom = view_->flipped() ? Black : White;
    if (back)
        sounds_->play(shown.sideToMove() == bottom ? Sound::MoveSelf : Sound::MoveOpponent);
    else
        sounds_->play(soundsAfterMove(shown, shown.sideToMove() != bottom).front());
}

// the game's position after `ply` moves
Board MainWindow::shownBoard() const
{
    if (branchShown_ > 0)
        return branchPosition(branchShown_);
    Board shown = positionAt(retryPly_ >= 0 ? retryPly_ : shownPly());
    if (retryPly_ >= 0 && !retryMove_.isNull())
        shown.makeMove(retryMove_);
    return shown;
}

bool MainWindow::canPlayOn()
{
    return maiaInstalled_ && gameOver() && !puzzles_ && shownBoard().result() == Result::Ongoing;
}

void MainWindow::playOn()
{
    // Play on in the Analysis tab continues what is shown there
    if (!canPlayOn() || (!analysis_ && !replay_ && !reviewing_ && !closeAnalysis(Closing::NewGame)) || !leaveGame())
        return;
    std::string fen;
    const std::vector<Move> moves = movesFromStart(shownBoard(), fen);
    newGame(view_->flipped() ? Black : White, fen, moves);
}

// The analysis board, or the opened game as it was left; an opened game shown stays
void MainWindow::analysisClicked()
{
    if (analysis_ || (replay_ && !reviewing_))
        return;
    // the review left for another tab, of the game in Play
    if (leftReview_ && !reviewing_ && leftReview_->first == playKey()) {
        restorePlay();
        const int ply = std::exchange(leftReview_, std::nullopt)->second;
        reviewClicked();
        if (reviewing_) {
            showPly(ply);
            return;
        }
    }
    if (keptAnalysis_ && !reviewing_) {
        restoreAnalysis();
        return;
    }
    if (opened_ && !reviewing_) {
        const OpenedGame opened = *opened_;
        const std::optional<std::pair<std::string, int>> review = leftReview_;
        if (openText(opened.text, opened.source, opened.kind, opened.file).isEmpty()) {
            viewPly_ = opened.viewPly;
            view_->setFlipped(opened.flipped);
            opened_->flipped = opened.flipped;
            view_->setPosition(shownBoard(), false);
            refresh();
            // the review left for another tab, of the opened game
            if (review && review->first == gameKey()) {
                reviewClicked();
                if (reviewing_)
                    showPly(review->second);
            }
            return;
        }
    }
    // a finished game at the shown move; beside an unfinished game in Play, the usual position
    if (!gameOver())
        closeGame();
    else
        startAnalysis();
}

void MainWindow::closeGame()
{
    keepPlay();
    opened_.reset();
    stopReview();
    board_ = Board();
    sans_.clear();
    viewPly_ = -1;
    firstSide_ = board_.sideToMove();
    firstMoveNumber_ = board_.fullmoveNumber();
    clocks_.clear();
    gameRatings_ = {0, 0};
    replayNames_ = {};
    view_->setPosition(board_, false);
    startAnalysis();
}

void MainWindow::startAnalysis(bool show)
{
    keepPlay();
    if (replay_)
        opened_.reset();
    if (!analysis_)
        analysisOrigin_ = gameKey();
    // the moves on the board from its first position, at the shown one, without the game's opponent, clocks and
    // review; a branch shown in the review, or a retry and its move, in place of the game's moves after it
    if (branchShown_ > 0) {
        const int shown = branchPly_ + branchShown_;
        while (board_.plies() > branchPly_)
            board_.unmakeMove();
        sans_.resize(size_t(branchPly_));
        for (const BranchMove &b : branch_) {
            sans_.push_back(QString::fromStdString(board_.san(b.move)));
            board_.makeMove(b.move);
        }
        viewPly_ = shown == board_.plies() ? -1 : shown;
    } else if (retryPly_ >= 0) {
        while (board_.plies() > retryPly_)
            board_.unmakeMove();
        sans_.resize(size_t(retryPly_));
        if (!retryMove_.isNull()) {
            sans_.push_back(QString::fromStdString(board_.san(retryMove_)));
            board_.makeMove(retryMove_);
        }
        viewPly_ = -1;
    }
    stopPuzzles();
    stopStudy();
    stopBot();
    stopReview();
    stopClock();
    analysis_ = true;
    editing_ = false;
    replay_ = rated_ = drawAgreed_ = false;
    resigned_.reset();
    clearDrawOffers();
    keptPath_.clear();
    historyError_.clear();
    flagged_.reset();
    thinkingMs_.reset();
    baseMs_ = incrementMs_ = 0;
    increment_ = 0;
    askedElo_ = -1;
    openingPlies_ = 0;
    premoveDelay_->stop();
    premoves_.clear();
    view_->clearMarks();
    analysisRequest_.clear();
    analysisLines_.clear();
    analysisError_.clear();
    analysisThreatRequest_.clear();
    analysisThreat_.reset();
    if (show)
        refresh();
}

// Stockfish for the shown position's lines, of several threads, and for the threat; the lines shown in the analysis
// box, or in a review in the comment
void MainWindow::startAnalysisEngines()
{
    analysisEngine_ = new Stockfish(1, this, Stockfish::defaultCount());
    connect(analysisEngine_, &Stockfish::evaluated, this, [this](int id, const std::vector<Stockfish::Line> &lines) {
        if (editing_ || id != analysisId_ || (!lines.empty() && lines.front().depth < analysisDepth_))
            return;
        const Board shown = shownBoard();
        analysisFound_[analysisRequest_] = lines;
        showAnalysisLines(shown, lines);
        analysisError_.clear();
        // in a review the comment, all of the window only while a line's move is under the mouse
        if (analysisShown())
            refreshAnalysis(shown);
        else if (reviewing_ && preview_)
            refresh();
        else if (reviewing_)
            refreshReview(shown);
    });
    connect(analysisEngine_, &Stockfish::failed, this, [this](const QString &message) {
        analysisError_ = message;
        if (analysisShown())
            refreshAnalysis(shownBoard());
    });
    analysisThreatEngine_ = new Stockfish(1, this);
    connect(analysisThreatEngine_, &Stockfish::evaluated, this, [this](int id, const std::vector<Stockfish::Line> &lines) {
        if (!analysisShown() || id != analysisThreatId_)
            return;
        Board passed = shownBoard();
        passed.makeNullMove();
        analysisThreat_ = toEvaluation(passed, lines);
        refreshAnalysis(shownBoard());
    });
    connect(analysisThreatEngine_, &Stockfish::failed, this, [this](const QString &message) {
        analysisError_ = message;
        if (analysisShown())
            refreshAnalysis(shownBoard());
    });
}

void MainWindow::stopAnalysis()
{
    if (analysisEngine_)
        analysisEngine_->clear();
    if (analysisThreatEngine_)
        analysisThreatEngine_->clear();
    ++analysisId_;
    ++analysisThreatId_;
    analysisThreatRequest_.clear();
    analysisThreat_.reset();
    analysis_ = editing_ = false;
    view_->setEditing(false);
    analysisRequest_.clear();
    analysisLines_.clear();
    analysisError_.clear();
}

// A move in the shown position: the line's next move goes on to it, another replaces the moves after it.
void MainWindow::analysisMove(Move m)
{
    const int ply = shownPly();
    if (ply < board_.plies() && positionAt(ply + 1).lastMove() == m) {
        showPly(ply + 1);
        return;
    }
    while (board_.plies() > ply)
        board_.unmakeMove();
    sans_.resize(size_t(ply));
    viewPly_ = -1;
    play(m);
}

// Asks Stockfish for the shown position's lines where they are shown: on the analysis board, in an opened game, and
// in a review once Stockfish and Maia-3 are done with it, so that Stockfish keeps to half the threads, but not for a
// move to find again; on the analysis board and in an opened game
// with Show threat also for the threat, what the side that just moved would play if it could move again, from a
// search of the position with that side to move, none while in check. A search no longer wanted stops. Stockfish
// started the first time.
void MainWindow::askAnalysis(Board shown)
{
    const bool over = shown.result() != Result::Ongoing;
    const bool reviewDone = reviewFinished() && !maiaScoring_ && !practicalScoring() && !threatsSearching();
    const bool wanted = stockfishInstalled_ && !over &&
                        (analysisShown() || (reviewDone && viewLines_->isChecked() && !(retryPly_ >= 0 && retryMove_.isNull())));
    if (wanted && !analysisEngine_)
        startAnalysisEngines();
    std::string fen;
    QStringList moves;
    for (Move m : movesFromStart(shown, fen))
        moves << QString::fromStdString(uciName(m));
    const QString request = wanted ? QString::fromStdString(fen) + ' ' + moves.join(' ') : QString();
    if (request != analysisRequest_) {
        // the lines found before at once, and a search where they are not the deepest
        analysisRequest_ = request;
        const auto found = wanted ? analysisFound_.find(request) : analysisFound_.end();
        showAnalysisLines(shown, found != analysisFound_.end() ? found->second : std::vector<Stockfish::Line>{});
        ++analysisId_;
        if (analysisEngine_) {
            analysisEngine_->clear();
            if (wanted && analysisDepth_ < Stockfish::analysisDepth)
                analysisEngine_->analyse(analysisId_, QString::fromStdString(fen), moves, std::min(3, int(shown.legalMoves().size())));
        }
    }
    std::optional<Board> passed;
    if (wanted && analysisShown() && showThreat_->isChecked() && !shown.inCheck()) {
        passed = shown;
        passed->makeNullMove();
    }
    if (const QString threatRequest = passed ? request : QString(); threatRequest != analysisThreatRequest_) {
        analysisThreatRequest_ = threatRequest;
        analysisThreat_.reset();
        ++analysisThreatId_;
        if (analysisThreatEngine_) {
            analysisThreatEngine_->clear();
            if (passed)
                analysisThreatEngine_->evaluateLine(analysisThreatId_, QString::fromStdString(passed->fen()), {});
        }
    }
}

void MainWindow::showAnalysisLines(const Board &shown, const std::vector<Stockfish::Line> &lines)
{
    analysisLines_ = toEvaluation(shown, lines);
    analysisDepth_ = lines.empty() ? 0 : lines.front().depth;
    analysisNodes_ = lines.empty() ? 0 : lines.front().nodes;
}

// the analysis box on the analysis board and in an opened game
bool MainWindow::analysisShown() const
{
    return (analysis_ || (replay_ && !reviewing_)) && !editing_;
}

// Stockfish's lines for the shown position: the best ones as many as fit, the depth reached, the evaluation on the
// bar and the best move as an arrow, each as Settings > Analysis and review has them; with Show threat also the
// threat's line and its first move as a red arrow
void MainWindow::refreshAnalysis(Board shown)
{
    const bool over = shown.result() != Result::Ongoing;
    analysisLinesBox_->setVisible(viewLines_->isChecked());
    analysisInfo_->setText(!stockfishInstalled_        ? tr("Stockfish is not installed, see the README.").toHtmlEscaped()
                           : !analysisError_.isEmpty() ? analysisError_.toHtmlEscaped()
                           : over                      ? tr("<b>Stockfish</b>, depth %1").arg(0)
                           : analysisLines_.empty()    ? tr("Stockfish is thinking…").toHtmlEscaped()
                                                       : tr("<b>Stockfish</b>, depth %1").arg(analysisDepth_));
    if (const QString sheet = sectionSheet("analysisLines"); analysisLinesBox_->styleSheet() != sheet)
        analysisLinesBox_->setStyleSheet(sheet);
    // as many moves of a line as fit in `room` pixels of a label, at least one, as its rich text
    const auto fitted = [this](const QLabel *label, const Board &board, const std::vector<Move> &moves, int room) {
        const TextLook look = textLook(label, palette().color(QPalette::Window));
        QString text = lineText(board, moves, 1);
        for (int count = 2; count <= int(moves.size()); ++count) {
            const QString longer = lineText(board, moves, count);
            if (movesWidth(longer, look) > room)
                break;
            text = longer;
        }
        return movesText(text, look);
    };
    // each line's chip, then its moves in the room the chips leave, laid out at once for them; where the game is over,
    // its result in the first line
    const Color side = shown.sideToMove();
    QString reason = drawReason(shown.result());
    reason[0] = reason[0].toLower();
    const Chip result = shown.result() == Result::Checkmate ? Chip{side == White ? QStringLiteral("0-1") : QStringLiteral("1-0"), side == White ? -1 : 1}
                                                            : Chip{QStringLiteral("\u00bd-\u00bd"), 0};
    for (size_t k = 0; k < analysisScoreLabels_.size(); ++k)
        showChip(analysisScoreLabels_[k],
                 over && k == 0                ? std::optional(result)
                 : k < analysisLines_.size() ? std::optional(scoreChip(analysisLines_[k].score, side))
                                             : std::nullopt,
                 QString());
    analysisLinesBox_->layout()->activate();
    for (size_t k = 0; k < analysisLineLabels_.size(); ++k) {
        QLabel *label = analysisLineLabels_[k];
        if (over && k == 0)
            label->setText((shown.result() == Result::Checkmate ? tr("%1 wins by checkmate.").arg(side == White ? tr("Black") : tr("White"))
                                                                : tr("Draw %1").arg(reason))
                               .toHtmlEscaped());
        else if (k < analysisLines_.size())
            label->setText(fitted(label, shown, analysisLines_[k].moves, label->contentsRect().width()));
        else
            label->clear();
    }

    // the threat, from the position with the side that just moved to move
    const bool threatAsked = showThreat_->isChecked() && !over;
    std::optional<Board> passed;
    if (threatAsked && !shown.inCheck()) {
        passed = shown;
        passed->makeNullMove();
    }
    const bool threatShown = passed && analysisThreat_ && !analysisThreat_->empty() && !analysisThreat_->front().moves.empty();
    // in the red of the threat's arrow that reads on the window
    QPalette threatPalette;
    if (threatShown)
        threatPalette.setColor(QPalette::WindowText, readable(QColor(200, 40, 40), palette().color(QPalette::Window), palette().color(QPalette::WindowText)));
    analysisThreatLine_->setPalette(threatPalette);
    analysisThreatLine_->setText(threatShown ? fitted(analysisThreatLine_, *passed, analysisThreat_->front().moves, analysisThreatLine_->contentsRect().width())
                                 : threatAsked && shown.inCheck()                   ? tr("none in check")
                                 : passed && stockfishInstalled_ && !analysisThreat_ ? tr("searching…")
                                                                                     : QString());
    if (threatShown)
        view_->setThreat(analysisThreat_->front().moves.front().from, analysisThreat_->front().moves.front().to);
    else
        view_->setThreat(-1, -1);

    if (analysisLines_.empty()) {
        view_->setEvaluation(std::nullopt, QString());
        view_->setHint(-1, -1);
        return;
    }
    // White's chances, all or nothing with a mate or where the tablebases decide
    const EngineLine &best = analysisLines_.front();
    const double win = best.score.mate || tablebaseScore(best.score) ? (best.score.value > 0 ? 100.0 : 0.0) : winPercent(best.score);
    view_->setEvaluation(side == White ? win : 100 - win, barText(best.score, side));
    if (viewBest_->isChecked())
        view_->setHint(best.moves.front().from, best.moves.front().to);
    else
        view_->setHint(-1, -1);
}

MainWindow::Status MainWindow::analysisStatus(Board shown) const
{
    if (editing_)
        return editError_.isEmpty() ? Status{tr("Set up a position"), {tr("Left-click to place the chosen piece, right-click to empty a square.")}, Tone::Neutral,
                                             QStringLiteral("i")}
                                    : Status{tr("Set up a position"), {editError_}, Tone::Bad, QStringLiteral("!")};
    const Color side = shown.sideToMove();
    const QString name = side == White ? tr("White") : tr("Black");
    switch (shown.result()) {
    case Result::Checkmate:
        return {tr("%1 wins").arg(side == White ? tr("Black") : tr("White")), {tr("Checkmate.")}, Tone::Neutral, {}, opposite(side)};
    case Result::Ongoing:
        return {tr("%1 to move").arg(name), shown.inCheck() ? QStringList{tr("%1 is in check.").arg(name)} : QStringList{}, Tone::Neutral, {}, side};
    default:
        return {tr("Draw"), {drawReason(shown.result())}, Tone::Neutral, QStringLiteral("\u00bd")};
    }
}

void MainWindow::editClicked()
{
    if (!analysis_)
        startAnalysis(false);
    if (analysisEngine_)
        analysisEngine_->clear();
    if (analysisThreatEngine_)
        analysisThreatEngine_->clear();
    analysisRequest_.clear();
    analysisLines_.clear();
    ++analysisId_;
    analysisThreatRequest_.clear();
    analysisThreat_.reset();
    ++analysisThreatId_;
    editing_ = true;
    setEditPosition(shownBoard());
    view_->setEditing(true);
    refresh();
}

// the editor's pieces, side to move and castling as in `board`
void MainWindow::setEditPosition(const Board &board)
{
    for (int square = 0; square < 64; ++square)
        editSquares_[size_t(square)] = board.at(square);
    editSide_->setCurrentIndex(board.sideToMove() == White ? 0 : 1);
    const int rights[] = {WhiteShort, WhiteLong, BlackShort, BlackLong};
    for (size_t k = 0; k < castle_.size(); ++k)
        castle_[k]->setChecked(board.castling() & rights[k]);
    editError_.clear();
    refreshEditor();
}

// A left click places the chosen piece, over the one there; a right click empties the square.
void MainWindow::editSquare(int square, bool remove)
{
    if (!editing_)
        return;
    editSquares_[size_t(square)] = remove ? 0 : editPieces_->checkedId();
    editError_.clear();
    refreshEditor();
    refresh();
}

// castling only while its king and rook are on their first squares
void MainWindow::refreshEditor()
{
    const auto on = [this](const char *square, Color side, PieceType type) {
        return editSquares_[size_t(makeSquare(square[0] - 'a', square[1] - '1'))] == makePiece(side, type);
    };
    const bool possible[] = {on("e1", White, King) && on("h1", White, Rook), on("e1", White, King) && on("a1", White, Rook),
                             on("e8", Black, King) && on("h8", Black, Rook), on("e8", Black, King) && on("a8", Black, Rook)};
    for (size_t k = 0; k < castle_.size(); ++k) {
        castle_[k]->setEnabled(possible[k]);
        if (!possible[k])
            castle_[k]->setChecked(false);
    }
}

// The edited position, without moves, if it can be played; otherwise the status says why.
void MainWindow::editDone()
{
    int kings[2] = {};
    bool pawnOnEdge = false;
    for (int square = 0; square < 64; ++square) {
        const int piece = editSquares_[size_t(square)];
        if (piece && typeOf(piece) == King)
            ++kings[colorOf(piece)];
        if (piece && typeOf(piece) == Pawn && (rankOf(square) == 0 || rankOf(square) == 7))
            pawnOnEdge = true;
    }
    // its FEN
    std::string fen;
    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            const int piece = editSquares_[size_t(makeSquare(file, rank))];
            if (!piece) {
                ++empty;
                continue;
            }
            if (empty)
                fen += char('0' + empty);
            empty = 0;
            const char letter = "?PNBRQK"[typeOf(piece)];
            fen += colorOf(piece) == White ? letter : char(letter - 'A' + 'a');
        }
        if (empty)
            fen += char('0' + empty);
        if (rank > 0)
            fen += '/';
    }
    fen += editSide_->currentIndex() == 0 ? " w " : " b ";
    std::string castling;
    for (size_t k = 0; k < castle_.size(); ++k)
        if (castle_[k]->isChecked())
            castling += "KQkq"[k];
    fen += (castling.empty() ? "-" : castling) + " - 0 1";

    Board board;
    if (kings[White] != 1 || kings[Black] != 1)
        editError_ = tr("Each side needs one king.");
    else if (pawnOnEdge)
        editError_ = tr("Pawns cannot stand on the first or last rank.");
    else if (!possibleMaterial(editSquares_))
        editError_ = tr("Too many pieces: extra pieces must replace pawns.");
    else if (!board.setFen(fen))
        editError_ = tr("The side not to move cannot be in check.");
    else
        editError_.clear();
    if (!editError_.isEmpty()) {
        refresh();
        return;
    }
    editing_ = false;
    view_->setEditing(false);
    board_ = board;
    sans_.clear();
    viewPly_ = -1;
    firstSide_ = board_.sideToMove();
    firstMoveNumber_ = board_.fullmoveNumber();
    refresh();
}

Board MainWindow::positionAt(int ply) const
{
    Board board = board_;
    while (board.plies() > ply)
        board.unmakeMove();
    return board;
}

// a move of the game by its index, numbered as in "2. Nf3" or "1... e5"
QString MainWindow::moveName(int index) const
{
    const int half = index + (firstSide_ == Black ? 1 : 0);
    return QStringLiteral("%1%2 %3").arg(firstMoveNumber_ + half / 2).arg(half % 2 ? "..." : ".").arg(sans_[index]);
}

Game MainWindow::gameRecord(bool withReview)
{
    std::string result = "*";
    if (resigned_ || drawAgreed_ || flagged_ || board_.result() != Result::Ongoing) {
        const double score = userScore();
        result = score == 0.5 ? "1/2-1/2" : (score == 1) == (user_ == White) ? "1-0" : "0-1";
    }
    // with the rating Maia-3 played at only where it is the one chosen, not the user's level
    const int elo = ratedElo_ > 0 ? ratedElo_ : maiaElo();
    const std::string bot = elo == maiaElo_->currentData().toInt() ? "Maia-3 (" + std::to_string(elo) + ")" : "Maia-3";
    Game game;
    game.tags = {{"Event", "Casual game"},
                 {"Site", "?"},
                 {"Date", QDate::currentDate().toString("yyyy.MM.dd").toStdString()},
                 {"Round", "-"},
                 {"White", user_ == White ? "You" : bot},
                 {"Black", user_ == Black ? "You" : bot},
                 {"Result", result}};
    // the analysis board without players, its result the position's
    if (analysis_) {
        const Result end = board_.result();
        result = end == Result::Ongoing     ? "*"
                 : end != Result::Checkmate ? "1/2-1/2"
                 : board_.sideToMove() == White ? "0-1"
                                                : "1-0";
        game.tags = {{"Event", "Analysis"}, game.tags[1], game.tags[2], game.tags[3], {"White", "?"}, {"Black", "?"}, {"Result", result}};
    }
    if (baseMs_ > 0)
        game.tags.push_back({"TimeControl", std::to_string(baseMs_ / 1000) + '+' + std::to_string(incrementMs_ / 1000)});
    game.moves = movesFromStart(board_, game.startFen);
    // each move's clock; while the review is open, White's evaluation after the move before it, where the game goes
    // on, and the labels' marks
    for (size_t i = 0; i < game.moves.size(); ++i) {
        std::string comment;
        if (reviewing_ && withReview) {
            const std::optional<Evaluation> &after = evals_[i + 1];
            if (after && !after->empty() && !after->front().moves.empty())
                comment = pgnEval(after->front().score, sideAt(int(i) + 1));
            game.marks.push_back(i < labels_.size() && labels_[i] ? labelMark(*labels_[i]) : std::string());
        }
        if (i < clocks_.size() && clocks_[i] >= 0)
            comment += (comment.empty() ? "" : " ") + clockComment(clocks_[i]);
        game.comments.push_back(comment);
    }
    return game;
}

QString MainWindow::writeGameFile(const QString &path, const std::string &text)
{
    QSaveFile file(path);
    const QByteArray bytes = QByteArray::fromStdString(text);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), file.errorString());
    return {};
}

QString MainWindow::saveGame(const QString &path)
{
    const std::string text = writePgn(gameRecord());
    if (const QString error = writeGameFile(path, text); !error.isEmpty())
        return error;
    savedPgn_ = text;
    savedPlainPgn_ = writePgn(gameRecord(false));
    statusSaved_->setToolTip(tr("Saved as %1").arg(QDir::toNativeSeparators(path)));
    refresh();
    return {};
}

QString MainWindow::openGame(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return tr("Could not open %1: %2").arg(QDir::toNativeSeparators(path), file.errorString());
    // the path with the home folder as ~, a line break allowed after each folder
    QString shown = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
#ifndef Q_OS_WIN
    if (const QString home = QDir::toNativeSeparators(QDir::homePath()); shown.startsWith(home + QDir::separator()))
        shown = '~' + shown.mid(home.size());
#endif
    shown.replace(QDir::separator(), QString(QDir::separator()) + QChar(0x200b));
    return openText(file.readAll().toStdString(), QDir::toNativeSeparators(path), tr("Saved game"), shown);
}

QString MainWindow::openText(const std::string &marked, const QString &source, const QString &kind, const QString &file)
{
    // a position alone as FEN, or a game of a PGN text, chosen if there are several; a byte order mark before it
    // skipped
    const std::string text = marked.starts_with("\xEF\xBB\xBF") ? marked.substr(3) : marked;
    Game game;
    const size_t first = text.find_first_not_of(" \t\r\n"), last = text.find_last_not_of(" \t\r\n");
    const std::string trimmed = first == std::string::npos ? std::string() : text.substr(first, last - first + 1);
    Board position;
    const bool fen = !trimmed.empty() && trimmed.find_first_of("\n[") == std::string::npos && position.setFen(trimmed);
    std::string chosen = trimmed;
    if (fen) {
        game.startFen = position.fen();
    } else {
        const std::vector<std::string> games = splitGames(text);
        int index = 0;
        if (games.size() > 1 && (index = pickGame(this, games)) < 0)
            return {};
        chosen = games.empty() ? text : games[index];
        if (const std::string error = readPgn(chosen, game); !error.empty())
            return tr("Could not read %1: %2").arg(source, QString::fromStdString(error));
    }

    // the game in Play kept, the review left in the Analysis tab closed
    keepPlay();
    leftReview_.reset();
    // the whole game, shown from its first position
    savedPgn_.clear();
    savedPlainPgn_.clear();
    keptAnalysis_.reset();
    stopAnalysis();
    stopPuzzles();
    stopStudy();
    stopBot();
    stopReview();
    stopClock();
    flagged_.reset();
    thinkingMs_.reset();
    board_ = Board();
    board_.setFen(game.startFen);
    openingPlies_ = 0;
    rated_ = false;
    firstSide_ = board_.sideToMove();
    firstMoveNumber_ = board_.fullmoveNumber();
    view_->clearMarks();
    view_->setFlipped(game.tag("Black") == "You");
    view_->setPosition(board_, false);
    sans_.clear();
    for (Move m : game.moves) {
        sans_.push_back(QString::fromStdString(board_.san(m)));
        board_.makeMove(m);
    }
    resigned_.reset();
    drawAgreed_ = false;
    clearDrawOffers();
    keptPath_.clear();
    historyError_.clear();
    waiting_ = false;
    replay_ = true;
    viewPly_ = game.moves.empty() ? -1 : 0;
    clocks_ = game.clocks;
    gameRatings_ = {std::atoi(game.tag("WhiteElo").c_str()), std::atoi(game.tag("BlackElo").c_str())};
    // the increment of a time control such as "180+2"
    const std::string control = game.tag("TimeControl");
    increment_ = control.find('+') == std::string::npos ? 0 : std::atof(control.c_str() + control.find('+') + 1);
    baseMs_ = std::llround(std::atof(control.c_str()) * 1000);
    incrementMs_ = std::llround(increment_ * 1000);
    const std::string result = game.tag("Result");
    replayResult_ = result;
    const QString outcome = result == "1-0" ? tr("White won.")
                            : result == "0-1" ? tr("Black won.")
                            : result == "1/2-1/2" ? tr("Draw.")
                                                  : tr("Unfinished.");
    const QString start = tr("A position with %1 to move.").arg(board_.sideToMove() == White ? tr("White") : tr("Black"));
    replayStatus_ = {kind, {fen ? start : outcome}, Tone::Neutral, QStringLiteral("i")};
    if (!file.isEmpty())
        replayStatus_.details << file;
    replayNames_ = fen ? std::array<QString, 2>{} : std::array<QString, 2>{playerName(game, "White"), playerName(game, "Black")};
    replayUser_.reset();
    for (Color side : {White, Black})
        if (!fen && game.tag(side == White ? "White" : "Black") == "You")
            replayUser_ = side;
    replayDate_ = QDate::fromString(QString::fromStdString(game.tag("Date")), QStringLiteral("yyyy.MM.dd")).toString(Qt::ISODate);
    opened_ = OpenedGame{chosen, source, kind, file, viewPly_, view_->flipped()};
    refresh();
    return {};
}

QString MainWindow::askSavePath()
{
    const QDir folder(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    QFileDialog dialog(this, tr("Save game"), folder.filePath(QDateTime::currentDateTime().toString("'chess-'yyyy-MM-dd-HHmm'.pgn'")),
                       tr("PGN files (*.pgn)"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix("pgn");
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty())
        return {};
    return dialog.selectedFiles().first();
}

void MainWindow::saveClicked()
{
    const QString path = askSavePath();
    if (path.isEmpty())
        return;
    if (const QString error = saveGame(path); !error.isEmpty())
        QMessageBox::warning(this, tr("Save game"), error);
}

std::optional<MainWindow::LeftGame> MainWindow::gameAtStake()
{
    if (keptPlay_)
        return keptPlay_->stake;
    if (analysis_ || replay_ || puzzles_ || studying() || userMoves() == 0)
        return std::nullopt;
    const bool finished = resigned_ || drawAgreed_ || flagged_ || board_.result() != Result::Ongoing;
    if (finished && keepGames_->isChecked() && !keptPath_.isEmpty())
        return std::nullopt;
    const std::string pgn = writePgn(gameRecord());
    if (savedPgn_ == pgn || savedPlainPgn_ == writePgn(gameRecord(false)))
        return std::nullopt;
    return LeftGame{pgn, finished};
}

bool MainWindow::leaveGame()
{
    const std::optional<LeftGame> game = askToSave_->isChecked() ? gameAtStake() : std::nullopt;
    return !game || askSave(*game);
}

bool MainWindow::askSave(const LeftGame &game)
{
    return askSaveText("leaveGame", tr("Save game"), tr("Save the game against Maia-3 before leaving it?"),
                       game.finished ? tr("Without saving, the game is lost.") : tr("Without saving, the unfinished game is lost."), game.pgn,
                       askToSave_);
}

bool MainWindow::askSaveText(const char *name, const QString &title, const QString &question, const QString &loss, const std::string &text,
                             QAction *setting)
{
    // Save…, Don't save or Cancel, and whether to ask again
    QMessageBox box(QMessageBox::Question, title, question, QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    box.setObjectName(name);
    box.setInformativeText(loss);
    box.button(QMessageBox::Save)->setText(tr("Save…"));
    box.button(QMessageBox::Discard)->setText(tr("Don't save"));
    box.setDefaultButton(QMessageBox::Save);
    box.setEscapeButton(QMessageBox::Cancel);
    auto *dontAsk = new QCheckBox(tr("Don't ask again"));
    dontAsk->setObjectName("dontAsk");
    box.setCheckBox(dontAsk);
    box.exec();
    const QAbstractButton *answer = box.clickedButton();
    if (answer != box.button(QMessageBox::Save) && answer != box.button(QMessageBox::Discard))
        return false;
    if (dontAsk->isChecked())
        setting->setChecked(false);
    // the file, if Save…
    if (answer == box.button(QMessageBox::Save)) {
        const QString path = askSavePath();
        if (path.isEmpty())
            return false;
        if (const QString error = writeGameFile(path, text); !error.isEmpty()) {
            QMessageBox::warning(this, title, error);
            return false;
        }
    }
    return true;
}

// the analysis board as it is, for Analysis after another tab
void MainWindow::keepAnalysis()
{
    if (!analysis_)
        return;
    keptAnalysis_ = KeptAnalysis{board_,           sans_,    clocks_,         firstSide_,            firstMoveNumber_, viewPly_,
                                 view_->flipped(), editing_, analysisOrigin_, writePgn(gameRecord()), analysisChanged(), savedPgn_,
                                 savedPlainPgn_};
}

void MainWindow::restoreAnalysis()
{
    const KeptAnalysis kept = *std::exchange(keptAnalysis_, std::nullopt);
    startAnalysis(false);
    board_ = kept.board;
    sans_ = kept.sans;
    clocks_ = kept.clocks;
    firstSide_ = kept.firstSide;
    firstMoveNumber_ = kept.firstMoveNumber;
    viewPly_ = kept.viewPly;
    analysisOrigin_ = kept.origin;
    savedPgn_ = kept.savedPgn;
    savedPlainPgn_ = kept.savedPlainPgn;
    view_->setFlipped(kept.flipped);
    if (kept.editing) {
        editing_ = true;
        view_->setEditing(true);
    }
    view_->setPosition(shownBoard(), false);
    refresh();
}

void MainWindow::keepPlay()
{
    if (keptPlay_ || puzzles_ || studying() || analysis_ || replay_)
        return;
    stopBot();
    stopClock();
    const std::optional<LeftGame> stake = gameAtStake();
    keptPlay_ = KeptPlay{.board = board_,
                         .user = user_,
                         .firstSide = firstSide_,
                         .firstMoveNumber = firstMoveNumber_,
                         .openingPlies = openingPlies_,
                         .viewPly = viewPly_,
                         .sans = sans_,
                         .waiting = waiting_,
                         .flipped = view_->flipped(),
                         .clocks = clocks_,
                         .increment = increment_,
                         .baseMs = baseMs_,
                         .incrementMs = incrementMs_,
                         .timeLeft = timeLeft_,
                         .flagged = flagged_,
                         .resigned = resigned_,
                         .warned = warned_,
                         .drawAgreed = drawAgreed_,
                         .opponentOffer = opponentOffer_,
                         .userOffered = userOffered_,
                         .rated = rated_,
                         .drawOrResign = drawOrResign_,
                         .askedElo = askedElo_,
                         .ratedElo = ratedElo_,
                         .savedPgn = savedPgn_,
                         .savedPlainPgn = savedPlainPgn_,
                         .keptPath = keptPath_,
                         .historyError = historyError_,
                         .key = gameKey(),
                         .stake = stake};
}

// the kept game in Play on the board, its clocks running again and Maia-3 thinking again on its turn
void MainWindow::restorePlay()
{
    if (!keptPlay_)
        return;
    const KeptPlay kept = *std::exchange(keptPlay_, std::nullopt);
    stopAnalysis();
    stopPuzzles();
    stopStudy();
    stopReview();
    replay_ = false;
    board_ = kept.board;
    user_ = kept.user;
    firstSide_ = kept.firstSide;
    firstMoveNumber_ = kept.firstMoveNumber;
    openingPlies_ = kept.openingPlies;
    viewPly_ = kept.viewPly;
    sans_ = kept.sans;
    waiting_ = kept.waiting;
    clocks_ = kept.clocks;
    increment_ = kept.increment;
    baseMs_ = kept.baseMs;
    incrementMs_ = kept.incrementMs;
    timeLeft_ = kept.timeLeft;
    flagged_ = kept.flagged;
    resigned_ = kept.resigned;
    warned_ = kept.warned;
    drawAgreed_ = kept.drawAgreed;
    opponentOffer_ = kept.opponentOffer;
    userOffered_ = kept.userOffered;
    rated_ = kept.rated;
    drawOrResign_ = kept.drawOrResign;
    askedElo_ = kept.askedElo;
    ratedElo_ = kept.ratedElo;
    savedPgn_ = kept.savedPgn;
    savedPlainPgn_ = kept.savedPlainPgn;
    keptPath_ = kept.keptPath;
    historyError_ = kept.historyError;
    gameRatings_ = {0, 0};
    thinkingMs_.reset();
    view_->setFlipped(kept.flipped);
    view_->clearMarks();
    view_->setPosition(shownBoard(), false);
    if (!waiting_)
        startClock();
    refresh();
    startBotIfItsTurn();
}

std::string MainWindow::playKey() const
{
    return keptPlay_ ? keptPlay_->key : gameKey();
}

bool MainWindow::analysisChanged()
{
    if (!analysis_)
        return false;
    bool edited = false;
    if (editing_) {
        const Board shown = shownBoard();
        for (int square = 0; square < 64; ++square)
            edited = edited || editSquares_[size_t(square)] != shown.at(square);
    }
    return (edited || gameKey() != analysisOrigin_) && savedPlainPgn_ != writePgn(gameRecord(false));
}

bool MainWindow::closeAnalysis(Closing why)
{
    // the analysis board, shown or kept, and the game it was started from
    if (analysis_ || keptAnalysis_)
        return !askToClose_->isChecked() || !(keptAnalysis_ ? keptAnalysis_->changed : analysisChanged()) ||
               askSaveText("closeAnalysis", tr("Save analysis"), tr("Save the analysis board before closing it?"),
                           tr("Without saving, the analysis board is lost."), keptAnalysis_ ? keptAnalysis_->pgn : writePgn(gameRecord()),
                           askToClose_);
    if (why == Closing::Replace || !askToClose_->isChecked())
        return true;
    // a review of the game in Play, where the question about saving that game does not come, or an opened game
    const bool opened = why == Closing::NewGame && (replay_ || opened_);
    const bool review = !replay_ && !analysis_ && (reviewing_ || (leftReview_ && leftReview_->first == playKey())) &&
                        !(askToSave_->isChecked() && gameAtStake());
    if (!opened && !review)
        return true;
    QMessageBox box(QMessageBox::Question, opened ? tr("Close game") : tr("Close review"),
                    opened ? tr("Close the opened game in the Analysis tab?") : tr("Close the review of the last game in the Analysis tab?"),
                    QMessageBox::Ok | QMessageBox::Cancel, this);
    box.setObjectName("closeAnalysis");
    box.setInformativeText(opened ? tr("The opened game is closed when the new game starts.") : tr("The review is closed when the new game starts."));
    box.button(QMessageBox::Ok)->setText(opened ? tr("Close game") : tr("Close review"));
    box.setEscapeButton(QMessageBox::Cancel);
    auto *dontAsk = new QCheckBox(tr("Don't ask again"));
    dontAsk->setObjectName("dontAsk");
    box.setCheckBox(dontAsk);
    box.exec();
    if (box.clickedButton() != box.button(QMessageBox::Ok))
        return false;
    if (dontAsk->isChecked())
        askToClose_->setChecked(false);
    return true;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (closeAnalysis(Closing::Replace) && leaveGame())
        QWidget::closeEvent(event);
    else
        event->ignore();
}

void MainWindow::keepGame()
{
    if (!QSettings().value("keepGames", false).toBool() || puzzles_ || studying() || analysis_ || userMoves() == 0)
        return;
    KeptGame game;
    game.played = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm").toStdString();
    game.pgn = writePgn(gameRecord());
    game.startPly = openingPlies_;
    if (keptPath_.isEmpty())
        keptPath_ = newKeptPath(historyFolder(), QDateTime::currentDateTime());
    historyError_ = writeKept(keptPath_, game);
    if (insights_)
        insights_->reload();
}

void MainWindow::keepReview()
{
    if (!reviewing_ || keptPath_.isEmpty() || !QSettings().value("keepGames", false).toBool() || maiaScoring_)
        return;
    std::vector<double> wins;
    for (int i = 0; i < int(evals_.size()); ++i) {
        const std::optional<double> win = whiteWin(i);
        if (!win)
            return;
        wins.push_back(*win);
    }
    QFile file(keptPath_);
    if (!file.open(QIODevice::ReadOnly))
        return;
    std::optional<KeptGame> game = readKept(file.readAll());
    file.close();
    std::string fen;
    if (!game || game->moves != movesFromStart(board_, fen))
        return;
    // the summary as the file keeps it, without the findings' moves, lost chances and accuracies
    std::optional<GameSummary> summary = gameSummary(game->user);
    if (summary)
        for (std::vector<Finding> *found : {&summary->good, &summary->work})
            for (Finding &f : *found) {
                f.plies.clear();
                f.lost = 0;
                f.accuracy = 0;
            }
    if (game->whiteWins == wins && game->labels == labels_ && game->ratings == ratings_ && game->summary == summary)
        return;
    game->whiteWins = wins;
    game->labels = labels_;
    game->ratings = ratings_;
    game->summary = summary;
    historyError_ = writeKept(keptPath_, *game);
    if (insights_)
        insights_->reload();
}

void MainWindow::insightsClicked()
{
    if (!insights_) {
        insights_ = new InsightsWindow(openingBook(), this);
        connect(insights_, &InsightsWindow::gameChosen, this, &MainWindow::openKept);
        connect(insights_, &InsightsWindow::phasePuzzles, this, &MainWindow::phasePuzzles);
        connect(insights_, &InsightsWindow::practise, this, &MainWindow::practise);
    }
    insights_->reload();
    insights_->show();
    insights_->raise();
    insights_->activateWindow();
}

void MainWindow::openKept(const QString &path)
{
    if (!closeAnalysis(Closing::Replace))
        return;
    QFile file(path);
    std::optional<KeptGame> game;
    if (file.open(QIODevice::ReadOnly))
        game = readKept(file.readAll());
    const QString error = game ? openText(game->pgn, QDir::toNativeSeparators(path), tr("Kept game"))
                               : tr("Could not open %1: %2").arg(QDir::toNativeSeparators(path), file.error() ? file.errorString() : tr("not a kept game"));
    if (!error.isEmpty()) {
        QMessageBox::warning(insights_, tr("Open game"), error);
        return;
    }
    keptPath_ = path;
    activateWindow();
    raise();
}

// New puzzles of one phase, from the Insights' Mistakes tab: only that phase ticked in Phase
void MainWindow::phasePuzzles(int phase)
{
    static const char *phases[] = {"opening", "middlegame", "endgame"};
    fillPuzzleFilters();
    puzzlePhase_->tick({QString::fromLatin1(phases[phase])});
    QSettings().setValue("puzzlePhase", puzzlePhase_->ticked());
    {
        const QSignalBlocker blocker(newPuzzles_);
        newPuzzles_->setChecked(true);
    }
    keptPuzzle_.reset();
    if (puzzles_)
        nextPuzzle();
    else
        puzzlesClicked();
    activateWindow();
    raise();
}

void MainWindow::pasteClicked()
{
    bool ok = false;
    const QString text = QInputDialog::getMultiLineText(this, tr("Paste game"),
                                                        tr("Enter a game in PGN or a position in FEN:"),
                                                        QString(), &ok);
    if (!ok || text.trimmed().isEmpty() || !closeAnalysis(Closing::Replace))
        return;
    if (const QString error = openText(text.toStdString(), tr("the pasted text"), tr("Pasted game")); !error.isEmpty())
        QMessageBox::warning(this, tr("Paste game"), error);
}

void MainWindow::loadInput()
{
    const QString text = analysisInput_->text();
    if (text.trimmed().isEmpty() || !closeAnalysis(Closing::Replace))
        return;
    if (const QString error = openText(text.toStdString(), tr("the pasted text"), tr("Pasted game")); !error.isEmpty()) {
        QMessageBox::warning(this, tr("Load game"), error);
        return;
    }
    analysisInput_->clear();
}

void MainWindow::openClicked()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Open game"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
                                                      tr("PGN files (*.pgn);;All files (*)"));
    if (path.isEmpty() || !closeAnalysis(Closing::Replace))
        return;
    if (const QString error = openGame(path); !error.isEmpty())
        QMessageBox::warning(this, tr("Open game"), error);
}

MainWindow::Status MainWindow::gameStatus(Result result) const
{
    if (puzzles_)
        return puzzleStatus();
    if (openings_)
        return lineStatus();
    if (replay_)
        return replayStatus_;
    const QString opponent = QStringLiteral("Maia-3");
    const Color maia = opposite(user_);
    const auto win = [](const QString &why) { return Status{tr("You win"), {why}, Tone::Good, QStringLiteral("\u2713")}; };
    const auto loss = [&](const QString &why) { return Status{tr("%1 wins").arg(opponent), {why}, Tone::Bad, QStringLiteral("\u00d7")}; };
    const auto draw = [](const QString &why) { return Status{tr("Draw"), {why}, Tone::Draw, QStringLiteral("\u00bd")}; };
    if (resigned_)
        return *resigned_ == user_ ? loss(tr("You resigned.")) : win(tr("%1 resigned.").arg(opponent));
    if (drawAgreed_)
        return draw(tr("By agreement."));
    if (flagged_) {
        if (!board_.canMate(opposite(*flagged_)))
            return draw(tr("Time ran out, with no mate possible."));
        return *flagged_ == user_ ? loss(tr("Your time ran out.")) : win(tr("%1's time ran out.").arg(opponent));
    }
    if (result == Result::Checkmate)
        return board_.sideToMove() == user_ ? loss(tr("Checkmate.")) : win(tr("Checkmate."));
    if (result != Result::Ongoing)
        return draw(drawReason(result));
    const QString color = user_ == White ? tr("White") : tr("Black");
    if (waiting_ && !maiaInstalled_)
        return {tr("Maia-3 is missing"), {tr("See the README.")}, Tone::Bad, QStringLiteral("!")};
    if (waiting_)
        return {board_.sideToMove() == user_ ? tr("Press Start or move") : tr("Press Start or premove"), {tr("You play %1.").arg(color)}, Tone::Neutral, {}, user_};
    if (board_.sideToMove() != user_) {
        if (!maiaError_.isEmpty())
            return {tr("Maia-3 is not working"), {maiaError_}, Tone::Bad, QStringLiteral("!")};
        return {maia_->loading() ? tr("Maia-3 is starting…") : tr("%1 is thinking…").arg(opponent), {}, Tone::Busy, {}, maia};
    }
    return {tr("Your move"), board_.inCheck() ? QStringList{tr("You are in check.")} : QStringList{}, Tone::Good, {}, user_};
}

bool MainWindow::reviewFinished() const
{
    return reviewing_ && std::all_of(evals_.begin(), evals_.end(), [](const auto &e) { return e.has_value(); });
}

// Starts a review of the game, or while reviewing, leaves it.
void MainWindow::reviewClicked()
{
    if (reviewing_) {
        leaveReview();
        refresh();
        return;
    }
    if (!stockfishInstalled_ || !gameOver() || puzzles_ || studying())
        return;
    reviewing_ = true;
    reviewClock_.start();
    stockfishError_.clear();
    std::string fen;
    const std::vector<Move> moves = movesFromStart(board_, fen);
    Board board;
    board.setFen(fen);
    bookMoves_ = openingBook().bookMoves(board, moves);

    // every position in order; where the game has ended there is nothing to ask. A failure to start Stockfish is told
    // at once, so the labels are sized first.
    evals_.assign(moves.size() + 1, std::nullopt);
    labels_.assign(moves.size(), std::nullopt);
    threatEvals_.assign(moves.size(), std::nullopt);
    threatAsked_.assign(moves.size(), false);
    bestThreatEvals_.assign(moves.size(), std::nullopt);
    bestThreatAsked_.assign(moves.size(), false);
    QStringList uci;
    for (size_t i = 0; i <= moves.size() && stockfishError_.isEmpty(); ++i) {
        const Result result = board.result();
        if (result == Result::Checkmate)
            evals_[i] = Evaluation{EngineLine{Score{true, 0}, {}}};
        else if (result == Result::Stalemate)
            evals_[i] = Evaluation{EngineLine{}};
        else
            stockfish_->evaluate(int(i), QString::fromStdString(fen), uci);
        if (i < moves.size()) {
            uci << QString::fromStdString(uciName(moves[i]));
            board.makeMove(moves[i]);
        }
    }
    // Maia-3 scores the moves, for the estimated ratings and how likely each move is, on the threads Stockfish leaves
    QStringList played;
    sideMoves_ = {0, 0};
    for (size_t i = 0; i < moves.size(); ++i) {
        played << QString::fromStdString(uciName(moves[i]));
        ++sideMoves_[sideAt(int(i))];
    }
    maiaScoring_ = maiaReviewInstalled_ && !moves.empty();
    if (maiaScoring_)
        maiaReview_->score(QString::fromStdString(fen), played, std::max(1, QThread::idealThreadCount() - Stockfish::defaultCount()));
    showRating();

    // from the start, as the key moves are found from there
    viewPly_ = moves.empty() ? -1 : 0;
    updateReview();
    refresh();
}

void MainWindow::leaveReview()
{
    leftReview_ = {gameKey(), shownPly()};
    stopReview();
}

std::string MainWindow::gameKey() const
{
    std::string fen, key;
    for (Move m : movesFromStart(board_, fen))
        key += ' ' + uciName(m);
    return fen + key;
}

void MainWindow::stopReview()
{
    showNoteArrows({});
    clearLive();
    maiaReview_->cancel();
    maiaScoring_ = false;
    maiaScores_.reset();
    practicalEvals_.clear();
    chartEvals_.clear();
    ratings_ = {};
    maiaReviewError_.clear();
    reviewing_ = false;
    reviewClock_.invalidate();
    stockfishError_.clear();
    accuracy_.reset();
    retryPly_ = -1;
    retryMove_ = {};
    retryLabel_.reset();
    retryEval_.reset();
    --retryId_;
    branchPly_ = -1;
    branch_.clear();
    branchShown_ = 0;
}

// whether the game shows Stockfish's help: any switch of Settings > While playing on, in a game against Maia-3
bool MainWindow::helping() const
{
    return stockfishInstalled_ && maiaInstalled_ && !reviewing_ && !puzzles_ && !studying() && !analysis_ && !replay_ &&
           (liveBar_->isChecked() || liveFeedback_->isChecked() || liveBest_->isChecked() || liveThreat_->isChecked());
}

// Asks Stockfish, as the review does, for what the help shows, each position once: the shown position and the latest,
// each with the two before it for the labels of their moves, the latest first; and on the user's turn what the side
// that just moved threatens. Moves taken back drop their evaluations, and the searches still running, which may be
// of them.
void MainWindow::askLive()
{
    if (reviewing_)
        return;
    if (!helping()) {
        if (!liveAsked_.empty())
            clearLive();
        return;
    }
    std::string fen;
    const std::vector<Move> moves = movesFromStart(board_, fen);
    // moves taken back
    size_t same = 0;
    while (same < liveLine_.size() && same < moves.size() && liveLine_[same] == moves[same])
        ++same;
    if (same < liveLine_.size()) {
        stockfish_->clear();
        evals_.resize(same + 1);
        threatEvals_.resize(same);
        threatAsked_.resize(same);
        liveAsked_.resize(same + 1);
        for (size_t p = 0; p < liveAsked_.size(); ++p)
            liveAsked_[p] = evals_[p].has_value();
        for (size_t i = 0; i < threatAsked_.size(); ++i)
            threatAsked_[i] = threatEvals_[i].has_value();
        liveThreatRequest_.clear();
        liveThreatEval_.reset();
    }
    const bool changed = liveAsked_.empty() || moves != liveLine_;
    liveLine_ = moves;
    evals_.resize(moves.size() + 1);
    liveAsked_.resize(moves.size() + 1);
    threatEvals_.resize(moves.size());
    threatAsked_.resize(moves.size());
    if (changed) {
        Board start;
        start.setFen(fen);
        bookMoves_ = openingBook().bookMoves(start, moves);
    }

    // where the game has ended there is nothing to ask
    bool settled = false;
    const auto ask = [&](int ply) {
        if (ply < 0 || liveAsked_[size_t(ply)])
            return;
        liveAsked_[size_t(ply)] = true;
        Board board = positionAt(ply);
        if (board.result() == Result::Checkmate) {
            evals_[size_t(ply)] = Evaluation{EngineLine{Score{true, 0}, {}}};
            settled = true;
        } else if (board.result() == Result::Stalemate) {
            evals_[size_t(ply)] = Evaluation{EngineLine{}};
            settled = true;
        } else {
            std::string start;
            QStringList uci;
            for (Move m : movesFromStart(board, start))
                uci << QString::fromStdString(uciName(m));
            stockfish_->evaluate(ply, QString::fromStdString(start), uci, true);
        }
    };
    for (int base : {shownPly(), int(moves.size())})
        for (int ply = base - 2; ply <= base; ++ply)
            ask(ply);
    if (changed || settled)
        updateReview();

    // the threat, from a search of the latest position with the other side to move; none in check
    std::optional<Board> passed;
    if (liveThreat_->isChecked() && !gameOver() && board_.sideToMove() == user_ && !botThinking() && !board_.inCheck()) {
        passed = board_;
        passed->makeNullMove();
    }
    if (const QString request = passed ? QString::fromStdString(passed->fen()) : QString(); request != liveThreatRequest_) {
        liveThreatRequest_ = request;
        liveThreatEval_.reset();
        ++liveThreatId_;
        if (passed)
            stockfish_->evaluateLine(liveThreatIds + liveThreatId_, request, {});
    }
}

// Stockfish's searches stopped, and what was asked for the review or the help dropped
void MainWindow::clearLive()
{
    stockfish_->clear();
    evals_.clear();
    labels_.clear();
    threatEvals_.clear();
    threatAsked_.clear();
    bestThreatEvals_.clear();
    bestThreatAsked_.clear();
    liveAsked_.clear();
    liveLine_.clear();
    liveThreatRequest_.clear();
    liveThreatEval_.reset();
    ++liveThreatId_;
}

// The help as the switches have it: the shown position's evaluation on the bar, the shown move's badge and the
// review's comment on it, and on the user's turn in the latest position Stockfish's best move and the threat
void MainWindow::showLive(const Board &shown)
{
    const int ply = shownPly();
    if (liveBar_->isChecked())
        view_->setEvaluation(barWin(evals_[size_t(ply)], sideAt(ply)), whiteWin(ply) ? barText(evals_[size_t(ply)]->front().score, sideAt(ply)) : QString());
    if (liveFeedback_->isChecked()) {
        if (ply > 0 && ply - 1 < int(labels_.size()) && labels_[size_t(ply - 1)])
            view_->setBadge(shown.lastMove().to, *labels_[size_t(ply - 1)]);
        showComment(moveComment(ply));
    }
    const bool userTurn = viewPly_ < 0 && !gameOver() && board_.sideToMove() == user_ && !botThinking();
    if (liveBest_->isChecked() && userTurn && whiteWin(ply) && !evals_[size_t(ply)]->front().moves.empty()) {
        const Move best = evals_[size_t(ply)]->front().moves.front();
        view_->setHint(best.from, best.to);
    }
    if (liveThreat_->isChecked() && userTurn && liveThreatEval_ && !liveThreatEval_->empty() && !liveThreatEval_->front().moves.empty()) {
        const Move threat = liveThreatEval_->front().moves.front();
        view_->setThreat(threat.from, threat.to);
    }
}

void MainWindow::evaluated(int id, const std::vector<EngineLine> &lines)
{
    if (id >= 0) {
        evals_[id] = lines;
        askPractical(id);
        askChart(id);
        updateReview();
    } else {
        // what the move tried again is worth, from the opponent's best reply
        const Score after = lines.empty() ? Score{} : lines.front().score;
        retryLabel_ = classify(chancesLost(evals_[retryPly_]->front().score, after), false);
        retryEval_ = lines;
    }
    refresh();
}

void MainWindow::updateReview()
{
    std::string fen;
    const std::vector<Move> moves = movesFromStart(board_, fen);
    Board start;
    start.setFen(fen);
    std::vector<std::optional<double>> practical;
    for (int ply = 0; ply < int(evals_.size()); ++ply)
        practical.push_back(practicalWin(ply));
    labels_ = labelMoves(evals_, start, moves, bookMoves_, maiaScores_ ? maiaScores_->chances : std::vector<MoveChances>{},
                         {chanceRating(White), chanceRating(Black)}, practical, threatEvals_, bestThreatEvals_);
    Board board = start;
    for (int i = 0; i < int(labels_.size()) && i < int(threatAsked_.size()); ++i) {
        const bool tricky = i < int(bestThreatAsked_.size()) && trickyCandidate(board, moves[size_t(i)], labels_[i], i);
        const bool judged = labels_[i] && (*labels_[i] != Label::Book || (i + 1 < int(labels_.size()) && labels_[i + 1] && *labels_[i + 1] != Label::Book));
        if (judged && !threatAsked_[i])
            askThreat(i);
        if (tricky && !bestThreatAsked_[i])
            askBestThreat(i);
        board.makeMove(moves[size_t(i)]);
    }
    std::vector<double> wins;
    for (int i = 0; i < int(evals_.size()); ++i)
        if (const std::optional<double> win = whiteWin(i))
            wins.push_back(*win);
    accuracy_ = wins.size() == evals_.size() ? gameAccuracy(wins, firstSide_) : std::nullopt;
    phases_ = gamePhases(start, moves);
    const auto ranges = phaseMoves(phases_, int(moves.size()));
    for (size_t k = 0; k < ranges.size(); ++k)
        phaseAccuracy_[k] = accuracy_ ? accuracyBetween(wins, firstSide_, ranges[k].first, ranges[k].second) : std::array<std::optional<double>, 2>{};
    updateBranch();
    keepReview();
    keepMistakes();
}

// White's chances after `ply` moves, if Stockfish has evaluated the position
std::optional<double> MainWindow::whiteWin(int ply) const
{
    if (ply < 0 || ply >= int(evals_.size()) || !evals_[ply] || evals_[ply]->empty())
        return std::nullopt;
    const double win = winPercent(evals_[ply]->front().score);
    return sideAt(ply) == White ? win : 100 - win;
}

// Asks Stockfish for the moves practicalMoves adds in the position after `ply` moves, once Maia-3 has scored the
// game and Stockfish has evaluated the position.
void MainWindow::askPractical(int ply)
{
    if (ply >= int(practicalEvals_.size()) || practicalEvals_[ply] || !evals_[ply])
        return;
    const Board board = positionAt(ply);
    const Move played = positionAt(ply + 1).lastMove();
    const std::vector<std::string> moves = practicalMoves(maiaScores_->chances[size_t(ply)], chanceRating(sideAt(ply)), *evals_[ply], played);
    if (moves.empty()) {
        practicalEvals_[ply] = Evaluation{};
        return;
    }
    std::string fen;
    QStringList uci, search;
    for (Move m : movesFromStart(board, fen))
        uci << QString::fromStdString(uciName(m));
    for (const std::string &m : moves)
        search << QString::fromStdString(m);
    stockfish_->evaluateMoves(practicalIds + ply, QString::fromStdString(fen), uci, search);
}

// Asks Stockfish for the moves ratingMoves gives in the position after `ply` moves that it has not scored and
// practicalMoves does not add, once Maia-3 has scored the game and Stockfish has evaluated the position
void MainWindow::askChart(int ply)
{
    if (ply >= int(chartEvals_.size()) || chartEvals_[ply] || !evals_[ply])
        return;
    Board board = positionAt(ply);
    const Move played = positionAt(ply + 1).lastMove();
    const MoveChances &chances = maiaScores_->chances[size_t(ply)];
    std::vector<std::string> asked = practicalMoves(chances, chanceRating(sideAt(ply)), *evals_[ply], played);
    asked.push_back(uciName(played));
    for (const EngineLine &line : *evals_[ply])
        if (!line.moves.empty())
            asked.push_back(uciName(line.moves.front()));
    std::vector<std::string> legal;
    for (Move m : board.legalMoves())
        legal.push_back(uciName(m));
    QStringList search;
    for (const std::string &m : ratingMoves(chances))
        if (std::find(asked.begin(), asked.end(), m) == asked.end() && std::find(legal.begin(), legal.end(), m) != legal.end())
            search << QString::fromStdString(m);
    if (search.isEmpty()) {
        chartEvals_[ply] = Evaluation{};
        return;
    }
    std::string fen;
    QStringList uci;
    for (Move m : movesFromStart(board, fen))
        uci << QString::fromStdString(uciName(m));
    stockfish_->evaluateMoves(chartIds + ply, QString::fromStdString(fen), uci, search);
}

bool MainWindow::practicalScoring() const
{
    const auto unknown = [](const auto &e) { return !e.has_value(); };
    return std::any_of(practicalEvals_.begin(), practicalEvals_.end(), unknown) || std::any_of(chartEvals_.begin(), chartEvals_.end(), unknown);
}

// Asks Stockfish what the move after `ply` moves threatens, for the reasons of that move and the next one. There is
// nothing to search where the opponent is in check after it or the game has ended.
void MainWindow::askThreat(int ply)
{
    threatAsked_[ply] = true;
    const Move move = positionAt(ply + 1).lastMove();
    const std::optional<Board> flipped = threatPosition(positionAt(ply), move);
    if (!flipped) {
        threatEvals_[ply] = Evaluation{};
        return;
    }
    stockfish_->evaluateLine(threatIds + ply, QString::fromStdString(flipped->fen()), {});
}

// Asks Stockfish what the best move in the position after `ply` moves threatens, where the move played may be
// Tricky. As for the move played, there is nothing to search after a capture, nor where the opponent is in check or
// the game has ended.
void MainWindow::askBestThreat(int ply)
{
    bestThreatAsked_[ply] = true;
    const Move best = evals_[ply]->front().moves.front();
    const std::optional<Board> flipped = best.isCapture() ? std::nullopt : threatPosition(positionAt(ply), best);
    if (!flipped) {
        bestThreatEvals_[ply] = Evaluation{};
        return;
    }
    stockfish_->evaluateLine(bestThreatIds + ply, QString::fromStdString(flipped->fen()), {});
}

// whether the move from the position after `ply` moves, `board`, labelled `label`, may be Tricky, so that the review
// searches what it and the best move threaten: labelled Good, Inaccuracy or Tricky, with Maia-3's chances there and
// the opponent's practical chances after it
bool MainWindow::trickyCandidate(const Board &board, Move move, std::optional<Label> label, int ply) const
{
    if (!label || (*label != Label::Good && *label != Label::Inaccuracy && *label != Label::Tricky) || !maiaScores_ ||
        ply >= int(maiaScores_->chances.size()) || evals_[size_t(ply)]->front().moves.empty())
        return false;
    const std::optional<double> practicalAfter = practicalWin(ply + 1);
    return practicalAfter && chess::mayBeTricky(board, move, maiaScores_->chances[size_t(ply)], chanceRating(board.sideToMove()),
                                                evals_[size_t(ply) + 1]->front().score, *practicalAfter);
}

bool MainWindow::threatsSearching() const
{
    for (size_t i = 0; i < threatAsked_.size(); ++i)
        if ((threatAsked_[i] && !threatEvals_[i]) || (i < bestThreatAsked_.size() && bestThreatAsked_[i] && !bestThreatEvals_[i]))
            return true;
    return false;
}

// the mover's practical chances in the position after `ply` moves, once Stockfish has scored its likely moves
std::optional<double> MainWindow::practicalWin(int ply) const
{
    if (ply < 0 || ply >= int(practicalEvals_.size()) || !practicalEvals_[ply] || !evals_[ply] || !evals_[ply + 1] || evals_[ply + 1]->empty())
        return std::nullopt;
    return practicalChances(maiaScores_->chances[size_t(ply)], chanceRating(sideAt(ply)), *evals_[ply], *practicalEvals_[ply],
                            positionAt(ply + 1).lastMove(), evals_[ply + 1]->front().score);
}

namespace {

// what a move is, by its label: the sentence, and the label's word in it
const struct {
    const char *sentence, *word;
} verdicts[] = {{QT_TRANSLATE_NOOP("MainWindow", "%1 is a %2"), QT_TRANSLATE_NOOP("MainWindow", "book move")},
                {QT_TRANSLATE_NOOP("MainWindow", "%1 is %2"), QT_TRANSLATE_NOOP("MainWindow", "brilliant")},
                {QT_TRANSLATE_NOOP("MainWindow", "%1 is a %2"), QT_TRANSLATE_NOOP("MainWindow", "great move")},
                {QT_TRANSLATE_NOOP("MainWindow", "%1 is %2"), QT_TRANSLATE_NOOP("MainWindow", "tricky")},
                {QT_TRANSLATE_NOOP("MainWindow", "%1 is the %2"), QT_TRANSLATE_NOOP("MainWindow", "best move")},
                {QT_TRANSLATE_NOOP("MainWindow", "%1 is %2"), QT_TRANSLATE_NOOP("MainWindow", "excellent")},
                {QT_TRANSLATE_NOOP("MainWindow", "%1 is %2"), QT_TRANSLATE_NOOP("MainWindow", "good")},
                {QT_TRANSLATE_NOOP("MainWindow", "%1 is an %2"), QT_TRANSLATE_NOOP("MainWindow", "inaccuracy")},
                {QT_TRANSLATE_NOOP("MainWindow", "%1 is a %2"), QT_TRANSLATE_NOOP("MainWindow", "mistake")},
                {QT_TRANSLATE_NOOP("MainWindow", "%1 is a %2"), QT_TRANSLATE_NOOP("MainWindow", "miss")},
                {QT_TRANSLATE_NOOP("MainWindow", "%1 is a %2"), QT_TRANSLATE_NOOP("MainWindow", "blunder")}};
static_assert(std::size(verdicts) == labelCount);

const char *const phaseNames[] = {QT_TRANSLATE_NOOP("MainWindow", "Opening"), QT_TRANSLATE_NOOP("MainWindow", "Middlegame"),
                                  QT_TRANSLATE_NOOP("MainWindow", "Endgame")};

const char *const pieceNouns[] = {"", QT_TRANSLATE_NOOP("MainWindow", "pawn"), QT_TRANSLATE_NOOP("MainWindow", "knight"),
                                  QT_TRANSLATE_NOOP("MainWindow", "bishop"), QT_TRANSLATE_NOOP("MainWindow", "rook"),
                                  QT_TRANSLATE_NOOP("MainWindow", "queen"), QT_TRANSLATE_NOOP("MainWindow", "king")};
const char *const piecePlurals[] = {"", QT_TRANSLATE_NOOP("MainWindow", "pawns"), QT_TRANSLATE_NOOP("MainWindow", "knights"),
                                    QT_TRANSLATE_NOOP("MainWindow", "bishops"), QT_TRANSLATE_NOOP("MainWindow", "rooks"),
                                    QT_TRANSLATE_NOOP("MainWindow", "queens"), QT_TRANSLATE_NOOP("MainWindow", "kings")};

// pieces as in "a rook and two pawns", the most valuable first; empty if there are none or they are of more than
// `kinds` types
QString piecesText(std::vector<PieceType> types, size_t kinds)
{
    static constexpr int order[] = {0, 1, 2, 2, 3, 4, 5}; // a bishop and a knight count the same, the bishop first
    std::sort(types.begin(), types.end(), [](PieceType a, PieceType b) { return order[a] != order[b] ? order[a] > order[b] : a > b; });
    QStringList parts;
    for (size_t i = 0; i < types.size();) {
        size_t n = 1;
        while (i + n < types.size() && types[i + n] == types[i])
            ++n;
        parts << (n == 1   ? translated("a %1").arg(translated(pieceNouns[types[i]]))
                  : n == 2 ? translated("two %1").arg(translated(piecePlurals[types[i]]))
                  : n == 3 ? translated("three %1").arg(translated(piecePlurals[types[i]]))
                           : translated("%1 %2").arg(n).arg(translated(piecePlurals[types[i]])));
        i += n;
    }
    if (parts.isEmpty() || parts.size() > int(kinds))
        return {};
    return parts.size() == 1 ? parts[0] : translated("%1 and %2").arg(parts.mid(0, parts.size() - 1).join(", "), parts.back());
}

// what a reason's line wins: "the knight on c3", "a knight", "a rook for a bishop", "the exchange", or "material"
// where that is not just the pieces or they are of more than two types, or one for what is given
QString materialText(const Reason &reason)
{
    if (!reason.exact || reason.won.empty())
        return translated("material");
    if (reason.won.size() == 1 && reason.given.empty() && reason.won[0].second >= 0)
        return translated("the %1 on %2").arg(translated(pieceNouns[reason.won[0].first]), QString::fromStdString(squareName(reason.won[0].second)));
    std::vector<PieceType> won;
    for (auto [type, square] : reason.won)
        won.push_back(type);
    if (won == std::vector{Rook} && reason.given.size() == 1 && (reason.given[0] == Knight || reason.given[0] == Bishop))
        return translated("the exchange");
    const QString wonText = piecesText(won, 2), givenText = piecesText(reason.given, 1);
    if (wonText.isEmpty() || (!reason.given.empty() && givenText.isEmpty()))
        return translated("material");
    return reason.given.empty() ? wonText : translated("%1 for %2").arg(wonText, givenText);
}

// how a position stands for the mover, naming the side ahead, as in "White is better": now, before, or still
enum class Tense { Now, Before, Still };
QString standingText(Standing standing, Color mover, Tense tense)
{
    static const char *const texts[3][3] = {
        {QT_TRANSLATE_NOOP("MainWindow", "%1 is winning"), QT_TRANSLATE_NOOP("MainWindow", "%1 is better"), QT_TRANSLATE_NOOP("MainWindow", "the game is level")},
        {QT_TRANSLATE_NOOP("MainWindow", "%1 was winning"), QT_TRANSLATE_NOOP("MainWindow", "%1 was better"), QT_TRANSLATE_NOOP("MainWindow", "the game was level")},
        {QT_TRANSLATE_NOOP("MainWindow", "%1 is still winning"), QT_TRANSLATE_NOOP("MainWindow", "%1 is still better"),
         QT_TRANSLATE_NOOP("MainWindow", "the game is still level")}};
    const int ahead = int(standing) - int(Standing::Level);
    const QString text = translated(texts[int(tense)][2 - std::abs(ahead)]);
    if (ahead == 0)
        return text;
    return text.arg((ahead > 0) == (mover == White) ? translated("White") : translated("Black"));
}

// what a move does, as words after the move: "develops the knight"; castling as two things where it is the only one
QString deedText(const Deed &deed, bool alone)
{
    using Kind = Deed::Kind;
    const QString piece = translated(pieceNouns[deed.piece]), other = translated(pieceNouns[deed.other]);
    const QString square = deed.square >= 0 ? QString::fromStdString(squareName(deed.square)) : QString();
    const QString move = markMove(QString::fromStdString(deed.move));
    switch (deed.kind) {
    case Kind::TakesBack:
        return translated("takes back the %1").arg(piece);
    case Kind::Wins: {
        Reason material;
        material.won = deed.won;
        material.given = deed.given;
        material.exact = deed.exact;
        return translated("wins %1").arg(materialText(material));
    }
    case Kind::Trades:
        return deed.piece == deed.other ? translated("trades %1").arg(translated(piecePlurals[deed.piece])) : translated("trades the %1 for the %2").arg(piece, other);
    case Kind::Promotes:
        return translated("promotes to a %1").arg(piece);
    case Kind::Saves:
        return translated("moves the attacked %1 to safety").arg(piece);
    case Kind::Defends:
        return translated("defends the %1 on %2").arg(piece, square);
    case Kind::Stops:
        return deed.mate > 1 ? translated("stops the mate starting with %1").arg(move) : translated("stops %1").arg(move);
    case Kind::Attacks:
        return translated("attacks the %1 on %2").arg(piece, square);
    case Kind::Pins:
        return translated("pins the %1 to the %2").arg(piece, other);
    case Kind::Castles:
        return alone ? translated("brings the king to safety and the rook into play") : translated("brings the king to safety");
    case Kind::Develops:
        return translated("develops the %1").arg(piece);
    case Kind::ClaimsCentre:
        return translated("claims the centre");
    case Kind::Frees:
        return translated("frees the %1 on %2").arg(piece, square);
    case Kind::PreparesCastling:
        return translated("prepares to castle");
    case Kind::OpenFile:
        return translated("puts the rook on the open %1-file").arg(square.left(1));
    case Kind::HalfOpenFile:
        return translated("puts the rook on the half-open %1-file").arg(square.left(1));
    case Kind::ConnectsRooks:
        return translated("connects the rooks");
    case Kind::PushesPassed:
        return translated("pushes the passed pawn");
    case Kind::CreatesPassed:
        return square.isEmpty() ? translated("creates a passed pawn") : translated("creates a passed pawn on %1").arg(square);
    case Kind::KingToPassed:
        return translated("brings the king closer to the passed pawn on %1").arg(square);
    case Kind::KingToCentre:
        return translated("brings the king towards the centre");
    case Kind::KingToPawns:
        return translated("brings the king closer to the pawns");
    case Kind::Blocks:
        return translated("blocks the passed pawn on %1").arg(square);
    case Kind::Prepares:
        return translated("prepares %1").arg(move);
    case Kind::Provokes:
        return translated("provokes %1, with %2 to follow").arg(move, markMove(QString::fromStdString(deed.back)));
    case Kind::ThreatensMate:
        return deed.mate > 1 ? translated("threatens mate in %1, starting with %2").arg(deed.mate).arg(move) : translated("threatens %1").arg(move);
    }
    return {};
}

// one or two things a move does, joined by "and"
QString deedsText(const std::vector<Deed> &deeds)
{
    if (deeds.size() == 1)
        return deedText(deeds[0], true);
    const QString first = deedText(deeds[0], false);
    return (first.contains(',') ? translated("%1, and %2") : translated("%1 and %2")).arg(first, deedText(deeds[1], false));
}

// a line of moves in a sentence: "1... e5 2. Nf3"
QString markedLine(const std::vector<std::string> &moves)
{
    QStringList marked;
    for (const std::string &m : moves)
        marked << markMove(QString::fromStdString(m));
    return marked.join(' ');
}

} // namespace

QString verdict(Label label, const QString &move)
{
    return translated(verdicts[int(label)].sentence).arg(markMove(move), markLabel(label, translated(verdicts[int(label)].word)));
}

QString reasonText(const Reason &reason, Color mover)
{
    using Kind = Reason::Kind;
    const QString move = markMove(QString::fromStdString(reason.move)), played = markMove(QString::fromStdString(reason.played));
    switch (reason.kind) {
    case Kind::None:
        return {};
    case Kind::AllowsMate:
        return reason.mate == 1 ? translated("This allows mate: %1.").arg(move) : translated("This allows mate in %1, starting with %2.").arg(reason.mate).arg(move);
    case Kind::MissesMate:
        return reason.mate == 1 ? translated("%1 would have been mate.").arg(move) : translated("%1 would have forced mate in %2.").arg(move).arg(reason.mate);
    case Kind::MissesDraw:
        return translated("%1 would have forced a draw by perpetual check.").arg(move);
    case Kind::ForcesMate: {
        const QString side = mover == White ? translated("White") : translated("Black");
        return reason.mate == 1 ? translated("After this, %1 mates next move.").arg(side) : translated("After this, %1 mates in %2.").arg(side).arg(reason.mate);
    }
    case Kind::ThreatensMate:
        return reason.mate == 1 ? translated("This threatens %1.").arg(move) : translated("This threatens mate in %1, starting with %2.").arg(reason.mate).arg(move);
    case Kind::Hangs:
        return translated("This hangs the %1 on %2.").arg(translated(pieceNouns[reason.won[0].first]), QString::fromStdString(squareName(reason.won[0].second)));
    case Kind::Allows:
        return translated("This allows %1, which wins %2.").arg(move, materialText(reason));
    case Kind::MissedWin:
        return translated("%1 would have won %2.").arg(move, materialText(reason));
    case Kind::MissedRecapture:
        return translated("%1 would have taken back the %2.").arg(move, translated(pieceNouns[reason.won[0].first]));
    case Kind::Threatens:
        return translated("This threatens %1, winning %2.").arg(move, materialText(reason));
    case Kind::GivesUp: {
        const QString what = materialText(reason);
        if (reason.mate == 1)
            return translated("%1 gives up %2 and mates next move.").arg(played, what);
        if (reason.mate > 1)
            return translated("%1 gives up %2 and forces mate in %3.").arg(played, what).arg(reason.mate);
        if (reason.move.empty())
            return translated("%1 gives up %2.").arg(played, what);
        if (reason.to <= reason.from)
            return translated("%1 gives up %2. Next best: %3\u00a0(%4).").arg(played, what, move, scoreText(reason.score, mover));
        const QString side = mover == White ? translated("White") : translated("Black");
        if (reason.to == Standing::Winning)
            return translated("Only %1 keeps %2 winning, giving up %3.").arg(played, side, what);
        if (reason.to == Standing::Better)
            return translated("Only %1 keeps %2's advantage, giving up %3.").arg(played, side, what);
        return translated("Only %1 keeps the game level, giving up %2.").arg(played, what);
    }
    case Kind::OnlyGood: {
        QStringList good;
        for (const std::string &m : reason.good)
            good << markMove(QString::fromStdString(m));
        if (good.size() == 1)
            return translated("Only %1 is good here. Next best: %2\u00a0(%3).").arg(good[0], move, scoreText(reason.score, mover));
        return translated("Only %1 are good here. Next best: %2\u00a0(%3).")
            .arg(translated("%1 and %2").arg(good.mid(0, good.size() - 1).join(", "), good.back()), move, scoreText(reason.score, mover));
    }
    case Kind::MissedChance:
        return translated("%1 lets %2's mistake go unpunished.").arg(played, mover == White ? translated("Black") : translated("White"));
    case Kind::Turns:
        return translated("After %1, %2; before, %3.").arg(played, standingText(reason.to, mover, Tense::Now), standingText(reason.from, mover, Tense::Before));
    case Kind::LosesGround:
        return translated("%1 loses ground; %2.").arg(played, standingText(reason.to, mover, Tense::Still));
    case Kind::Does:
        return translated("%1 %2.").arg(played, deedsText(reason.deeds));
    case Kind::LetsReply:
        return translated("%1 allows %2, which %3.").arg(played, move, deedsText(reason.deeds));
    case Kind::BetterWas:
        if (!reason.deeds.empty())
            return translated("%1 was better: it %2.").arg(move, deedsText(reason.deeds));
        return translated("%1 was better, with %2 to follow.").arg(move, markedLine(reason.line));
    case Kind::Continues:
        return translated("Stockfish expects %1.").arg(markedLine(reason.line));
    case Kind::Ends:
        switch (reason.ending) {
        case Result::Checkmate:
            return translated("%1 is checkmate.").arg(played);
        case Result::Stalemate:
            return translated("%1 is stalemate.").arg(played);
        case Result::FiftyMoves:
            return translated("%1 draws by the fifty-move rule.").arg(played);
        case Result::Repetition:
            return translated("%1 draws by repetition.").arg(played);
        case Result::InsufficientMaterial:
            return translated("%1 leaves too little material to mate: a draw.").arg(played);
        case Result::Ongoing:
            break;
        }
        return {};
    }
    return {};
}

// The game's phases with moves, once the review has the game's accuracy
std::vector<MainWindow::PhaseRow> MainWindow::phaseRows() const
{
    if (!accuracy_)
        return {};
    const auto ranges = phaseMoves(phases_, int(evals_.size()) - 1);
    std::vector<PhaseRow> rows;
    for (size_t k = 0; k < ranges.size(); ++k)
        if (ranges[k].first < ranges[k].second)
            rows.push_back({translated(phaseNames[k]), moveName(ranges[k].first), phaseAccuracy_[k]});
    return rows;
}

Color MainWindow::summarySide() const
{
    return replay_ || analysis_ ? (view_->flipped() ? Black : White) : user_;
}

std::optional<GameSummary> MainWindow::gameSummary(Color side) const
{
    if (!reviewing_ || puzzles_)
        return std::nullopt;
    KeptGame game;
    game.moves = movesFromStart(board_, game.startFen);
    game.user = side;
    game.clocks = clocks_;
    game.base = double(baseMs_) / 1000;
    game.increment = increment_;
    game.startPly = openingPlies_;
    // only once every position is evaluated
    for (int i = 0; i < int(evals_.size()); ++i) {
        const std::optional<double> win = whiteWin(i);
        if (!win)
            return std::nullopt;
        game.whiteWins.push_back(*win);
    }
    game.labels = labels_;
    // White's score where the game has ended
    Board end = board_;
    std::optional<double> white;
    if (replay_)
        white = replayResult_ == "1-0" ? std::optional(1.0) : replayResult_ == "0-1" ? std::optional(0.0) : replayResult_ == "1/2-1/2" ? std::optional(0.5) : std::nullopt;
    else if (resigned_)
        white = *resigned_ == White ? 0 : 1;
    else if (drawAgreed_)
        white = 0.5;
    else if (flagged_)
        white = !end.canMate(opposite(*flagged_)) ? 0.5 : *flagged_ == White ? 0 : 1;
    else if (end.result() == Result::Checkmate)
        white = end.sideToMove() == White ? 0 : 1;
    else if (end.result() != Result::Ongoing)
        white = 0.5;
    game.score = white ? (game.user == White ? *white : 1 - *white) : 0;
    // the reasons of the side's moves, as the review gives them
    const auto threatAt = [&](int k) { return k >= 0 && k < int(threatEvals_.size()) && threatEvals_[size_t(k)] ? &*threatEvals_[size_t(k)] : nullptr; };
    std::vector<std::optional<Reason>> reasons(game.moves.size());
    Board board = positionAt(0);
    for (int i = 0; i < int(game.moves.size()); board.makeMove(game.moves[size_t(i)]), ++i)
        if (board.sideToMove() == game.user && i < int(labels_.size()) && labels_[size_t(i)] && size_t(i) + 1 < evals_.size() && evals_[size_t(i)] &&
            evals_[size_t(i) + 1])
            reasons[size_t(i)] = moveReason(board, game.moves[size_t(i)], *labels_[size_t(i)], *evals_[size_t(i)], *evals_[size_t(i) + 1], threatAt(i), threatAt(i - 1), false);
    const CourseResult *courses = reviewedCourses();
    const std::optional<int> left = courses && courses->follow.left >= 0 && !courses->follow.leftLines.empty() ? std::optional(courses->follow.left) : std::nullopt;
    return summarizeGame(game, reasons, white.has_value(), left);
}

QString MainWindow::findingTip(const Finding &finding) const
{
    using Kind = Finding::Kind;
    // the moves, as in "12. Nf3, 14. Bd3 and 20. Qe2"
    QStringList names;
    for (int i : finding.plies)
        names << moveName(i);
    const QString moves = names.size() > 1 ? tr("%1 and %2").arg(QStringList(names.mid(0, names.size() - 1)).join(QStringLiteral(", ")), names.last())
                                           : names.value(0);
    static const std::array<const char *, 3> phaseWords{QT_TR_NOOP("opening"), QT_TR_NOOP("middlegame"), QT_TR_NOOP("endgame")};
    const QString phase = tr(phaseWords[size_t(std::clamp(finding.phase, 0, 2))]);
    const QString accuracy = QString::number(finding.accuracy, 'f', 1);
    switch (finding.kind) {
    case Kind::HangsPiece:
        return tr("%1 left a piece to be taken for nothing.").arg(moves) + '\n' + tr("Click for hanging piece puzzles.");
    case Kind::MissesMate:
        return tr("%1 missed a mate in %2.").arg(moves).arg(finding.mate) + '\n' +
               (finding.mate <= 1 ? tr("Click for mate in 1 puzzles.") : finding.mate == 2 ? tr("Click for mate in 2 puzzles.") : tr("Click for mate in 3 or more puzzles."));
    case Kind::MissesWin:
        switch (finding.motif) {
        case Motif::Fork:
            return tr("%1 missed a fork.").arg(moves) + '\n' + tr("Click for fork puzzles.");
        case Motif::Pin:
            return tr("%1 missed a pin.").arg(moves) + '\n' + tr("Click for pin puzzles.");
        case Motif::Skewer:
            return tr("%1 missed a skewer.").arg(moves) + '\n' + tr("Click for skewer puzzles.");
        case Motif::HangingPiece:
            return tr("%1 missed a piece to be taken for nothing.").arg(moves) + '\n' + tr("Click for hanging piece puzzles.");
        case Motif::None:
            break;
        }
        return tr("%1 missed a way to win material.").arg(moves) + '\n' + tr("Click for %1 puzzles.").arg(phase);
    case Kind::AllowsMate:
        return tr("%1 allowed a mate in %2.").arg(moves).arg(finding.mate) + '\n' + tr("Click for defensive move puzzles.");
    case Kind::AllowsWin:
        return tr("%1 allowed a way to win material.").arg(moves) + '\n' + tr("Click for defensive move puzzles.");
    case Kind::LeavesCourse: {
        const CourseResult *courses = reviewedCourses();
        const QString course = courses && !courses->follow.leftLines.empty() ? QString::fromStdString(MainWindow::courses()[size_t(courses->follow.leftLines.front().first)].name) : QString();
        return tr("%1 left the %2 course.").arg(moves, course) + '\n' + tr("Click to practise the course's line.");
    }
    case Kind::LetsSlip:
        return tr("%1 let a winning position slip.").arg(moves) + '\n' +
               (finding.phase == 2 ? tr("Click to practise endgames.") : tr("Click for %1 puzzles.").arg(phase));
    case Kind::TimeTrouble:
        return tr("Little time was left for %1.").arg(moves);
    case Kind::WeakPhase:
        return tr("Accuracy in the %1: %2.").arg(phase, accuracy) + '\n' + tr("Click for %1 puzzles.").arg(phase);
    case Kind::Converts:
        return tr("Winning after %1, and the game was won.").arg(moves);
    case Kind::Saves:
        return tr("Losing before %1, and the game was not lost.").arg(moves);
    case Kind::StrongMoves:
        return tr("Great or brilliant: %1.").arg(moves);
    case Kind::FindsMate:
        return tr("Mate found with %1.").arg(moves);
    case Kind::StrongPhase:
        return tr("Accuracy in the %1: %2.").arg(phase, accuracy);
    case Kind::NoneHung:
        return tr("No piece was left to be taken for nothing, and no mate was allowed.");
    }
    return {};
}

void MainWindow::practise(const Finding &finding)
{
    using Kind = Finding::Kind;
    switch (finding.kind) {
    case Kind::HangsPiece:
        practisePuzzles(QStringLiteral("hangingPiece"), -1);
        break;
    case Kind::MissesMate:
        practisePuzzles(finding.mate <= 1 ? QStringLiteral("mateIn1") : finding.mate == 2 ? QStringLiteral("mateIn2") : QStringLiteral("mateIn3"), -1);
        break;
    case Kind::MissesWin: {
        static const std::map<Motif, const char *> themes{
            {Motif::Fork, "fork"}, {Motif::Pin, "pin"}, {Motif::Skewer, "skewer"}, {Motif::HangingPiece, "hangingPiece"}};
        const auto theme = themes.find(finding.motif);
        practisePuzzles(theme == themes.end() ? QString() : QString::fromLatin1(theme->second), theme == themes.end() ? finding.phase : -1);
        break;
    }
    case Kind::AllowsMate:
    case Kind::AllowsWin:
        practisePuzzles(QStringLiteral("defensiveMove"), -1);
        break;
    case Kind::LeavesCourse:
        topicChoice_->setCurrentIndex(0);
        studyClicked();
        if (const CourseResult *courses = reviewedCourses(); courses && !courses->follow.leftLines.empty()) {
            const auto [course, lines] = courses->follow.leftLines.front();
            startLine(course, lines.front(), Study::Learn);
        }
        break;
    case Kind::LetsSlip:
    case Kind::WeakPhase:
        if (finding.kind == Kind::LetsSlip && finding.phase == 2) {
            // the Endgames topic
            topicChoice_->setCurrentIndex(3);
            studyClicked();
        } else {
            practisePuzzles(QString(), finding.phase);
        }
        break;
    default:
        break;
    }
}

void MainWindow::practisePuzzles(const QString &theme, int phase)
{
    static const char *phases[] = {"opening", "middlegame", "endgame"};
    fillPuzzleFilters();
    puzzleTheme_->tick(theme.isEmpty() ? QStringList() : QStringList{theme});
    puzzlePhase_->tick(phase < 0 ? QStringList() : QStringList{QString::fromLatin1(phases[phase])});
    QSettings().setValue("puzzleTheme", puzzleTheme_->ticked());
    QSettings().setValue("puzzlePhase", puzzlePhase_->ticked());
    {
        const QSignalBlocker blocker(newPuzzles_);
        newPuzzles_->setChecked(true);
    }
    keptPuzzle_.reset();
    if (puzzles_)
        nextPuzzle();
    else
        puzzlesClicked();
}

// What the review says about the move to the position after `ply` moves, or at the start about the position
MainWindow::Comment MainWindow::moveComment(int ply) const
{
    if (ply == 0) {
        Comment comment{.title = tr("The start position"), .phases = phaseRows()};
        if (!comment.phases.empty())
            comment.summary = gameSummary(summarySide());
        if (whiteWin(0))
            comment.evaluation = {scoreChip(evals_[0]->front().score, sideAt(0))};
        // Stockfish's best line from it, in a review
        if (reviewing_ && evals_[0] && !evals_[0]->empty())
            comment.best = lineText(positionAt(0), evals_[0]->front().moves, int(evals_[0]->front().moves.size()));
        // in a review until the phases are known
        comment.loading = !evals_[0] || (reviewing_ && comment.phases.empty() && !reviewFinished());
        return comment;
    }
    const int i = ply - 1;
    if (i >= int(labels_.size()) || !labels_[i]) {
        Comment comment{.title = markMove(moveName(i)), .move = true, .chart = i, .loading = !evals_[size_t(i)] || !evals_[size_t(ply)]};
        addCourseFacts(comment, i);
        return comment;
    }
    const Label label = *labels_[i];
    const Move played = positionAt(ply).lastMove();
    const EngineLine &best = evals_[i]->front();
    const auto threatAt = [&](int k) { return k >= 0 && k < int(threatEvals_.size()) && threatEvals_[k] ? &*threatEvals_[k] : nullptr; };
    // the trap of a tricky move: the opponent's practical chances after it against Stockfish's
    QString trap;
    if (const std::optional<double> win = label == Label::Tricky ? practicalWin(ply) : std::nullopt) {
        const Color opponent = sideAt(ply);
        Board board = positionAt(i);
        trap = tr("%1 sets a trap: %2 with best play, but %3 on average against %4 at %5.")
                   .arg(markMove(QString::fromStdString(board.san(played))), scoreText(evals_[ply]->front().score, opponent),
                        scoreText(scoreOfWinPercent(*win), opponent), opponent == White ? tr("White") : tr("Black"))
                   .arg(chanceRating(opponent));
    }
    Comment comment = judgedComment(moveName(i), positionAt(i), played, label, *evals_[i], *evals_[ply], threatAt(i), threatAt(i - 1), trap);
    comment.chart = i;
    // the clock after the move, and the time it took from the mover's clock after their move before
    if (i < int(clocks_.size()) && clocks_[i] >= 0) {
        const QString left = clockText(clocks_[i]);
        const std::optional<double> took = moveSeconds(i);
        comment.time = took ? tr("%1, %2 left").arg(durationText(*took), left) : tr("%1 left").arg(left);
    }
    addCourseFacts(comment, i);
    // how often players of the mover's rating play the move, and Stockfish's best one, by Maia-3
    if (maiaScores_ && i < int(maiaScores_->chances.size())) {
        const MoveChances &chances = maiaScores_->chances[size_t(i)];
        comment.rating = chanceRating(sideAt(i));
        const auto percent = [&](Move m) {
            const double chance = moveChance(chances, comment.rating, uciName(m));
            return chance < 0.01 ? tr("<1%") : tr("%1%").arg(std::lround(chance * 100));
        };
        comment.maia = tr("played %1").arg(percent(played));
        if (bestShown(label, best, played))
            comment.maia += tr(", best %1").arg(percent(best.moves.front()));
        if (gameRatings_[sideAt(i)] > 0) {
            comment.maiaTip = tr("How often players of this rating play these moves.");
            comment.practicalTip = tr("What players of this rating get from the position before the move on average.");
        } else if (ratings_[sideAt(i)]) {
            comment.maiaTip = tr("How often players of this side's estimated rating play these moves.");
            comment.practicalTip = tr("What players of this side's estimated rating get from the position before the move on average.");
        } else {
            comment.maiaTip = tr("How often players of this side's rating play these moves.");
            comment.practicalTip = tr("What players of this side's rating get from the position before the move on average.");
            for (QString *tip : {&comment.maiaTip, &comment.practicalTip})
                *tip += ' ' + tr("The player's rating is not known, so 1500 is assumed.");
        }
        comment.practicalTip += ' ' + tr("After the arrow: what players of the opponent's rating get from the position after the move.");
        if (const std::optional<double> win = practicalWin(i))
            comment.practical = scoreChip(scoreOfWinPercent(*win), sideAt(i));
        if (const std::optional<double> win = comment.practical ? practicalWin(ply) : std::nullopt)
            comment.practicalAfter = scoreChip(scoreOfWinPercent(*win), sideAt(ply));
    }
    return comment;
}

// What the review says about the branch's shown move, as about a move of the game, without its time and how likely
// it is
MainWindow::Comment MainWindow::branchComment() const
{
    const size_t k = size_t(branchShown_ - 1);
    const BranchMove &b = branch_[k];
    const Board before = branchPosition(int(k));
    const QString name = lineText(before, {b.move}, 1);
    if (!b.label)
        return {.title = markMove(name), .move = true, .loading = !b.eval || !(k == 0 ? evals_[size_t(branchPly_)] : branch_[k - 1].eval)};
    const Evaluation &evalBefore = k == 0 ? *evals_[size_t(branchPly_)] : *branch_[k - 1].eval;
    const std::optional<Evaluation> &opponentThreat = k > 0 ? branch_[k - 1].threat : branchPly_ > 0 ? threatEvals_[size_t(branchPly_ - 1)] : std::nullopt;
    return judgedComment(name, before, b.move, *b.label, evalBefore, *b.eval, b.threat ? &*b.threat : nullptr, opponentThreat ? &*opponentThreat : nullptr);
}

// The verdict, the evaluation before and after the move, why, the best line and the opponent's best reply
MainWindow::Comment MainWindow::judgedComment(const QString &name, const Board &before, Move move, Label label, const Evaluation &evalBefore,
                                              const Evaluation &evalAfter, const Evaluation *threat, const Evaluation *opponentThreat,
                                              const QString &trap, bool answerHidden) const
{
    using Kind = Reason::Kind;
    Board after = before;
    after.makeMove(move);
    const EngineLine &best = evalBefore.front(), &reply = evalAfter.front();
    // why: the trap of a tricky move unless the move allows or misses a mate, else the review's reason
    const Reason reason = moveReason(before, move, label, evalBefore, evalAfter, threat, opponentThreat, answerHidden);
    const bool mate = reason.kind == Kind::AllowsMate || reason.kind == Kind::MissesMate || reason.kind == Kind::ForcesMate;
    const bool trapShown = !mate && label == Label::Tricky && !trap.isEmpty();
    const QString why = trapShown ? trap : reasonText(reason, before.sideToMove());
    Comment comment{.label = label,
                    .title = verdict(label, name),
                    .move = true,
                    .evaluation = {scoreChip(best.score, before.sideToMove()), scoreChip(reply.score, after.sideToMove())},
                    .why = why};
    if (!trapShown)
        comment.arrows = reasonArrows(before, move, reason, evalAfter);
    comment.replyCited = !trapShown && citesReply(reason);
    const EngineLine &shown = shownBest(evalBefore, move, label);
    comment.nextBest = &shown != &best;
    if (!shown.moves.empty() && !answerHidden)
        comment.best = lineText(before, shown.moves, int(shown.moves.size()));
    setReplies(comment, after, evalAfter);
    return comment;
}

// the best reply from `after` and its score, of `replies`
void MainWindow::setReplies(Comment &comment, const Board &after, const Evaluation &replies)
{
    const bool found = !replies.empty() && !replies.front().moves.empty();
    comment.reply = found ? lineText(after, replies.front().moves, int(replies.front().moves.size())) : QString();
    comment.replyScore = found ? std::optional(scoreChip(replies.front().score, after.sideToMove())) : std::nullopt;
}

const Evaluation *MainWindow::liveReplies() const
{
    return reviewing_ && !analysisLines_.empty() && analysisNodes_ >= Stockfish::nodes ? &analysisLines_ : nullptr;
}

// the comment's box with that many rows in its first section, and the tabs if it has them; the moves by rating
// take the sections' place
void MainWindow::sizeComment(int rows, bool tabs, int startExtra)
{
    // the sections' height: a move's with two lines of why, or the start's with the evaluation, three phases and the
    // best line if that is more; why takes what a move's other sections leave
    const int frame = 2 * (sectionPad + sectionBorder);
    const int lines = fontMetrics().lineSpacing();
    // two lines of why as high as rich text makes them, where a move drawn as an image or a minus sign from a taller
    // font can be higher than the font's line; with or without piece icons
    QTextDocument probe;
    probe.setDocumentMargin(0);
    probe.setDefaultFont(why_->font());
    TextLook look = textLook(why_, palette().color(QPalette::Base));
    look.pieceIcons = true;
    const QString line = markMove(QStringLiteral("Nf3")) + QChar(0x2212);
    probe.setHtml(richText(line + '\n' + line, look));
    const int why = std::max(2 * lines, int(std::ceil(probe.size().height())));
    // a phase's row as high as its labels: the name in bold, the move as rich text with a piece drawn as an image
    QLabel cell;
    cell.setFont(phaseCells_[1][0]->font());
    cell.setText(tr("Middlegame"));
    phaseRowHeight_ = cell.sizeHint().height();
    TextLook cellLook = textLook(phaseCells_[1][1], palette().color(QPalette::Base));
    cellLook.pieceIcons = true;
    cell.setFont(phaseCells_[1][1]->font());
    cell.setTextFormat(Qt::RichText);
    cell.setText(movesText(QStringLiteral("10. Qxc6+"), cellLook));
    phaseRowHeight_ = std::max(phaseRowHeight_, cell.sizeHint().height());
    factsBox_->setFixedHeight(rows * commentRowHeight_ + (rows - 1) * rowGap + frame);
    bestBox_->setFixedHeight(2 * commentRowHeight_ + rowGap + frame);
    const int start = 2 * (commentRowHeight_ + frame) + 4 * phaseRowHeight_ + 3 * rowGap + frame + 2 * sectionGap + startExtra;
    sectionsHeight_ = std::max(factsBox_->height() + why + frame + bestBox_->height() + 2 * sectionGap, start);
    // in a review without Stockfish's lines, why also in their place
    const int best = !reviewing_ || viewLines_->isChecked() ? bestBox_->height() + sectionGap : 0;
    whyBox_->setFixedHeight(sectionsHeight_ - factsBox_->height() - best - sectionGap);
    byRatingPage_->setFixedHeight(sectionsHeight_);
    loadingBox_->setFixedHeight(sectionsHeight_);
    const QMargins margins = commentBox_->layout()->contentsMargins();
    commentBox_->setFixedHeight(2 * commentBorder + margins.top() + margins.bottom() + commentHeadHeight_ + sectionGap + sectionsHeight_ +
                                (tabs ? commentTabs_->sizeHint().height() : 0));
}

MainWindow::Chip MainWindow::scoreChip(Score score, Color side)
{
    const QString text = scoreText(score, side);
    const int value = side == White ? score.value : -score.value;
    // a side checkmated has a mate in 0 against it
    const int ahead = score.mate && score.value == 0 ? (side == White ? -1 : 1) : text == QStringLiteral("0.0") ? 0 : value > 0 ? 1 : -1;
    return {text, ahead};
}

// a chip: light where White is ahead, dark where Black is, grey for neither; `none` as plain text without one
void MainWindow::showChip(QLabel *label, const std::optional<Chip> &chip, const QString &none)
{
    label->setText(chip ? chip->text : none);
    const char *colours = !chip ? nullptr : chip->ahead > 0 ? "#f2f2f2; color: #1a1a1a" : chip->ahead < 0 ? "#262626; color: #f2f2f2" : "#a6a6a6; color: #1a1a1a";
    const QString sheet = colours ? QStringLiteral("QLabel { background-color: %1; border: 1px solid #8c8c8c; border-radius: 3px; padding: 0px 3px; }").arg(colours)
                                  : QString();
    if (label->styleSheet() != sheet)
        label->setStyleSheet(sheet);
}

QString MainWindow::dimText(const QString &text) const
{
    const QColor base = palette().color(QPalette::Base), ink = palette().color(QPalette::Text);
    return QStringLiteral("<i><span style=\"color: %1\">%2</span></i>").arg(readable(mix(base, ink, 0.5), base, ink).name(), text.toHtmlEscaped());
}

QString MainWindow::sectionSheet(const char *name) const
{
    const QColor base = palette().color(QPalette::Base);
    return QStringLiteral("#%1 { border: %2px solid %3; border-radius: 4px; background-color: %4; }")
        .arg(QLatin1String(name))
        .arg(sectionBorder)
        .arg(mix(base, palette().color(QPalette::Text), 0.2).name(), base.name());
}

// The comment in its box: the label's badge, and the box in the label's colour around a tint of it, its sections on
// the base colour; the rows that can never apply in this review or game left out, the others in their places
void MainWindow::showComment(const Comment &comment)
{
    // the heights first, as each show lays out the window at once
    const bool phases = !comment.phases.empty();
    const bool maiaRows = reviewing_ && maiaReviewInstalled_;
    const bool timeRow = replay_ || reviewing_ ? !clocks_.empty() : baseMs_ > 0;
    const bool courseRow = reviewedCourses() != nullptr;
    // the tabs in a review with Maia-3, the moves by rating for the game's moves where chosen
    const bool chart = maiaRows && comment.chart >= 0;
    {
        const QSignalBlocker blocker(commentTabs_);
        commentTabs_->setTabEnabled(1, chart);
        commentTabs_->setCurrentIndex(chart && byRatingChosen_ ? 1 : 0);
    }
    const bool byRating = commentTabs_->currentIndex() == 1;
    // "Loading…" in the sections' place until the review has got to the shown position
    const bool loading = comment.loading || (byRating && byRatingLoading(comment.chart));
    // at the start of a finished review of a game, the summary's two rows of tags under the phases, with room for them
    // at every move so that the box keeps its height
    const bool summary = phases && comment.summary.has_value();
    const bool summaryRoom = reviewing_ && accuracy_ && !puzzles_;
    const int tagHeight = fontMetrics().height() + 4;
    sizeComment(1 + (maiaRows ? 2 : 0) + (timeRow ? 1 : 0) + (courseRow ? 1 : 0), maiaRows, summaryRoom ? 2 * (tagHeight + rowGap) : 0);
    // at the start the evaluation's row, the best line's without its reply where there is one, and the phases between
    const bool linesShown = !reviewing_ || viewLines_->isChecked();
    const bool startBest = phases && !comment.best.isEmpty() && linesShown;
    if (phases) {
        factsBox_->setFixedHeight(commentRowHeight_ + 2 * (sectionPad + sectionBorder));
        bestBox_->setFixedHeight(commentRowHeight_ + 2 * (sectionPad + sectionBorder));
        phasesBox_->setFixedHeight(sectionsHeight_ - factsBox_->height() - sectionGap - (startBest ? bestBox_->height() + sectionGap : 0));
    }
    const std::pair<QWidget *, bool> parts[] = {{commentTabs_, maiaRows},
                                                {maiaRow_, maiaRows && !phases},
                                                {practicalRow_, maiaRows && !phases},
                                                {timeRow_, timeRow && !phases},
                                                {courseRow_, courseRow && !phases},
                                                {factsBox_, !byRating && !loading},
                                                {whyBox_, !phases && !byRating && !loading},
                                                {bestBox_, (!phases || startBest) && linesShown && !byRating && !loading},
                                                {replyRow_, !phases},
                                                {phasesBox_, phases && !loading},
                                                {byRatingPage_, byRating && !loading},
                                                {loadingBox_, loading}};
    // hidden first, so the window does not grow
    for (auto [part, shown] : parts)
        if (!shown)
            part->setVisible(false);
    for (auto [part, shown] : parts)
        if (shown)
            part->setVisible(true);

    const QColor base = palette().color(QPalette::Base);
    const QColor edge = comment.label ? labelColor(*comment.label) : mix(base, palette().color(QPalette::Text), 0.4);
    if (comment.label)
        commentBadge_->setPixmap(badgePixmap(*comment.label, badgeSize_, devicePixelRatioF()));
    commentBadge_->setVisible(comment.label.has_value());
    commentTitle_->setText(richText(comment.title, textLook(commentTitle_, mix(base, edge, 0.15))));
    // each row's caption where it has a value or is a move's, a dash for a move's without one
    const QString none = comment.move ? QStringLiteral("\u2013") : QString();
    const auto caption = [&](QLabel *label, const QString &text, bool value) { label->setText(comment.move || value ? text : QString()); };
    caption(evaluationLabel_, tr("Evaluation"), !comment.evaluation.empty());
    showChip(evaluationBefore_, comment.evaluation.empty() ? std::nullopt : std::optional(comment.evaluation.front()), none);
    showChip(evaluationAfter_, comment.evaluation.size() > 1 ? std::optional(comment.evaluation.back()) : std::nullopt, QString());
    evaluationArrow_->setVisible(comment.evaluation.size() > 1);
    evaluationAfter_->setVisible(comment.evaluation.size() > 1);
    // "…" for a game's move until Maia-3 and Stockfish have scored it
    const bool scoring = reviewing_ && comment.chart >= 0;
    const QString pending = QStringLiteral("\u2026");
    caption(maiaLabel_, comment.rating > 0 ? tr("Maia-3 at %1").arg(comment.rating) : tr("Maia-3"), !comment.maia.isEmpty());
    maiaText_->setText(!comment.maia.isEmpty() ? comment.maia : scoring && maiaScoring_ ? pending : none);
    caption(practicalLabel_, tr("In practice"), comment.practical.has_value());
    showChip(practical_, comment.practical, scoring && (maiaScoring_ || practicalScoring()) ? pending : none);
    showChip(practicalAfter_, comment.practicalAfter, QString());
    practicalArrow_->setVisible(comment.practicalAfter.has_value());
    practicalAfter_->setVisible(comment.practicalAfter.has_value());
    for (QLabel *label : {maiaLabel_, maiaText_})
        label->setToolTip(comment.maiaTip);
    for (QLabel *label : {practicalLabel_, practical_, practicalArrow_, practicalAfter_})
        label->setToolTip(comment.practicalTip);
    caption(timeLabel_, tr("Time"), !comment.time.isEmpty());
    timeText_->setText(comment.time.isEmpty() ? none : comment.time);
    caption(courseLabel_, tr("Course"), !comment.course.isEmpty());
    courseText_->setText(comment.course.isEmpty() ? none : comment.course);
    for (QLabel *label : {courseLabel_, courseText_})
        label->setToolTip(comment.courseTip);
    // why, or a dim line saying there is none
    why_->setText(comment.why.isEmpty() ? dimText(tr("No information available")) : richText(comment.why, textLook(why_, base)));
    loading_->setText(dimText(tr("Loading…")));
    whyIcon_->setVisible(!comment.why.isEmpty());
    if (!comment.why.isEmpty())
        whyIcon_->setPixmap(infoPixmap(whyIcon_->width(), devicePixelRatioF(), palette()));
    caption(bestLabel_, comment.nextBest ? tr("Next best") : tr("Best"), !comment.best.isEmpty());
    caption(replyLabel_, tr("Best reply"), !comment.reply.isEmpty());
    // in a review the reply's score
    showChip(replyScore_, reviewing_ ? comment.replyScore : std::nullopt, QString());
    replyScore_->setVisible(reviewing_ && comment.replyScore);
    for (auto [line, moves] : {std::pair{bestLine_, comment.best}, std::pair{replyLine_, comment.reply}}) {
        line->setLine(moves);
        line->setVisible(comment.move || !moves.isEmpty());
        line->setClickable(reviewing_);
    }
    // the phases' accuracies on the backgrounds of the game's, "-" for a side without moves in a phase
    for (size_t r = 0; r < 3; ++r) {
        const PhaseRow *row = r < comment.phases.size() ? &comment.phases[r] : nullptr;
        const auto &cells = phaseCells_[r + 1];
        cells[0]->setText(row ? row->name : QString());
        cells[1]->setText(row ? movesText(row->from, textLook(cells[1], base)) : QString());
        for (Color side : {White, Black}) {
            const std::optional<double> accuracy = row ? row->accuracy[side] : std::nullopt;
            cells[2 + side]->setText(!row ? QString() : accuracy ? QString::number(*accuracy, 'f', 1) : QStringLiteral("-"));
            if (const QString sheet = accuracySheet(accuracy, base); cells[2 + side]->styleSheet() != sheet)
                cells[2 + side]->setStyleSheet(sheet);
        }
    }
    // the column of the moves the phases start with where there is room for it
    auto *grid = static_cast<QGridLayout *>(phasesBox_->layout());
    int needed = grid->contentsMargins().left() + grid->contentsMargins().right() + 2 * sectionBorder + 3 * grid->horizontalSpacing();
    for (size_t c = 0; c < 4; ++c) {
        int column = 0;
        for (size_t r = 0; r < 4; ++r)
            column = std::max(column, phaseCells_[r][c]->sizeHint().width());
        needed += column;
    }
    // only the game's phases, hidden first, spaced out by up to a line where there is room and in the middle of their
    // section
    const size_t rows = comment.phases.size();
    for (bool show : {false, true})
        for (size_t r = 0; r < 4; ++r)
            for (size_t c = 0; c < 4; ++c)
                if (((r == 0 || r <= rows) && (c != 1 || needed <= phasesBox_->width())) == show)
                    phaseCells_[r][c]->setVisible(show);
    // the summary's tags after the captions, as many as fit, the most important first, then "+1" and so on for the
    // rest, named in the tooltip; a dash for none. Tags to work on open their practice but Time's.
    shownWork_ = summary ? comment.summary->work : std::vector<Finding>{};
    const std::vector<Finding> good = summary ? comment.summary->good : std::vector<Finding>{};
    int captionWidth = 0;
    for (QLabel *caption : summaryCaptions_)
        captionWidth = std::max(captionWidth, caption->sizeHint().width());
    const int tagRoom = phasesBox_->width() - grid->contentsMargins().left() - grid->contentsMargins().right() - 2 * sectionBorder - captionWidth - rowGap;
    const QColor ink = palette().color(QPalette::Text);
    const auto tagSheet = [&](const QString &type, Label tint, double fill) {
        return QStringLiteral("%1 { background-color: %2; color: %3; border: 1px solid %4; border-radius: %5px; padding: 0px 5px; }")
            .arg(type, mix(base, labelColor(tint), fill).name(), ink.name(), mix(base, labelColor(tint), 0.75).name())
            .arg(tagHeight / 2);
    };
    const QString goodSheet = tagSheet(QStringLiteral("QLabel"), Label::Best, 0.3);
    const QString workSheet = tagSheet(QStringLiteral("QPushButton"), Label::Mistake, 0.3) + tagSheet(QStringLiteral("QPushButton:hover"), Label::Mistake, 0.5);
    std::vector<std::pair<QWidget *, bool>> shown;
    for (size_t r = 0; r < 2; ++r) {
        const std::vector<Finding> &found = r == 0 ? good : shownWork_;
        summaryCaptions_[r]->setFixedWidth(captionWidth);
        std::vector<int> widths;
        for (size_t k = 0; k < found.size() && k < summaryLimit; ++k) {
            QWidget *tag = r == 0 ? static_cast<QWidget *>(goodTags_[k]) : workTags_[k];
            if (r == 0) {
                goodTags_[k]->setText(InsightsWindow::findingName(found[k]));
            } else {
                workTags_[k]->setText(InsightsWindow::findingName(found[k]));
                workTags_[k]->setEnabled(found[k].kind != Finding::Kind::TimeTrouble);
            }
            tag->setToolTip(findingTip(found[k]));
            if (const QString &sheet = r == 0 ? goodSheet : workSheet; tag->styleSheet() != sheet)
                tag->setStyleSheet(sheet);
            widths.push_back(tag->sizeHint().width());
        }
        // the most tags that fit with the "+" label for the others
        size_t fit = widths.size();
        const auto fits = [&](size_t n) {
            int used = 0;
            for (size_t k = 0; k < n; ++k)
                used += widths[k] + (k ? rowGap : 0);
            if (n < widths.size()) {
                summaryMore_[r]->setText(QStringLiteral("+%1").arg(widths.size() - n));
                used += (n ? rowGap : 0) + summaryMore_[r]->sizeHint().width();
            }
            return used <= tagRoom;
        };
        while (fit > 0 && !fits(fit))
            --fit;
        QStringList rest;
        for (size_t k = fit; k < widths.size(); ++k)
            rest << InsightsWindow::findingName(found[k]) + ": " + findingTip(found[k]);
        summaryMore_[r]->setToolTip(rest.join(QStringLiteral("\n\n")));
        for (size_t k = 0; k < summaryLimit; ++k)
            shown.emplace_back(r == 0 ? static_cast<QWidget *>(goodTags_[k]) : workTags_[k], summary && k < fit);
        shown.emplace_back(summaryMore_[r], summary && fit < widths.size());
        shown.emplace_back(summaryNone_[r], summary && found.empty());
        shown.emplace_back(summaryRows_[r], summary);
    }
    for (bool show : {false, true})
        for (auto [widget, on] : shown)
            if (on == show)
                widget->setVisible(show);
    const int lines = fontMetrics().lineSpacing();
    const int summaryRows = summary ? 2 : 0;
    const int room = phasesBox_->height() - 2 * (sectionPad + sectionBorder) - int(rows + 1) * phaseRowHeight_ - int(rows) * rowGap - summaryRows * (tagHeight + rowGap);
    grid->setVerticalSpacing(rowGap + std::clamp(room / std::max(int(rows) + summaryRows, 1), 0, lines));
    if (byRating && !loading)
        showByRating(comment.chart, base);

    const QString sheet = QStringLiteral("#commentBox { border: %1px solid %2; border-radius: 6px; background-color: %3; } "
                                         "#factsBox, #whyBox, #bestBox, #phasesBox, #ratingBox, #noteBox, #loadingBox { border: %4px solid %5; "
                                         "border-radius: 4px; background-color: %6; }")
                              .arg(commentBorder)
                              .arg(edge.name(), mix(base, edge, 0.15).name())
                              .arg(sectionBorder)
                              .arg(mix(base, edge, 0.5).name(), base.name());
    if (commentBox_->styleSheet() != sheet)
        commentBox_->setStyleSheet(sheet);
}

namespace {

// The note on what a position asks of players, `move` marking each move: the good moves, what they get and who finds
// one; who finds the best move where fewer do; then a likely mistake, or else a likely move that is not as good. The
// mistake comes first where it is the likeliest move. `kept` is how many of the sentences after the first to keep,
// the one on the best move left out first.
QString noteText(const PositionNote &note, const std::function<QString(const std::string &)> &move, int kept)
{
    using Finding = PositionNote::Finding;
    const bool one = note.good.size() == 1;
    const QString subject = one                      ? translated("Only %1").arg(move(note.good[0]))
                            : note.good.size() == 2 ? translated("%1 and %2").arg(move(note.good[0]), move(note.good[1]))
                                                     : translated("%1, %2 and %3").arg(move(note.good[0]), move(note.good[1]), move(note.good[2]));
    static const char *const outcomes[][2] = {
        {QT_TRANSLATE_NOOP("MainWindow", "gives a decisive advantage"), QT_TRANSLATE_NOOP("MainWindow", "give a decisive advantage")},
        {QT_TRANSLATE_NOOP("MainWindow", "gives a winning advantage"), QT_TRANSLATE_NOOP("MainWindow", "give a winning advantage")},
        {QT_TRANSLATE_NOOP("MainWindow", "gives an advantage"), QT_TRANSLATE_NOOP("MainWindow", "give an advantage")},
        {QT_TRANSLATE_NOOP("MainWindow", "holds equality"), QT_TRANSLATE_NOOP("MainWindow", "hold equality")},
        {QT_TRANSLATE_NOOP("MainWindow", "defends the position"), QT_TRANSLATE_NOOP("MainWindow", "defend the position")},
        {QT_TRANSLATE_NOOP("MainWindow", "offers the most resistance"), QT_TRANSLATE_NOOP("MainWindow", "offer the most resistance")}};
    QString finders;
    switch (note.found.who) {
    case Finding::All:
        finders = one ? translated("players of all ratings find it") : translated("players of all ratings find one of them");
        break;
    case Finding::From:
        finders = (one ? translated("players rated %1 and above find it") : translated("players rated %1 and above find one of them")).arg(note.found.from);
        break;
    case Finding::Some:
        finders = one ? translated("some players find it") : translated("some players find one of them");
        break;
    case Finding::None:
        finders = one ? translated("few players find it") : translated("few players find one of them");
        break;
    }
    const QString main = translated("%1 %2, and %3.").arg(subject, translated(outcomes[int(note.outcome)][one ? 0 : 1]), finders);
    QString best, tail;
    if (note.best) {
        const QString name = move(note.good[0]);
        best = note.best->who == Finding::From ? translated("Only players rated %1 and above find the best move, %2.").arg(note.best->from).arg(name)
               : note.best->who == Finding::Some ? translated("Only some players find the best move, %1.").arg(name)
                                                  : translated("Few players find the best move, %1.").arg(name);
    }
    if (!note.mistake.empty())
        tail = note.manyMistakes ? translated("Many likely moves here are mistakes, such as %1.").arg(move(note.mistake))
                                 : translated("A likely mistake here is %1.").arg(move(note.mistake));
    else if (!note.alternative.empty())
        tail = translated("Players also often choose %1, which is not as good.").arg(move(note.alternative));
    // the sentences after the first, the one on the best move left out first
    if (!best.isEmpty() && kept < 1 + !tail.isEmpty())
        best.clear();
    if (!tail.isEmpty() && kept < 1)
        tail.clear();
    QStringList sentences;
    for (const QString &sentence : note.mistakeFirst ? QStringList{tail, main, best} : QStringList{main, best, tail})
        if (!sentence.isEmpty())
            sentences << sentence;
    return sentences.join(' ');
}

} // namespace

// the moves by rating before move i wait for Maia-3 to score the game, or for Stockfish to score them
bool MainWindow::byRatingLoading(int i) const
{
    if (!maiaScores_ || i >= int(maiaScores_->chances.size()))
        return maiaScoring_;
    if (!evals_[size_t(i)] || !evals_[size_t(i + 1)])
        return true;
    return !evals_[size_t(i + 1)]->empty() && (!practicalEvals_[size_t(i)] || !chartEvals_[size_t(i)]);
}

// The moves by rating in the position before move i, once they no longer wait, on a page of the given background: how
// often players of each rating play the likely moves by Maia-3, each in the colour of the label it would get, and the
// note on them; or why there are none
void MainWindow::showByRating(int i, const QColor &background)
{
    std::vector<RatingGraph::Line> lines;
    QString note, full;
    bool none = false;
    if (!maiaScores_ || i >= int(maiaScores_->chances.size())) {
        note = (tr("Maia-3 could not score the game.") + ' ' + maiaReviewError_).trimmed();
    } else if (evals_[size_t(i + 1)]->empty()) {
        none = true;
    } else {
        Board before = positionAt(i);
        const Move played = positionAt(i + 1).lastMove();
        // Maia-3's chances of the legal moves, and what Stockfish makes of them
        std::map<std::string, Move> legal;
        for (Move m : before.legalMoves())
            legal.emplace(uciName(m), m);
        MoveChances chances;
        for (size_t k = 0; k < chances.size(); ++k)
            for (const auto &entry : maiaScores_->chances[size_t(i)][k])
                if (legal.count(entry.first))
                    chances[k].push_back(entry);
        const std::vector<ScoredMove> scored =
            scoredMoves(*evals_[size_t(i)], {&*practicalEvals_[size_t(i)], &*chartEvals_[size_t(i)]}, played, evals_[size_t(i + 1)]->front().score);
        // a move's label: the move played's own, another's by what it loses; none for a move Stockfish has not scored
        const auto label = [&](const std::string &uci) -> std::optional<Label> {
            if (uci == uciName(played))
                return labels_[size_t(i)];
            for (const ScoredMove &m : scored)
                if (m.move == uci)
                    return classify(m.lost, &m == &scored.front());
            return std::nullopt;
        };
        const QColor text = palette().color(QPalette::Text);
        const auto name = [&](const std::string &uci) { return QString::fromStdString(before.san(legal.at(uci))); };
        for (const std::string &uci : chartMoves(chances, scored, uciName(played))) {
            RatingGraph::Line line{name(uci), {}, text, uci == uciName(played)};
            for (size_t k = 0; k < chances.size(); ++k)
                line.chances[k] = moveChance(chances, ratingGrid[k], uci);
            if (const std::optional<Label> l = label(uci))
                line.color = readable(labelColor(*l), background, text);
            lines.push_back(line);
        }
        // the note with as many sentences as fit under the chart, all of them in its tooltip
        if (const std::optional<PositionNote> positionNote = chess::positionNote(chances, scored)) {
            const auto marked = [&](const std::string &uci) { return markMove(name(uci), label(uci)); };
            ratingGraph_->setLines(lines);
            const int frames = 4 * (sectionPad + sectionBorder) + sectionGap;
            // the page's size as set, as the layout may not have given it yet
            const int room = byRatingPage_->minimumHeight() - frames - ratingGraph_->minimumSizeHint().height();
            const QMargins margins = commentBox_->layout()->contentsMargins();
            const int width = commentBox_->width() - 2 * commentBorder - margins.left() - margins.right() - 2 * (sectionSide + sectionBorder);
            full = noteText(*positionNote, marked, 2);
            for (int kept = 2; kept >= 0; --kept) {
                note = noteText(*positionNote, marked, kept);
                note_->setText(richText(note, textLook(note_, background)));
                if (note_->heightForWidth(width) <= room)
                    break;
            }
        }
    }
    const int rating = chanceRating(sideAt(i));
    ratingGraph_->setMarker(lines.empty() ? 0 : rating, tr("Maia-3 at %1").arg(rating));
    ratingGraph_->setLines(std::move(lines));
    note_->setText(none ? dimText(tr("No information available")) : richText(note, textLook(note_, background)));
    const QPalette tips = QToolTip::palette();
    note_->setToolTip(note == full ? QString()
                                   : richText(full, {note_->font(), tips.color(QPalette::ToolTipText), tips.color(QPalette::ToolTipBase), devicePixelRatioF(),
                                                     pieceIcons_->isChecked()}));
}

// The time move i took: the mover's clock after their move before, with the increment, less their clock after this
// one. None for each side's first move, as the clocks start after it, or where a clock time is missing.
std::optional<double> MainWindow::moveSeconds(int i) const
{
    if (i < 2 || i >= int(clocks_.size()) || clocks_[size_t(i)] < 0 || clocks_[size_t(i - 2)] < 0)
        return std::nullopt;
    return std::max(0.0, clocks_[size_t(i - 2)] - clocks_[size_t(i)] + increment_);
}

// the rating at which to give a side's chances of playing moves: the player's in the game, else the estimate, else
// 1500
int MainWindow::chanceRating(Color side) const
{
    return gameRatings_[side] > 0 ? gameRatings_[side] : ratings_[side] ? *ratings_[side] : 1500;
}

// Each side's estimated rating, or why there is none; how far off it typically is
void MainWindow::showRating()
{
    const auto sideText = [this](Color side) { return ratings_[side] ? QString::number(*ratings_[side]) : tr("too few moves"); };
    QString tip = tr("The lichess rating whose players play most like this side.");
    const bool tooFew = std::max(sideMoves_[White], sideMoves_[Black]) < ratingMinMoves;
    const auto show = [this](const QString &value) {
        rating_->setText(QStringLiteral("<b>%1</b> %2").arg(tr("Estimated rating:").toHtmlEscaped(), value.toHtmlEscaped()));
    };
    if (tooFew) {
        show(tr("too few moves"));
    } else if (maiaScoring_) {
        show(QStringLiteral("…"));
    } else if (!maiaReviewError_.isEmpty()) {
        show(tr("unavailable"));
        tip = maiaReviewError_;
    } else {
        show(tr("White %1, Black %2").arg(sideText(White), sideText(Black)));
        int moves = std::max(sideMoves_[White], sideMoves_[Black]);
        for (Color side : {White, Black})
            if (ratings_[side])
                moves = std::min(moves, sideMoves_[side]);
        tip += ' ' + tr("Typically off by about %1.").arg(ratingError(moves));
    }
    if (tooFew || maiaReviewError_.isEmpty())
        tip += ' ' + tr("An estimate is made only for a side with at least %1 moves.").arg(ratingMinMoves);
    rating_->setToolTip(tip);
}

// The game's widgets, the review's, the puzzles', the Study mode's or the analysis board's or the position editor's;
// the others hidden before these are shown, as each show lays out the window at once, which grows to fit both. In the
// Study mode the openings' boxes or the topic's, and for a topic other than the openings no moves.
void MainWindow::refreshPanel()
{
    // shows Play on instead of Resign once the game is over
    std::vector<QWidget *> play = {gameBox_, newGameBox_, takeBack_, gameOver() ? playOn_ : resign_, review_};
    if (drawsOn())
        play.push_back(offerDraw_);
    if (helping() && liveFeedback_->isChecked())
        play.push_back(commentBox_);
    std::vector<QWidget *> analysis = {analysisBox_};
    if (replay_)
        analysis.push_back(analysisReview_);
    const std::vector<QWidget *> sets[] = {play,
                                           {gameBox_, reviewBox_, commentBox_, nextKey_, retry_, playOn_, review_, reviewEdit_},
                                           {puzzleBox_},
                                           analysis,
                                           {editorBox_},
                                           {studyBox_}};
    std::vector<QWidget *> visible = sets[reviewing_ ? 1 : puzzles_ ? 2 : studying() ? 5 : editing_ ? 4 : analysis_ || replay_ ? 3 : 0];
    std::vector<QWidget *> managed = {gameBox_, newGameBox_, takeBack_, resign_, offerDraw_, playOn_, review_, reviewEdit_, reviewBox_,
                                      commentBox_, nextKey_, retry_, puzzleBox_, studyBox_, analysisBox_, analysisReview_, editorBox_,
                                      lineBox_, moves_, back_, forward_, flip_, opening_};
    if (openings_)
        visible.push_back(lineBox_);
    if (!topic_)
        visible.insert(visible.end(), {moves_, back_, forward_, flip_, opening_});
    for (StudyTopic *topic : topics_)
        for (QWidget *widget : {static_cast<QWidget *>(topic->exerciseBox()), topic->sheet()})
            if (widget) {
                managed.push_back(widget);
                if (topic == topic_)
                    visible.push_back(widget);
            }
    choosers_->setCurrentWidget(topic_ ? topic_->chooser() : openingsChooser_);
    chooseBox_->setTitle(topic_ ? topic_->chooseTitle() : tr("Choose a line"));
    for (QWidget *widget : managed)
        if (std::find(visible.begin(), visible.end(), widget) == visible.end())
            widget->setVisible(false);
    for (QWidget *widget : visible)
        widget->setVisible(true);
}

// the review's graph, summary, comment, evaluation bar, best move arrow, label badge and buttons
void MainWindow::refreshReview(const Board &shown)
{
    refreshPanel();
    view_->setEvaluationBar((viewBar_->isChecked() && (reviewing_ || (analysisShown() && stockfishInstalled_))) || (helping() && liveBar_->isChecked()));
    view_->setHint(-1, -1);
    view_->setThreat(-1, -1);
    view_->setBadge(-1);
    if (!reviewing_) {
        showNoteArrows({});
        graphTabs_->setVisible(false);
        if (helping())
            showLive(shown);
        return;
    }

    // White's chances as shown
    const auto shownWin = [this](int i) { return i < int(evals_.size()) ? barWin(evals_[size_t(i)], sideAt(i)) : std::nullopt; };
    const int ply = retryPly_ >= 0 ? retryPly_ : shownPly();
    std::vector<std::optional<double>> wins, practical;
    std::vector<std::pair<int, QColor>> dots;
    for (int i = 0; i < int(evals_.size()); ++i) {
        wins.push_back(shownWin(i));
        const std::optional<double> win = practicalWin(i);
        practical.push_back(win ? std::optional(sideAt(i) == White ? *win : 100 - *win) : std::nullopt);
        if (i > 0 && labels_[i - 1] && *labels_[i - 1] >= Label::Inaccuracy)
            dots.emplace_back(i, labelColor(*labels_[i - 1]));
    }
    // the practical chances of each position and the next, so that each side's turn counts once: alone they swing
    // between White's mistakes and Black's
    for (size_t i = 0; i < practical.size(); ++i)
        practical[i] = i + 1 < practical.size() && practical[i] && practical[i + 1] ? std::optional((*practical[i] + *practical[i + 1]) / 2) : std::nullopt;
    graph_->setChances(wins);
    graph_->setPractical(practical);
    graph_->setDots(dots);
    graph_->setCurrent(ply);

    // each move's time in its label's colour, with the longest in the tooltip; the tab only where there are times
    std::vector<TimeGraph::Bar> bars;
    int longest = -1;
    for (int i = 0; i + 1 < int(evals_.size()); ++i) {
        const std::optional<double> seconds = moveSeconds(i);
        bars.push_back({seconds, sideAt(i) == White, i < int(labels_.size()) && labels_[i] ? labelColor(*labels_[i]) : palette().color(QPalette::Mid)});
        if (seconds && (longest < 0 || *seconds > *bars[size_t(longest)].seconds))
            longest = i;
    }
    timeGraph_->setBars(bars);
    timeGraph_->setCurrent(ply);
    timeGraph_->setToolTip(longest >= 0 ? tr("White's moves up, Black's down. Longest: %1, %2.")
                                              .arg(moveName(longest), durationText(*bars[size_t(longest)].seconds))
                                        : QString());
    if (longest < 0)
        graphTabs_->setCurrentIndex(0);
    graphTabs_->setVisible(longest >= 0);
    if (branchShown_ > 0) {
        const std::optional<Evaluation> &eval = branch_[size_t(branchShown_ - 1)].eval;
        view_->setEvaluation(barWin(eval, shown.sideToMove()), eval && !eval->empty() ? barText(eval->front().score, shown.sideToMove()) : QString());
    } else {
        view_->setEvaluation(shownWin(ply), whiteWin(ply) ? barText(evals_[ply]->front().score, sideAt(ply)) : QString());
    }

    int counts[2][labelCount] = {};
    for (int i = 0; i < int(labels_.size()); ++i)
        if (labels_[i])
            ++counts[sideAt(i)][int(*labels_[i])];
    for (Color side : {White, Black}) {
        accuracyCells_[side]->setText(accuracy_ ? QString::number((*accuracy_)[side], 'f', 1) : reviewFinished() ? QStringLiteral("-") : QStringLiteral("\u2026"));
        const QString sheet = accuracySheet(accuracy_ ? std::optional((*accuracy_)[side]) : std::nullopt, palette().color(QPalette::Window));
        if (accuracyCells_[side]->styleSheet() != sheet)
            accuracyCells_[side]->setStyleSheet(sheet);
        // by phase, where the side has moves
        QStringList phases;
        for (size_t k = 0; k < phaseAccuracy_.size(); ++k)
            if (phaseAccuracy_[k][side])
                phases << tr("%1: %2").arg(translated(phaseNames[k]), QString::number(*phaseAccuracy_[k][side], 'f', 1));
        accuracyCells_[side]->setToolTip(phases.join('\n'));
        for (int k = 0; k < labelCount; ++k)
            countCells_[side][k]->setText(QString::number(counts[side][k]));
    }

    // a move tried again: the badge once Stockfish has judged it; the live reply where the note does not name the
    // review's
    std::vector<ReasonArrow> arrows;
    replyLive_ = false;
    const auto liveReply = [&](Comment &comment) {
        const Evaluation *live = liveReplies();
        replyLive_ = live && comment.move && !comment.replyCited;
        if (replyLive_)
            setReplies(comment, shown, *live);
    };
    if (retryPly_ >= 0) {
        const QString move = lineText(positionAt(retryPly_), {retryMove_}, 1);
        if (retryMove_.isNull()) {
            showComment({.title = tr("Find a better move than %1").arg(markMove(moveName(retryPly_)))});
        } else if (!retryLabel_) {
            showComment({.title = tr("Stockfish is looking at %1…").arg(markMove(move)), .loading = true});
        } else {
            view_->setBadge(retryMove_.to, *retryLabel_);
            const Label label = *retryLabel_;
            const std::optional<Evaluation> &opponentThreat = retryPly_ > 0 ? threatEvals_[size_t(retryPly_ - 1)] : std::nullopt;
            Comment comment = judgedComment(move, positionAt(retryPly_), retryMove_, label, *evals_[retryPly_], *retryEval_, nullptr,
                                            opponentThreat ? &*opponentThreat : nullptr, {}, label >= Label::Inaccuracy);
            if (label == Label::Best)
                comment.title += QStringLiteral("!");
            liveReply(comment);
            arrows = comment.arrows;
            showComment(comment);
        }
        retry_->setText(tr("Try again"));
        retry_->setEnabled(retryLabel_ && *retryLabel_ >= Label::Inaccuracy);
    } else if (branchShown_ > 0) {
        // a move of the branch as one of the game; Retry is for the game's moves
        const BranchMove &b = branch_[size_t(branchShown_ - 1)];
        if (b.label) {
            view_->setBadge(b.move.to, *b.label);
            const EngineLine &best = (branchShown_ == 1 ? *evals_[size_t(branchPly_)] : *branch_[size_t(branchShown_ - 2)].eval).front();
            if (viewBest_->isChecked() && bestShown(*b.label, best, b.move))
                view_->setHint(best.moves[0].from, best.moves[0].to);
        }
        Comment comment = branchComment();
        liveReply(comment);
        arrows = comment.arrows;
        showComment(comment);
        retry_->setText(tr("Retry"));
        retry_->setEnabled(false);
    } else {
        // the shown move's badge, and the best move as an arrow if it was not played
        if (ply > 0 && labels_[ply - 1]) {
            const Label label = *labels_[ply - 1];
            view_->setBadge(shown.lastMove().to, label);
            const EngineLine &best = evals_[ply - 1]->front();
            if (viewBest_->isChecked() && bestShown(label, best, shown.lastMove()))
                view_->setHint(best.moves[0].from, best.moves[0].to);
        }
        Comment comment = moveComment(ply);
        liveReply(comment);
        arrows = comment.arrows;
        showComment(comment);
        retry_->setText(tr("Retry"));
        retry_->setEnabled(ply > 0 && labels_[ply - 1] && *labels_[ply - 1] >= Label::Inaccuracy);
    }
    showNoteArrows(viewNoteArrows_->isChecked() ? arrows : std::vector<ReasonArrow>{});
    nextKey_->setEnabled(std::any_of(labels_.begin() + std::min<size_t>(shownPly(), labels_.size()), labels_.end(),
                                     [](const auto &l) { return l && *l >= Label::Inaccuracy; }));
}

// the next move from the shown position on that is an inaccuracy, mistake, miss or blunder
void MainWindow::nextKeyMove()
{
    for (int i = shownPly(); i < int(labels_.size()); ++i)
        if (labels_[i] && *labels_[i] >= Label::Inaccuracy) {
            showPly(i + 1);
            return;
        }
}

// Tries again the shown move, a bad one, in the position before it; while trying, "Try again" takes back the
// move tried.
void MainWindow::retryClicked()
{
    if (retryPly_ < 0) {
        const int ply = shownPly();
        if (ply < 1 || ply > int(labels_.size()) || !labels_[ply - 1] || *labels_[ply - 1] < Label::Inaccuracy)
            return;
        retryPly_ = ply - 1;
        view_->clearMarks();
    }
    retryMove_ = {};
    retryLabel_.reset();
    retryEval_.reset();
    --retryId_;
    refresh();
}

// A move tried again: Stockfish's lines for the position say what it is worth, or else Stockfish looks at the
// position after it.
void MainWindow::tryMove(Move m)
{
    retryMove_ = m;
    retryLabel_.reset();
    retryEval_.reset();
    Board board = positionAt(retryPly_);
    board.makeMove(m);
    for (Sound s : soundsAfterMove(board, true))
        sounds_->play(s);
    const Evaluation &before = *evals_[retryPly_];
    for (const EngineLine &line : before)
        if (!line.moves.empty() && line.moves[0] == m) {
            retryLabel_ = classify(std::max(0.0, winPercent(before.front().score) - winPercent(line.score)) / 100, &line == &before.front());
            retryEval_ = lineAfter(line);
            break;
        }
    if (!retryLabel_) {
        const Result result = board.result();
        if (result == Result::Checkmate) {
            retryLabel_ = Label::Best;
            retryEval_ = Evaluation{EngineLine{Score{true, 0}, {}}};
        } else if (result == Result::Stalemate) {
            retryLabel_ = classify(chancesLost(before.front().score, Score{}), false);
            retryEval_ = Evaluation{EngineLine{}};
        } else {
            std::string fen;
            QStringList uci;
            for (Move move : movesFromStart(board, fen))
                uci << QString::fromStdString(uciName(move));
            stockfish_->evaluate(--retryId_, QString::fromStdString(fen), uci, true);
        }
    }
    refresh();
}

std::vector<Move> MainWindow::branchMoves() const
{
    std::vector<Move> moves;
    for (const BranchMove &b : branch_)
        moves.push_back(b.move);
    return moves;
}

QRect MainWindow::branchMoveRect(int index) const
{
    const int row = branchRow();
    const QTableWidgetItem *item = row >= 0 ? moves_->item(row, 0) : nullptr;
    if (!item)
        return {};
    const std::vector<QRectF> places = branchPlaces(item->data(branchRole).toStringList(), item->data(branchLabelsRole).toList(), moves_->font(),
                                                    pieceIcons_->isChecked(), QRectF(moves_->visualItemRect(item)));
    return index >= 0 && index < int(places.size()) ? places[size_t(index)].toAlignedRect() : QRect();
}

std::pair<int, int> MainWindow::moveCell(int index) const
{
    const int half = index + (firstSide_ == Black ? 1 : 0);
    const int row = half / 2, branch = branchRow();
    return {branch >= 0 && row >= branch ? row + 1 : row, half % 2};
}

void MainWindow::scrollToShown()
{
    if (branchShown_ > 0) {
        const QRect move = branchMoveRect(branchShown_ - 1);
        QScrollBar *bar = moves_->verticalScrollBar();
        if (move.bottom() >= moves_->viewport()->height())
            bar->setValue(bar->value() + move.bottom() - moves_->viewport()->height() + 1);
        if (move.top() < 0)
            bar->setValue(bar->value() + move.top());
    } else if (viewPly_ > 0) {
        if (QTableWidgetItem *item = moves_->item(moveCell(viewPly_ - 1).first, moveCell(viewPly_ - 1).second))
            moves_->scrollToItem(item);
    } else if (viewPly_ < 0) {
        moves_->scrollToBottom();
    }
}

int MainWindow::branchRow() const
{
    if (branchPly_ < 0)
        return -1;
    return branchPly_ == 0 ? 0 : (branchPly_ - 1 + (firstSide_ == Black ? 1 : 0)) / 2 + 1;
}

// the branch's row as high as its moves need in its cell, which the grid makes narrower than the columns, at least as
// high as the others
void MainWindow::fitBranchRow()
{
    const int row = branchRow();
    const QTableWidgetItem *item = row >= 0 ? moves_->item(row, 0) : nullptr;
    if (!item)
        return;
    const std::vector<QRectF> places = branchPlaces(item->data(branchRole).toStringList(), item->data(branchLabelsRole).toList(), moves_->font(),
                                                    pieceIcons_->isChecked(), QRectF(0, 0, moves_->visualItemRect(item).width(), 0));
    const int height = std::max(moves_->verticalHeader()->defaultSectionSize(), int(std::ceil(places.back().bottom())) + 4);
    if (moves_->rowHeight(row) != height)
        moves_->setRowHeight(row, height);
}

Board MainWindow::branchPosition(int count) const
{
    Board board = positionAt(branchPly_);
    for (int k = 0; k < count; ++k)
        board.makeMove(branch_[size_t(k)].move);
    return board;
}

void MainWindow::branchMove(Move m)
{
    stepBranch(m);
    updateBranch();
    Board shown = shownBoard();
    for (Sound s : soundsAfterMove(shown, shown.sideToMove() != (view_->flipped() ? Black : White)))
        sounds_->play(s);
    refresh();
}

void MainWindow::stepBranch(Move m)
{
    const int ply = shownPly();
    if (branchShown_ == 0 && ply < board_.plies() && positionAt(ply + 1).lastMove() == m) {
        viewPly_ = ply + 1 == board_.plies() ? -1 : ply + 1;
        return;
    }
    if (branchShown_ > 0 || ply == branchPly_) {
        if (branchShown_ < int(branch_.size()) && branch_[size_t(branchShown_)].move == m) {
            ++branchShown_;
            return;
        }
        branch_.resize(size_t(branchShown_));
    } else {
        branchPly_ = ply;
        branch_.clear();
    }
    branch_.push_back({m});
    branchShown_ = int(branch_.size());
    askBranch(branch_.size() - 1);
}

std::optional<std::pair<Board, std::vector<Move>>> MainWindow::shownLine(bool reply) const
{
    const int ply = shownPly();
    const int k = branchShown_ - 1; // the branch's move shown, -1 for the game's
    if (!reply && k < 0 && ply == 0)
        return std::nullopt;
    const std::optional<Evaluation> &line = reply ? (k >= 0 ? branch_[size_t(k)].eval : evals_[size_t(ply)])
                                                  : (k > 0 ? branch_[size_t(k - 1)].eval : k == 0 ? evals_[size_t(ply)] : evals_[size_t(ply - 1)]);
    if (!line || line->empty() || line->front().moves.empty())
        return std::nullopt;
    if (reply) {
        const Evaluation *live = replyLive_ ? liveReplies() : nullptr;
        const Evaluation &replies = live ? *live : *line;
        return replies.front().moves.empty() ? std::nullopt : std::optional(std::pair{shownBoard(), replies.front().moves});
    }
    const Move played = k >= 0 ? branch_[size_t(k)].move : positionAt(ply).lastMove();
    const std::optional<Label> label = k >= 0 ? branch_[size_t(k)].label : ply - 1 < int(labels_.size()) ? labels_[size_t(ply - 1)] : std::nullopt;
    return std::pair{k >= 0 ? branchPosition(k) : positionAt(ply - 1), shownBest(*line, played, label).moves};
}

// the line's moves up to the one clicked, as a branch
void MainWindow::lineClicked(bool reply, int index)
{
    const auto line = shownLine(reply);
    if (retryPly_ >= 0 || !line)
        return;
    if (!reply && branchShown_ > 0)
        --branchShown_;
    else if (!reply)
        viewPly_ = shownPly() - 1;
    for (int n = 0; n <= index && n < int(line->second.size()); ++n)
        stepBranch(line->second[size_t(n)]);
    preview_.reset();
    updateBranch();
    showSound(shownBoard(), false);
    refresh();
}

void MainWindow::lineHovered(bool reply, int index)
{
    if (index >= 0)
        preview_ = Preview{reply, index, (reply ? replyLine_ : bestLine_)->moves()};
    else if (preview_ && preview_->reply == reply)
        preview_.reset();
    else
        return;
    refresh();
}

// the positions before and after the move under the mouse, while the comment shows the line it was in
std::optional<std::pair<Board, Board>> MainWindow::previewBoards() const
{
    if (!preview_ || retryPly_ >= 0 || !(reviewing_ || (helping() && liveFeedback_->isChecked())))
        return std::nullopt;
    const auto line = shownLine(preview_->reply);
    if (!line || lineText(line->first, line->second, int(line->second.size())) != preview_->line)
        return std::nullopt;
    const int last = std::min(preview_->index, int(line->second.size()) - 1);
    if (last < 0)
        return std::nullopt;
    Board before = line->first;
    for (int n = 0; n < last; ++n)
        before.makeMove(line->second[size_t(n)]);
    Board after = before;
    after.makeMove(line->second[size_t(last)]);
    return std::pair{before, after};
}

// Shows the branch after its first `shown` moves, 0 for the game's position it starts from.
void MainWindow::showBranch(int shown)
{
    shown = std::clamp(shown, 0, int(branch_.size()));
    const bool back = shownPly() == branchPly_ && shown == branchShown_ - 1;
    const bool moved = shownPly() != branchPly_ || shown != branchShown_;
    viewPly_ = branchPly_ == board_.plies() ? -1 : branchPly_;
    branchShown_ = shown;
    retryPly_ = -1;
    retryMove_ = {};
    retryLabel_.reset();
    retryEval_.reset();
    if (moved)
        showSound(shownBoard(), back);
    refresh();
}

// Asks Stockfish for the position after the branch's move `index`, before the review's other positions; where the
// game would have ended there is nothing to ask.
void MainWindow::askBranch(size_t index)
{
    Board board = branchPosition(int(index) + 1);
    BranchMove &b = branch_[index];
    const Result result = board.result();
    if (result == Result::Checkmate) {
        b.eval = Evaluation{EngineLine{Score{true, 0}, {}}};
    } else if (result == Result::Stalemate) {
        b.eval = Evaluation{EngineLine{}};
    } else {
        std::string fen;
        QStringList uci;
        for (Move m : movesFromStart(board, fen))
            uci << QString::fromStdString(uciName(m));
        b.evalId = branchIds + branchRequests_++;
        stockfish_->evaluate(b.evalId, QString::fromStdString(fen), uci, true);
    }
}

// The branch's labels, from the game's moves before it and its own as one game, and what its good moves threaten
// asked for as for the game's
void MainWindow::updateBranch()
{
    if (branchPly_ < 0)
        return;
    std::string fen;
    Board board = positionAt(branchPly_);
    std::vector<Move> moves = movesFromStart(board, fen);
    Board start;
    start.setFen(fen);
    std::vector<std::optional<Evaluation>> evals(evals_.begin(), evals_.begin() + branchPly_ + 1);
    for (const BranchMove &b : branch_) {
        moves.push_back(b.move);
        evals.push_back(b.eval);
    }
    std::vector<MoveChances> chances;
    if (maiaScores_)
        chances.assign(maiaScores_->chances.begin(), maiaScores_->chances.begin() + std::min<ptrdiff_t>(ptrdiff_t(maiaScores_->chances.size()), branchPly_ + 1));
    const std::vector<std::optional<Label>> labels = labelMoves(evals, start, moves, openingBook().bookMoves(start, moves), chances,
                                                                {chanceRating(White), chanceRating(Black)});
    for (size_t k = 0; k < branch_.size(); ++k) {
        BranchMove &b = branch_[k];
        b.label = labels[size_t(branchPly_) + k];
        if (b.label && !b.threatAsked) {
            b.threatAsked = true;
            const std::optional<Board> flipped = threatPosition(board, b.move);
            if (flipped) {
                b.threatId = branchIds + branchRequests_++;
                stockfish_->evaluateLine(b.threatId, QString::fromStdString(flipped->fen()), {});
            } else {
                b.threat = Evaluation{};
            }
        }
        board.makeMove(b.move);
    }
}
