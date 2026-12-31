#include "boardview.h"

#include <QApplication>
#include <QDir>
#include <QEasingCurve>
#include <QFile>
#include <QFileInfo>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

#include "badges.h"
#include "clock.h"
#include "imports.h"
#include "pieces.h"

using namespace chess;

namespace {

// the squares of every board, and the image scaled to the board's size last drawn
struct Squares {
    QString image;
    QImage source;
    QColor light, dark;
    QPixmap scaled;
};

Squares &squares()
{
    static Squares s{{}, {}, BoardView::colorPresets()[0].light, BoardView::colorPresets()[0].dark, {}};
    return s;
}

// `t` of the way from `a` to `b`
QColor mix(const QColor &a, const QColor &b, qreal t)
{
    const auto channel = [t](int x, int y) { return qRound(x + (y - x) * t); };
    return QColor(channel(a.red(), b.red()), channel(a.green(), b.green()), channel(a.blue(), b.blue()));
}

// a fifth of the way to white
QColor towardWhite(const QColor &c)
{
    const auto channel = [](int v) { return v + qRound((255 - v) * 0.2); };
    return QColor(channel(c.red()), channel(c.green()), channel(c.blue()));
}
const QColor lastMoveColor(155, 199, 0, 105);
const QColor selectedColor(20, 85, 30, 128);
const QColor targetColor(20, 85, 30, 80);
const QColor premoveColor(20, 30, 85, 128);
const QColor premoveTargetColor(20, 30, 85, 80);
const QColor markColor(21, 120, 27, 170);
const QColor markedSquareColor(235, 97, 80, 204);
const QColor hintColor(40, 110, 200, 170);
const QColor hintOutlineColor(15, 35, 75, 220);
const QColor threatColor(200, 40, 40, 170);
const QColor barWhite(235, 235, 235);
const QColor barBlack(64, 64, 64);
const QColor lowTimeColor(200, 40, 40);
const QColor lowTimeLightColor(255, 110, 110); // on a dark background

} // namespace

BoardView::BoardView(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    frameTimer_ = new QTimer(this);
    frameTimer_->setTimerType(Qt::PreciseTimer);
    connect(frameTimer_, &QTimer::timeout, this, [this] {
        if (!animationClock_.isValid())
            animationClock_.start();
        if (animationClock_.elapsed() >= animationDuration_) {
            frameTimer_->stop();
            slides_.clear();
            fading_.clear();
        }
        update();
    });
    pulseTimer_ = new QTimer(this);
    pulseTimer_->setTimerType(Qt::PreciseTimer);
    connect(pulseTimer_, &QTimer::timeout, this,
            [this] { update(squareRect(hint_.first).united(squareRect(hint_.second)).toAlignedRect().adjusted(-1, -1, 1, 1)); });
}

void BoardView::setPosition(const Board &board, bool animate, const std::vector<Move> &premoves)
{
    for (int sq = 0; sq < 64; ++sq)
        position_[sq] = board.at(sq);
    premoves_ = premoves;
    const std::array<int, 64> next = premoves.empty() ? position_ : board.premovedSquares(colorOf(board.at(premoves.front().from)), premoves);
    // the piece picked up stays in hand if it was not moved or taken
    if (selected_ >= 0 && next[selected_] != squares_[selected_]) {
        selected_ = -1;
        pressed_ = dragging_ = false;
    }
    if (next != squares_) {
        // a new change first lands the pieces still in flight
        frameTimer_->stop();
        slides_.clear();
        fading_.clear();
        const std::array<int, 64> before = squares_;
        squares_ = next;
        if (animate && animationMs_ > 0)
            animateFrom(before);
    }
    droppedAt_ = -1;
    captures_ = board.captures();
    sideToMove_ = board.sideToMove();
    lastMove_ = board.lastMove();
    checkSquare_ = board.inCheck() ? board.kingSquare(board.sideToMove()) : -1;
    update();
}

void BoardView::setPieces(const std::array<int, 64> &squares)
{
    frameTimer_->stop();
    slides_.clear();
    fading_.clear();
    squares_ = position_ = squares;
    premoves_.clear();
    selected_ = -1;
    pressed_ = dragging_ = false;
    droppedAt_ = -1;
    captures_.clear();
    lastMove_ = {};
    checkSquare_ = -1;
    update();
}

void BoardView::setLighter(bool lighter)
{
    if (lighter == lighter_)
        return;
    lighter_ = lighter;
    update();
}

void BoardView::setCoordinatesShown(bool shown)
{
    coordinatesShown_ = shown;
    update();
}

void BoardView::setBlank(bool blank)
{
    blank_ = blank;
    update();
}

void BoardView::setPrompt(const QString &prompt)
{
    prompt_ = prompt;
    update();
}

void BoardView::setTinted(uint64_t squares, const QColor &color)
{
    if (tinted_ == squares && tintColor_ == color)
        return;
    tinted_ = squares;
    tintColor_ = color;
    update();
}

void BoardView::setEditing(bool editing)
{
    editing_ = editing;
    selected_ = -1;
    pressed_ = dragging_ = false;
    markFrom_ = -1;
    if (editing)
        clearMarks();
    update();
}

