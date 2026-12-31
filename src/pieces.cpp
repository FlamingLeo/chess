#include "pieces.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QSvgRenderer>
#include <algorithm>
#include <array>
#include <memory>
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

// the formats of the pieces' files, as their extensions
const char *const formats[] = {"svg", "png", "webp"};

// A piece's picture: a drawing, drawn at any size, or an image
struct Art {
    std::shared_ptr<QSvgRenderer> drawing;
    QImage image;
    // its width and height, which give its shape
    QSizeF size() const { return drawing ? drawing->viewBoxF().size() : QSizeF(image.size()); }
    bool isNull() const { return !drawing && image.isNull(); }
};

// a set's file of a piece, in one of the formats; empty without one
QString pieceFile(const QString &set, int piece)
{
    for (const char *format : formats) {
        const QString path = QStringLiteral(":/pieces/%1/%2.%3").arg(set, fileName(piece), QLatin1String(format));
        if (QFile::exists(path))
            return path;
    }
    return {};
}

// A set's picture of a piece, null without a file or for a broken one; an image in full colour, since the files may
// have palettes, and scaling keeps the palette, dithering the edges
Art loadArt(const QString &set, int piece)
{
    const QString file = pieceFile(set, piece);
    Art art;
    if (file.endsWith(QStringLiteral(".svg"))) {
        auto drawing = std::make_shared<QSvgRenderer>(file);
        if (drawing->isValid() && !drawing->viewBoxF().isEmpty())
            art.drawing = drawing;
    } else if (!file.isEmpty()) {
        art.image = QImage(file).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    return art;
}

// the picture at `size` pixels: the drawing drawn at that size, or the image scaled to it
QImage drawnArt(const Art &art, QSize size)
{
    if (!art.drawing)
        return art.image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    art.drawing->render(&painter, QRectF(QPointF(), QSizeF(size)));
    return image;
}

// the pieces drawn, and their pictures at the sizes and screen scales used last, most recently used first
struct Scaled {
    int pixels;
    qreal ratio;
    bool standing;
    std::array<QPixmap, 16> pixmaps;
};
struct Drawn {
    QString set = QStringLiteral("cburnett");
    std::array<Art, 16> arts;
    std::vector<Scaled> scaled;
};

Drawn &drawn()
{
    static Drawn d;
    return d;
}

// the set's pictures
const std::array<Art, 16> &arts()
{
    Drawn &d = drawn();
    if (d.arts[allPieces[0]].isNull())
        for (int piece : allPieces)
            d.arts[piece] = loadArt(d.set, piece);
    return d.arts;
}

// the size in pixels of a picture of `shape` drawn for a square `pixels` wide: as wide as the square, or for a taller
// picture as high as it unless standing
QSize scaledSize(QSizeF shape, int pixels, bool standing)
{
    if (shape.height() <= shape.width() || standing)
        return QSize(pixels, qRound(pixels * shape.height() / shape.width()));
    return QSize(qRound(pixels * shape.width() / shape.height()), pixels);
}

} // namespace

QStringList pieceSets()
{
    static const QStringList sets = [] {
        QStringList out;
        for (const QString &set : QDir(QStringLiteral(":/pieces")).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
            if (std::all_of(std::begin(allPieces), std::end(allPieces), [&set](int piece) { return !pieceFile(set, piece).isEmpty(); }))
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

QImage pieceImage(const QString &set, int piece, int pixels)
{
    const Art art = loadArt(set, piece);
    if (art.isNull() || pixels <= 0)
        return {};
    return drawnArt(art, scaledSize(art.size(), pixels, false));
}

void drawPiece(QPainter &painter, const QRectF &square, int piece, bool standing)
{
    // pieces appear at a few sizes at once (board, taken pieces, move list), so keep their pictures for the sizes and
    // screen scales used last
    std::vector<Scaled> &cache = drawn().scaled;
    const qreal ratio = painter.device()->devicePixelRatioF();
    const int pixels = qRound(square.width() * ratio);
    const Art &art = arts()[piece];
    if (pixels <= 0 || art.isNull())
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
        pixmap = QPixmap::fromImage(drawnArt(art, scaledSize(art.size(), pixels, standing)));
        pixmap.setDevicePixelRatio(ratio);
    }
    // a taller one standing on the square's foot, or in its middle
    const QSizeF size = pixmap.deviceIndependentSize();
    QPointF at = square.topLeft();
    if (art.size().height() > art.size().width())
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
