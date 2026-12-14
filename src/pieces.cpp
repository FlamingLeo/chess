#include "pieces.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <algorithm>
#include <array>
#include <vector>

#include "board.h"

namespace chess {

namespace {

// a piece's file in its set's folder, as "wp" for the white pawn
QString fileName(int piece)
{
    return QStringLiteral("%1%2").arg((piece >> 3) == White ? 'w' : 'b').arg("pnbrqk"[(piece & 7) - Pawn]);
}

const int allPieces[] = {makePiece(White, Pawn), makePiece(White, Knight), makePiece(White, Bishop), makePiece(White, Rook),
                         makePiece(White, Queen), makePiece(White, King),  makePiece(Black, Pawn),   makePiece(Black, Knight),
                         makePiece(Black, Bishop), makePiece(Black, Rook), makePiece(Black, Queen),  makePiece(Black, King)};

// the pieces drawn, and their images scaled for the sizes and screen scales used last, most recently used first
struct Scaled {
    int pixels;
    qreal ratio;
    bool standing;
    std::array<QPixmap, 16> pixmaps;
};
struct Drawn {
    QString set = QStringLiteral("neo");
    std::array<QImage, 16> images;
    std::vector<Scaled> scaled;
};

Drawn &drawn()
{
    static Drawn d;
    return d;
}

// the set's images, in full colour, since the files may have palettes, and scaling keeps the palette, dithering the
// edges
const std::array<QImage, 16> &images()
{
    Drawn &d = drawn();
    if (d.images[allPieces[0]].isNull())
        for (int piece : allPieces)
            d.images[piece] = pieceImage(d.set, piece);
    return d.images;
}

// the size in pixels of a piece's image drawn for a square `pixels` wide: as wide as the square, or for a taller
// image as high as it unless standing
QSize scaledSize(const QImage &image, int pixels, bool standing)
{
    if (image.height() <= image.width() || standing)
        return QSize(pixels, qRound(pixels * qreal(image.height()) / image.width()));
    return QSize(qRound(pixels * qreal(image.width()) / image.height()), pixels);
}

} // namespace

QStringList pieceSets()
{
    static const QStringList sets = [] {
        QStringList out;
        for (const QString &set : QDir(QStringLiteral(":/pieces")).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
            if (std::all_of(std::begin(allPieces), std::end(allPieces),
                            [&set](int piece) { return QFile::exists(QStringLiteral(":/pieces/%1/%2.png").arg(set, fileName(piece))); }))
                out << set;
        return out;
    }();
    return sets;
}

QString pieceSet()
{
    return drawn().set;
}

void setPieceSet(const QString &name)
{
    if (name == drawn().set || !pieceSets().contains(name))
        return;
    drawn() = Drawn{name, {}, {}};
}

QImage pieceImage(const QString &set, int piece)
{
    return QImage(QStringLiteral(":/pieces/%1/%2.png").arg(set, fileName(piece))).convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

void drawPiece(QPainter &painter, const QRectF &square, int piece, bool standing)
{
    // pieces appear at a few sizes at once (board, taken pieces, move list), so keep scaled pixmaps for the
    // sizes and screen scales used last
    std::vector<Scaled> &cache = drawn().scaled;
    const qreal ratio = painter.device()->devicePixelRatioF();
    const int pixels = qRound(square.width() * ratio);
    const QImage &image = images()[piece];
    if (pixels <= 0 || image.isNull())
        return;
    auto it = std::find_if(cache.begin(), cache.end(), [=](const Scaled &s) { return s.pixels == pixels && s.ratio == ratio && s.standing == standing; });
    if (it == cache.end()) {
        if (cache.size() == 6)
            cache.pop_back();
        cache.insert(cache.begin(), {pixels, ratio, standing, {}});
    } else {
        std::rotate(cache.begin(), it, it + 1);
    }
    QPixmap &pixmap = cache.front().pixmaps[piece];
    if (pixmap.isNull()) {
        pixmap = QPixmap::fromImage(image.scaled(scaledSize(image, pixels, standing), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        pixmap.setDevicePixelRatio(ratio);
    }
    // a taller one standing on the square's foot, or in its middle
    const QSizeF size = pixmap.deviceIndependentSize();
    QPointF at = square.topLeft();
    if (image.height() > image.width())
        at = standing ? QPointF(square.left(), square.bottom() - size.height()) : QPointF(square.center().x() - size.width() / 2, square.top());
    painter.drawPixmap(at, pixmap);
}

QPixmap piecePixmap(int piece, int size, qreal devicePixelRatio)
{
    QPixmap pixmap(QSize(size, size) * devicePixelRatio);
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    drawPiece(painter, QRectF(0, 0, size, size), piece);
    return pixmap;
}

} // namespace chess