const std::vector<BoardView::Colors> &BoardView::colorPresets()
{
    static const std::vector<Colors> presets = {
        {QT_TRANSLATE_NOOP("BoardView", "Brown"), QColor(240, 217, 181), QColor(181, 136, 99)},
        {QT_TRANSLATE_NOOP("BoardView", "Blue"), QColor(0xea, 0xe9, 0xd2), QColor(0x4b, 0x73, 0x99)},
        {QT_TRANSLATE_NOOP("BoardView", "Gray"), QColor(0xd8, 0xd9, 0xd8), QColor(0xa8, 0xa9, 0xa8)},
        {QT_TRANSLATE_NOOP("BoardView", "Green"), QColor(0xee, 0xee, 0xd2), QColor(0x76, 0x96, 0x56)},
        {QT_TRANSLATE_NOOP("BoardView", "Orange"), QColor(0xfa, 0xe4, 0xae), QColor(0xd1, 0x88, 0x15)},
        {QT_TRANSLATE_NOOP("BoardView", "Pink"), QColor(0xfe, 0xff, 0xfe), QColor(0xfb, 0xd9, 0xe1)},
        {QT_TRANSLATE_NOOP("BoardView", "Purple"), QColor(0xf0, 0xf1, 0xf0), QColor(0x84, 0x76, 0xba)},
        {QT_TRANSLATE_NOOP("BoardView", "Red"), QColor(0xf5, 0xdb, 0xc3), QColor(0xbb, 0x57, 0x46)},
        {QT_TRANSLATE_NOOP("BoardView", "Sky"), QColor(0xf0, 0xf1, 0xf0), QColor(0xc4, 0xd8, 0xe4)},
        {QT_TRANSLATE_NOOP("BoardView", "Tan"), QColor(0xed, 0xcb, 0xa5), QColor(0xd8, 0xa4, 0x6d)},
    };
    return presets;
}

// the imported images' file types, as their extensions
static const QStringList imageTypes = {QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("webp")};

QStringList BoardView::boardImages()
{
    QStringList names;
    for (const QString &file : QDir(QStringLiteral(":/boards")).entryList({QStringLiteral("*.webp")}, QDir::Files, QDir::Name))
        names << file.chopped(5);
    for (const QFileInfo &file : QDir(importFolder(QStringLiteral("boards"))).entryInfoList(QDir::Files, QDir::Name))
        if (imageTypes.contains(file.suffix().toLower()) && !names.contains(file.completeBaseName()))
            names << file.completeBaseName();
    return names;
}

QString BoardView::boardImageFile(const QString &name)
{
    if (const QString builtIn = QStringLiteral(":/boards/%1.webp").arg(name); QFile::exists(builtIn))
        return builtIn;
    for (const QFileInfo &file : QDir(importFolder(QStringLiteral("boards"))).entryInfoList(QDir::Files, QDir::Name))
        if (file.completeBaseName() == name && imageTypes.contains(file.suffix().toLower()))
            return file.filePath();
    return {};
}

QString BoardView::importBoardImage(const QString &file)
{
    const QFileInfo info(file);
    const QString name = info.completeBaseName(), type = info.suffix().toLower();
    if (QFile::exists(QStringLiteral(":/boards/%1.webp").arg(name)))
        return tr("%1 is the name of a built-in board. Rename the file and import it again.").arg(name);
    if (name.isEmpty() || name.startsWith('.'))
        return tr("%1 cannot be a board's name. Rename the file and import it again.").arg(info.fileName());
    if (!imageTypes.contains(type) || QImage(file).isNull())
        return tr("%1 is not an image the game can read: a PNG, JPEG or WebP file.").arg(info.fileName());
    // copied under a hidden name, which then takes the place of an earlier image of the name
    QDir folder(importFolder(QStringLiteral("boards")));
    const QString copied = folder.filePath(QStringLiteral(".import.") + type);
    QFile::remove(copied);
    if (!folder.mkpath(QStringLiteral(".")) || !QFile::copy(file, copied))
        return tr("%1 could not be copied.").arg(file);
    for (const QFileInfo &old : folder.entryInfoList(QDir::Files))
        if (old.completeBaseName() == name)
            folder.remove(old.fileName());
    if (!folder.rename(copied, name + '.' + type))
        return tr("%1 could not be copied.").arg(file);
    if (squares().image == name)
        setBoardImage(name);
    return {};
}

QString BoardView::boardImage()
{
    return squares().image;
}

bool BoardView::setBoardImage(const QString &name)
{
    const QImage source = QImage(boardImageFile(name)).convertToFormat(QImage::Format_RGB32);
    if (source.isNull())
        return false;
    // the average colours of its light squares and of its dark ones, from every other pixel
    qint64 sums[2][3] = {};
    qint64 counts[2] = {};
    const qreal square = source.width() / 8.0, high = source.height() / 8.0;
    for (int y = 0; y < source.height(); y += 2)
        for (int x = 0; x < source.width(); x += 2) {
            const int dark = (int(x / square) + int(y / high)) % 2;
            const QRgb c = source.pixel(x, y);
            sums[dark][0] += qRed(c);
            sums[dark][1] += qGreen(c);
            sums[dark][2] += qBlue(c);
            ++counts[dark];
        }
    const auto average = [&](int dark) {
        return QColor(int(sums[dark][0] / counts[dark]), int(sums[dark][1] / counts[dark]), int(sums[dark][2] / counts[dark]));
    };
    squares() = {name, source, average(0), average(1), {}};
    return true;
}

void BoardView::setBoardColors(const QColor &light, const QColor &dark)
{
    squares() = {{}, {}, light, dark, {}};
}

QColor BoardView::lightSquares()
{
    return squares().light;
}

QColor BoardView::darkSquares()
{
    return squares().dark;
}

QPixmap BoardView::squarePixmap(int piece, int size, qreal devicePixelRatio, bool selected)
{
    QPixmap pixmap(QSize(size, size) * devicePixelRatio);
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(lightSquares());
    QPainter painter(&pixmap);
    if (selected)
        painter.fillRect(QRectF(0, 0, size, size), selectedColor);
    drawPiece(painter, QRectF(0, 0, size, size), piece);
    return pixmap;
}

QPixmap BoardView::circlePixmap(int piece, int size, qreal devicePixelRatio)
{
    QPixmap pixmap(QSize(size, size) * devicePixelRatio);
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(lightSquares());
    painter.drawEllipse(QRectF(0.5, 0.5, size - 1, size - 1));
    drawPiece(painter, QRectF(size * 0.12, size * 0.12, size * 0.76, size * 0.76), piece);
    return pixmap;
}

void BoardView::setMovable(std::vector<Move> moves, std::vector<Move> premoves, Color premover)
{
    movable_ = std::move(moves);
    premovable_ = std::move(premoves);
    premover_ = premover;
    if (selected_ >= 0 && !canPickUp(selected_)) {
        selected_ = -1;
        pressed_ = dragging_ = false;
    }
    updateCursor(mapFromGlobal(QCursor::pos()));
    update();
}

void BoardView::setHint(int from, int to, bool pulse)
{
    hint_ = {from, to};
    hintPulse_ = pulse && from >= 0 && to >= 0;
    if (hintPulse_ && hint_ != pulsed_) {
        pulsed_ = hint_;
        pulseClock_.start();
    }
    updatePulse();
    update();
}

int BoardView::hintAlpha() const
{
    if (!hintPulse_)
        return hintColor.alpha();
    if (animationMs_ == 0)
        return 245;
    // from 245 to 155 and back in 1 s
    constexpr int period = 1000;
    return qRound(200 + 45 * std::cos(2 * std::numbers::pi * double(pulseClock_.elapsed() % period) / period));
}

void BoardView::setAnimationMs(int ms)
{
    animationMs_ = ms;
    updatePulse();
    update();
}

// the pulse runs while the hint pulses and the animations are on, a frame per refresh of the screen
void BoardView::updatePulse()
{
    if (!hintPulse_ || animationMs_ == 0)
        pulseTimer_->stop();
    else if (!pulseTimer_->isActive())
        pulseTimer_->start(int(1000 / std::max<qreal>(screen()->refreshRate(), 60)));
}

void BoardView::setThreat(int from, int to)
{
    threat_ = {from, to};
    update();
}

void BoardView::setNoteArrows(const std::vector<Arrow> &arrows)
{
    if (arrows == noteArrows_)
        return;
    noteArrows_ = arrows;
    update();
}

void BoardView::setBadge(int square, Label label)
{
    badgeSquare_ = square;
    badgeLabel_ = label;
    update();
}

void BoardView::setEvaluationBar(bool shown)
{
    barShown_ = shown;
    update();
}

void BoardView::setEvaluation(std::optional<double> whiteWin, const QString &score)
{
    whiteWin_ = whiteWin;
    score_ = score;
    update();
}

void BoardView::setClocks(std::optional<std::array<qint64, 2>> left, std::optional<Color> running)
{
    // repainted where a face or the running clock changes
    const auto face = [](const std::optional<std::array<qint64, 2>> &clocks, Color side) {
        return clocks && (*clocks)[side] >= 0 ? clockFace((*clocks)[side]) : std::string();
    };
    const bool changed = running != runningClock_ || left.has_value() != clocks_.has_value() ||
                         face(left, White) != face(clocks_, White) || face(left, Black) != face(clocks_, Black);
    clocks_ = left;
    runningClock_ = running;
    if (changed)
        for (bool above : {true, false})
            update(clockRect(takenRow(above)).toAlignedRect().adjusted(-1, -1, 1, 1));
}

void BoardView::setPlayers(const std::array<QString, 2> &names, std::optional<Color> turn)
{
    if (names == names_ && turn == turn_)
        return;
    names_ = names;
    turn_ = turn;
    update();
}

void BoardView::setFlipped(bool flipped)
{
    flipped_ = flipped;
    update();
}

QRectF BoardView::boardRect() const
{
    // whole pixels per square, so squares meet without seams; a row of taken pieces above and below; the
    // evaluation bar and a gap on the left, the two centred together
    const int bar = barWidth(), gap = bar / 3;
    const qreal side = std::floor(std::max(0, std::min(width() - bar - gap, height() - 2 * takenRowHeight())) / 8.0) * 8;
    return QRectF((width() - side - bar - gap) / 2 + bar + gap, (height() - side) / 2, side, side);
}

int BoardView::barWidth() const
{
    return barShown_ ? shownBarWidth() : 0;
}

int BoardView::shownBarWidth() const
{
    return std::clamp(height() / 28, 12, 28);
}

int BoardView::widthToFillHeight() const
{
    const int bar = shownBarWidth();
    return (height() - 2 * takenRowHeight()) / 8 * 8 + bar + bar / 3;
}

int BoardView::takenRowHeight() const
{
    return qRound(fontMetrics().height() * 1.6);
}

BoardView::Material BoardView::material(Color side) const
{
    static constexpr int value[] = {0, 1, 3, 3, 5, 9, 0}; // by PieceType
    Material m;
    for (int piece : captures_)
        if (colorOf(piece) != side)
            m.taken.push_back(piece);
    std::sort(m.taken.begin(), m.taken.end());
    int lead = 0;
    for (int piece : position_)
        if (piece)
            lead += colorOf(piece) == side ? value[typeOf(piece)] : -value[typeOf(piece)];
    m.ahead = std::max(0, lead);
    return m;
}

// pieces of a kind overlap, kinds sit side by side, then the lead as "+3"
QRectF BoardView::takenRow(bool above) const
{
    const QRectF board = boardRect();
    const qreal height = takenRowHeight();
    return QRectF(board.left(), above ? board.top() - height : board.bottom(), board.width(), height);
}

QFont BoardView::clockFont() const
{
    QFont clock = font();
    clock.setBold(true);
    clock.setPixelSize(std::max(8, int(takenRowHeight() * 0.55)));
    return clock;
}

// wide enough for "00:00" and "0:00.0", at the right end of the row
QRectF BoardView::clockRect(const QRectF &row) const
{
    const QFontMetricsF metrics(clockFont());
    const qreal width = std::max(metrics.horizontalAdvance(QStringLiteral("00:00")), metrics.horizontalAdvance(QStringLiteral("0:00.0"))) +
                        metrics.height();
    const qreal margin = row.height() * 0.07;
    return QRectF(row.right() - width, row.top() + margin, width, row.height() - 2 * margin);
}

// the time left on a box, highlighted while the clock runs, red under 10 s
void BoardView::drawClock(QPainter &p, const QRectF &row, Color side) const
{
    if (!clocks_ || (*clocks_)[side] < 0)
        return;
    const qint64 left = (*clocks_)[side];
    const bool running = runningClock_ == side, low = left < 10000;
    const QRectF box = clockRect(row);
    QColor background = running ? palette().color(QPalette::Highlight) : palette().color(QPalette::Button);
    QColor text = running ? palette().color(QPalette::HighlightedText) : palette().color(QPalette::ButtonText);
    if (low && running) {
        background = lowTimeColor;
        text = Qt::white;
    } else if (low) {
        text = background.lightness() < 128 ? lowTimeLightColor : lowTimeColor;
    }
    p.setPen(running ? Qt::NoPen : QPen(palette().color(QPalette::Mid), 1));
    p.setBrush(background);
    p.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
    p.setFont(clockFont());
    p.setPen(text);
    p.drawText(box, Qt::AlignCenter, QString::fromStdString(clockFace(left)));
}

// the name's box, like a clock's, at the left end of the side's row, leaving room for the taken pieces, the lead
// and the clock, but at least two row heights wide
QRectF BoardView::nameRect(Color side) const
{
    if (names_[side].isEmpty())
        return {};
    const QRectF row = takenRow(side == (flipped_ ? White : Black));
    const QFontMetricsF metrics(clockFont());
    const qreal gap = row.height() * 0.24;
    qreal room = row.width() - takenWidth(side) - gap;
    if (clocks_ && (*clocks_)[side] >= 0)
        room -= clockRect(row).width() + gap;
    const qreal width = std::min({metrics.horizontalAdvance(names_[side]) + metrics.height(), row.width() * 0.4, std::max(room, row.height() * 2)});
    const qreal margin = row.height() * 0.07;
    return QRectF(row.left(), row.top() + margin, width, row.height() - 2 * margin);
}

// the width of the taken pieces, a kind's overlapping, and the lead after them
qreal BoardView::takenWidth(Color side) const
{
    const Material m = material(side);
    const qreal icon = takenRowHeight() * 0.8;
    qreal width = 0;
    for (size_t i = 0; i < m.taken.size(); ++i)
        width += i == 0 ? icon : m.taken[i] == m.taken[i - 1] ? icon * 0.4 : icon * 0.85;
    if (m.ahead > 0)
        width += (m.taken.empty() ? 0 : icon * 0.05) + QFontMetricsF(font()).horizontalAdvance(QStringLiteral("+%1").arg(m.ahead));
    return width;
}

QRectF BoardView::takenRect(Color side) const
{
    const QRectF row = takenRow(side == (flipped_ ? White : Black));
    const QRectF name = nameRect(side);
    const qreal left = name.isEmpty() ? row.left() : name.right() + row.height() * 0.24;
    return QRectF(left, row.top(), takenWidth(side), row.height());
}

// the name in its box, highlighted on the side's turn, cut with "…" where it does not fit
void BoardView::drawName(QPainter &p, Color side) const
{
    const QRectF box = nameRect(side);
    if (box.isEmpty())
        return;
    const bool turn = turn_ == side;
    p.setPen(turn ? Qt::NoPen : QPen(palette().color(QPalette::Mid), 1));
    p.setBrush(palette().color(turn ? QPalette::Highlight : QPalette::Button));
    p.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
    const QFontMetricsF metrics(clockFont());
    p.setFont(clockFont());
    p.setPen(palette().color(turn ? QPalette::HighlightedText : QPalette::ButtonText));
    p.drawText(box, Qt::AlignCenter, metrics.elidedText(names_[side], Qt::ElideRight, box.width() - metrics.height() / 2));
}

void BoardView::drawTaken(QPainter &p, Color side) const
{
    const Material m = material(side);
    const QRectF row = takenRect(side);
    const QRectF band = row.adjusted(0, row.height() * 0.1, 0, -row.height() * 0.1);
    const qreal icon = band.height();
    const qreal left = band.left();
    std::vector<qreal> xs;
    for (size_t i = 0; i < m.taken.size(); ++i)
        xs.push_back(i == 0 ? left : xs.back() + (m.taken[i] == m.taken[i - 1] ? icon * 0.4 : icon * 0.85));
    for (size_t i = 0; i < xs.size(); ++i)
        drawPiece(p, QRectF(xs[i], band.top(), icon, icon), m.taken[i]);
    if (m.ahead == 0)
        return;
    const qreal textX = xs.empty() ? left : xs.back() + icon * 1.05;
    p.setFont(font());
    p.setPen(palette().color(QPalette::WindowText));
    p.drawText(QRectF(textX, row.top(), row.right() - textX, row.height()), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("+%1").arg(m.ahead));
}

QRectF BoardView::squareRect(int sq) const
{
    const QRectF board = boardRect();
    const qreal s = board.width() / 8;
    const int column = flipped_ ? 7 - fileOf(sq) : fileOf(sq);
    const int row = flipped_ ? rankOf(sq) : 7 - rankOf(sq);
    return QRectF(board.x() + column * s, board.y() + row * s, s, s);
}

int BoardView::squareAt(QPointF pos) const
{
    const QRectF board = boardRect();
    if (!board.contains(pos))
        return -1;
    const qreal s = board.width() / 8;
    const int column = std::clamp(int((pos.x() - board.x()) / s), 0, 7);
    const int row = std::clamp(int((pos.y() - board.y()) / s), 0, 7);
    return flipped_ ? makeSquare(7 - column, row) : makeSquare(column, 7 - row);
}

bool BoardView::canPickUp(int sq) const
{
    if (sq < 0 || !squares_[sq])
        return false;
    if (premoving())
        return colorOf(squares_[sq]) == premover_;
    return !movable_.empty() && colorOf(squares_[sq]) == sideToMove_;
}

bool BoardView::canMove(int from, int to) const
{
    for (Move m : premoving() ? premovable_ : movable_)
        if (m.from == from && m.to == to)
            return true;
    return false;
}

void BoardView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF board = boardRect();
    const qreal s = board.width() / 8;

    // squares: the image scaled to the board, or the colours; then highlights
    Squares &look = squares();
    const QColor light = lighter_ ? towardWhite(look.light) : look.light, dark = lighter_ ? towardWhite(look.dark) : look.dark;
    if (blank_) {
        p.fillRect(board, mix(light, dark, 0.5));
        p.setPen(QPen(mix(light, dark, 0.8), 1));
        for (int i = 1; i < 8; ++i) {
            p.drawLine(QPointF(board.left() + i * s, board.top()), QPointF(board.left() + i * s, board.bottom()));
            p.drawLine(QPointF(board.left(), board.top() + i * s), QPointF(board.right(), board.top() + i * s));
        }
    } else if (!look.source.isNull()) {
        const qreal ratio = devicePixelRatioF();
        const int pixels = qRound(board.width() * ratio);
        if (look.scaled.width() != pixels || look.scaled.devicePixelRatio() != ratio) {
            look.scaled = QPixmap::fromImage(look.source.scaled(pixels, pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
            look.scaled.setDevicePixelRatio(ratio);
        }
        p.drawPixmap(board.topLeft(), look.scaled);
        if (lighter_)
            p.fillRect(board, QColor(255, 255, 255, 51));
    }
    // the last move's squares: with its badge, in the colour of the badge's disc, fainter where the piece left
    const auto moveColor = [this](int sq) {
        if (badgeSquare_ < 0 || badgeSquare_ != lastMove_.to)
            return lastMoveColor;
        QColor color = labelDiscColor(badgeLabel_);
        color.setAlphaF(sq == lastMove_.to ? 0.6 : 0.3);
        return color;
    };
    for (int sq = 0; sq < 64; ++sq) {
        const QRectF r = squareRect(sq);
        if (look.source.isNull() && !blank_)
            p.fillRect(r, (fileOf(sq) + rankOf(sq)) % 2 == 0 ? dark : light);
        if (tinted_ >> sq & 1)
            p.fillRect(r, tintColor_);
        if (!lastMove_.isNull() && (sq == lastMove_.from || sq == lastMove_.to))
            p.fillRect(r, moveColor(sq));
        if (std::any_of(premoves_.begin(), premoves_.end(), [sq](Move m) { return sq == m.from || sq == m.to; }))
            p.fillRect(r, premoveColor);
        if (sq == selected_)
            p.fillRect(r, selectedColor);
        if (std::find(markedSquares_.begin(), markedSquares_.end(), sq) != markedSquares_.end())
            p.fillRect(r, markedSquareColor);
    }
    if (checkSquare_ >= 0) {
        const QRectF r = squareRect(checkSquare_);
        QRadialGradient glow(r.center(), s * 0.6);
        glow.setColorAt(0, QColor(255, 0, 0));
        glow.setColorAt(0.25, QColor(231, 0, 0));
        glow.setColorAt(0.89, QColor(169, 0, 0, 0));
        p.fillRect(r, glow);
    }

    // coordinates along the bottom and left edges
    QFont font = p.font();
    font.setPixelSize(std::max(8, int(s * 0.17)));
    font.setBold(true);
    p.setFont(font);
    const qreal pad = s * 0.05;
    for (int i = 0; i < 8 && coordinatesShown_; ++i) {
        const int fileSquare = flipped_ ? makeSquare(i, 7) : makeSquare(i, 0);
        const QRectF fr = squareRect(fileSquare).adjusted(pad, pad, -pad, -pad / 2);
        p.setPen((fileOf(fileSquare) + rankOf(fileSquare)) % 2 == 0 ? light : dark);
        p.drawText(fr, Qt::AlignRight | Qt::AlignBottom, QString(QChar('a' + i)));
        const int rankSquare = flipped_ ? makeSquare(7, i) : makeSquare(0, i);
        const QRectF rr = squareRect(rankSquare).adjusted(pad / 2, pad / 2, -pad, -pad);
        p.setPen((fileOf(rankSquare) + rankOf(rankSquare)) % 2 == 0 ? light : dark);
        p.drawText(rr, Qt::AlignLeft | Qt::AlignTop, QString(QChar('1' + i)));
    }

    // where the selected piece can go: a dot on empty squares, a ring around pieces; in another colour for premoves
    if (selected_ >= 0) {
        const int hovered = pressed_ ? squareAt(mousePos_) : -1;
        const QColor color = premoving() ? premoveTargetColor : targetColor;
        p.setPen(Qt::NoPen);
        for (Move m : premoving() ? premovable_ : movable_) {
            if (m.from != selected_)
                continue;
            const QRectF r = squareRect(m.to);
            if (m.to == hovered) {
                p.fillRect(r, color);
            } else if (squares_[m.to]) {
                QPainterPath ring;
                ring.setFillRule(Qt::OddEvenFill);
                ring.addEllipse(r);
                ring.addEllipse(r.center(), s * 0.42, s * 0.42);
                p.fillPath(ring, color);
            } else {
                p.setBrush(color);
                p.drawEllipse(r.center(), s * 0.16, s * 0.16);
            }
        }
    }

    // leaving pieces fading out under pieces at rest (one dropped on a piece it takes), pieces in flight, then marks,
    // then the names and clocks, then the held piece under the mouse
    // how far the slides are, read from the clock when painting, eased in and out
    static const QEasingCurve easing(QEasingCurve::InOutCubic);
    if (animating() && !animationClock_.isValid())
        animationClock_.start();
    const qreal t = animating() ? easing.valueForProgress(std::min(1.0, animationClock_.nsecsElapsed() / 1e6 / animationDuration_)) : 1;
    auto inFlight = [this](int sq) {
        return std::any_of(slides_.begin(), slides_.end(), [sq](const Slide &s) { return s.to == sq; });
    };
    // pieces at rest from the top row down, so that one taller than its square is in front of the one above it
    p.setOpacity(1 - t);
    for (auto [sq, piece] : fading_)
        drawPiece(p, squareRect(sq), piece, true);
    p.setOpacity(1);
    std::array<int, 64> order;
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [this](int a, int b) { return squareRect(a).top() < squareRect(b).top(); });
    for (int sq : order)
        if (squares_[sq] && !(pressed_ && sq == selected_) && !inFlight(sq))
            drawPiece(p, squareRect(sq), squares_[sq], true);
    for (const Slide &slide : slides_) {
        const QRectF a = squareRect(slide.from), b = squareRect(slide.to);
        drawPiece(p, a.translated((b.topLeft() - a.topLeft()) * t), slide.piece, true);
    }
    if (badgeSquare_ >= 0) {
        const QRectF r = squareRect(badgeSquare_);
        const qreal d = std::round(s * 0.36);
        drawBadge(p, QRectF(r.right() - d * 0.9, r.top() - d * 0.1, d, d), badgeLabel_);
    }
    for (const Arrow &a : noteArrows_)
        drawMark(p, a.from, a.to, a.color);
    if (hint_.first >= 0 && hint_.second >= 0)
        drawMark(p, hint_.first, hint_.second, QColor(hintColor.red(), hintColor.green(), hintColor.blue(), hintAlpha()), hintPulse_);
    if (threat_.first >= 0 && threat_.second >= 0)
        drawMark(p, threat_.first, threat_.second, threatColor);
    for (auto [from, to] : arrows_)
        drawMark(p, from, to, markColor);
    if (const int to = squareAt(mousePos_); markFrom_ >= 0 && to >= 0 && to != markFrom_)
        drawMark(p, markFrom_, to, markColor);
    // the prompt, light with a dark edge so that it reads on both colours of squares
    if (!prompt_.isEmpty()) {
        QFont big = p.font();
        big.setPixelSize(int(s * 2));
        big.setBold(true);
        QPainterPath text;
        text.addText(0, 0, big, prompt_);
        const QRectF bounds = text.boundingRect();
        text.translate(board.center() - bounds.center());
        p.setPen(QPen(QColor(0, 0, 0, 130), s * 0.06));
        p.setBrush(QColor(255, 255, 255, 185));
        p.drawPath(text);
    }
    // names, taken pieces and clocks, over pieces of the top row taller than their squares: the side at the top of
    // the board above it, the other below
    const Color top = flipped_ ? White : Black;
    drawName(p, top);
    drawName(p, opposite(top));
    drawTaken(p, top);
    drawTaken(p, opposite(top));
    drawClock(p, takenRow(true), top);
    drawClock(p, takenRow(false), opposite(top));
    if (barShown_)
        drawEvaluationBar(p);
    if (pressed_ && selected_ >= 0)
        drawPiece(p, QRectF(mousePos_.x() - s / 2, mousePos_.y() - s / 2, s, s), squares_[selected_], true);
}

bool BoardView::animating() const
{
    return frameTimer_->isActive();
}

// Pairs each piece that arrived on a square with the nearest one of its kind that left a square, then pawns
// with the pieces they became or came back from, and slides each pair. Pieces that left unpaired fade out;
// pieces that arrived unpaired (taken pieces put back) just appear.
void BoardView::animateFrom(const std::array<int, 64> &before)
{
    std::vector<std::pair<int, int>> left, arrived; // square and piece
    for (int sq = 0; sq < 64; ++sq) {
        if (before[sq] && before[sq] != squares_[sq])
            left.emplace_back(sq, before[sq]);
        if (squares_[sq] && squares_[sq] != before[sq])
            arrived.emplace_back(sq, squares_[sq]);
    }
    auto distance = [](int a, int b) {
        const int df = fileOf(a) - fileOf(b), dr = rankOf(a) - rankOf(b);
        return df * df + dr * dr;
    };
    for (bool promotion : {false, true}) {
        for (auto it = arrived.begin(); it != arrived.end();) {
            const auto [to, piece] = *it;
            int best = -1;
            for (int i = 0; i < int(left.size()); ++i) {
                const int other = left[i].second;
                const bool match = promotion ? colorOf(other) == colorOf(piece) && (typeOf(other) == Pawn) != (typeOf(piece) == Pawn)
                                             : other == piece;
                if (match && (best < 0 || distance(left[i].first, to) < distance(left[best].first, to)))
                    best = i;
            }
            if (best < 0) {
                ++it;
                continue;
            }
            if (to != droppedAt_)
                slides_.push_back({piece, left[best].first, to});
            left.erase(left.begin() + best);
            it = arrived.erase(it);
        }
    }
    fading_ = std::move(left);
    if (slides_.empty() && fading_.empty())
        return;
    // a frame per screen refresh; Qt's own animations stop at about 60 per second. The slides start with their first
    // frame, so that work done after the move does not cut them short.
    animationDuration_ = animationMs_;
    animationClock_.invalidate();
    frameTimer_->start(int(1000 / std::max<qreal>(screen()->refreshRate(), 60)));
    update();
}

void BoardView::mousePressEvent(QMouseEvent *event)
{
    if (editing_) {
        const int sq = squareAt(event->position());
        if (sq >= 0 && (event->button() == Qt::LeftButton || event->button() == Qt::RightButton))
            emit squareClicked(sq, event->button() == Qt::RightButton);
        return;
    }
    if (event->button() == Qt::RightButton) {
        markFrom_ = squareAt(event->position());
        mousePos_ = event->position();
        update();
        return;
    }
    if (event->button() != Qt::LeftButton)
        return;
    clearMarks();
    const int sq = squareAt(event->position());
    if (selected_ >= 0 && canMove(selected_, sq)) {
        choose(selected_, sq);
        return;
    }
    if (canPickUp(sq)) {
        wasSelected_ = sq == selected_;
        selected_ = sq;
        pressed_ = true;
        pressPos_ = mousePos_ = event->position();
    } else {
        selected_ = -1;
        if (!premoves_.empty())
            emit premovesCancelled();
    }
    update();
    updateCursor(event->position());
}

void BoardView::mouseMoveEvent(QMouseEvent *event)
{
    mousePos_ = event->position();
    if (pressed_ && !dragging_ && (mousePos_ - pressPos_).manhattanLength() >= QApplication::startDragDistance())
        dragging_ = true;
    if (pressed_ || markFrom_ >= 0)
        update();
    updateCursor(mousePos_);
}

void BoardView::mouseReleaseEvent(QMouseEvent *event)
{
    if (editing_)
        return;
    if (event->button() == Qt::RightButton) {
        const int to = squareAt(event->position());
        if (markFrom_ >= 0 && to >= 0)
            toggleMark(markFrom_, to);
        markFrom_ = -1;
        update();
        return;
    }
    if (event->button() != Qt::LeftButton || !pressed_)
        return;
    const bool dragged = dragging_;
    pressed_ = dragging_ = false;
    const int sq = squareAt(event->position());
    if (sq == selected_) {
        // a click on the selected piece deselects it
        if (wasSelected_ && !dragged)
            selected_ = -1;
    } else if (canMove(selected_, sq)) {
        if (dragged)
            droppedAt_ = sq;
        choose(selected_, sq);
        return;
    } else {
        selected_ = -1;
        if (dragged && sq >= 0)
            emit illegalDrop();
    }
    update();
    updateCursor(event->position());
}

void BoardView::choose(int from, int to)
{
    selected_ = -1;
    pressed_ = dragging_ = false;
    update();
    if (premoving())
        emit premoveChosen(from, to);
    else
        emit moveChosen(from, to);
}

void BoardView::clearMarks()
{
    markedSquares_.clear();
    arrows_.clear();
    update();
}

void BoardView::toggleMark(int from, int to)
{
    if (from == to) {
        auto it = std::find(markedSquares_.begin(), markedSquares_.end(), from);
        if (it == markedSquares_.end())
            markedSquares_.push_back(from);
        else
            markedSquares_.erase(it);
        return;
    }
    auto it = std::find(arrows_.begin(), arrows_.end(), std::pair(from, to));
    if (it == arrows_.end())
        arrows_.emplace_back(from, to);
    else
        arrows_.erase(it);
}

// a ring inside the square, or an arrow from the centre of one square to the centre of another
void BoardView::drawMark(QPainter &p, int from, int to, const QColor &color, bool outlined) const
{
    const QRectF a = squareRect(from);
    const qreal s = a.width();
    // a ring, or an arrow as one polygon, so the translucent shaft and head do not overlap
    QPainterPath shape;
    if (from == to) {
        QPainterPath circle;
        circle.addEllipse(a.adjusted(s * 0.06, s * 0.06, -s * 0.06, -s * 0.06));
        QPainterPathStroker ring;
        ring.setWidth(s * 0.07);
        shape = ring.createStroke(circle);
    } else {
        const QPointF start = a.center(), tip = squareRect(to).center();
        const QPointF d = tip - start;
        const QPointF u = d / std::hypot(d.x(), d.y());
        const QPointF n(-u.y(), u.x());
        const qreal shaft = s * 0.08, head = s * 0.2;
        const QPointF base = tip - u * (s * 0.38);
        shape.addPolygon(QPolygonF{start + n * shaft, base + n * shaft, base + n * head, tip, base - n * head, base - n * shaft,
                                   start - n * shaft});
        shape.closeSubpath();
    }
    // the outline around it, outside it
    if (outlined) {
        QPainterPathStroker edge;
        edge.setWidth(s * 0.06);
        edge.setJoinStyle(Qt::RoundJoin);
        p.fillPath(edge.createStroke(shape).subtracted(shape), hintOutlineColor);
    }
    p.fillPath(shape, color);
}

void BoardView::drawEvaluationBar(QPainter &p) const
{
    const QRectF board = boardRect();
    const int bar = barWidth();
    const QRectF r(board.left() - bar / 3 - bar, board.top(), bar, board.height());
    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    p.fillRect(r, barBlack);
    // White's share from the bottom, or from the top when the board is flipped
    if (whiteWin_) {
        const qreal white = std::round(r.height() * std::clamp(*whiteWin_, 0.0, 100.0) / 100);
        p.fillRect(flipped_ ? QRectF(r.left(), r.top(), r.width(), white) : QRectF(r.left(), r.bottom() - white, r.width(), white), barWhite);
        // the score at the end of the side ahead, in the other colour
        const bool whiteAhead = *whiteWin_ >= 50;
        QFont font = p.font();
        font.setPixelSize(std::max(7, int(bar * 0.42)));
        font.setBold(true);
        p.setFont(font);
        p.setPen(whiteAhead ? barBlack : barWhite);
        const qreal h = bar * 1.1;
        const bool atBottom = whiteAhead != flipped_;
        p.drawText(QRectF(r.left() - bar, atBottom ? r.bottom() - h : r.top(), r.width() + 2 * bar, h), Qt::AlignCenter, score_);
    }
    p.setPen(QColor(128, 128, 128));
    p.setBrush(Qt::NoBrush);
    p.drawRect(r.adjusted(0, 0, -1, -1));
    p.restore();
}

void BoardView::updateCursor(QPointF pos)
{
    const int sq = squareAt(pos);
    if (pressed_)
        setCursor(Qt::ClosedHandCursor);
    else if (canPickUp(sq) || (selected_ >= 0 && canMove(selected_, sq)))
        setCursor(Qt::PointingHandCursor);
    else
        unsetCursor();
}
