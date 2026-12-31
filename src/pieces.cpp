#include "pieces.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QSvgRenderer>
#include <algorithm>
#include <array>
#include <memory>
#include <vector>

#include "board.h"
#include "imports.h"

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

// the file of a piece in `folder`, in one of the formats; empty without one
QString fileIn(const QString &folder, int piece)
{
    for (const char *format : formats) {
        const QString path = QStringLiteral("%1/%2.%3").arg(folder, fileName(piece), QLatin1String(format));
        if (QFile::exists(path))
            return path;
    }
    return {};
}

// a set's file of a piece, built in or imported; empty without one
QString pieceFile(const QString &set, int piece)
{
    const QString builtIn = fileIn(QStringLiteral(":/pieces/") + set, piece);
    return builtIn.isEmpty() ? fileIn(importFolder(QStringLiteral("pieces")) + '/' + set, piece) : builtIn;
}

// A piece's picture from its file, null without a file or for a broken one; an image in full colour, since the files
// may have palettes, and scaling keeps the palette, dithering the edges
Art loadArt(const QString &file)
{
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
            d.arts[piece] = loadArt(pieceFile(d.set, piece));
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
    // the built-in sets, then the imported ones
    QStringList sets;
    for (const QDir &folder : {QDir(QStringLiteral(":/pieces")), QDir(importFolder(QStringLiteral("pieces")))})
        for (const QString &set : folder.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
            if (!sets.contains(set) && std::all_of(std::begin(allPieces), std::end(allPieces), [&set](int piece) { return !pieceFile(set, piece).isEmpty(); }))
                sets << set;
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

QString importPieces(const QString &folder)
{
    const QString set = QDir(folder).dirName();
    if (set.isEmpty() || set.startsWith('.'))
        return QCoreApplication::translate("Pieces", "%1 cannot be a piece set's name. Rename the folder and import it again.").arg(folder);
    if (QDir(QStringLiteral(":/pieces/") + set).exists())
        return QCoreApplication::translate("Pieces", "%1 is the name of a built-in set. Rename the folder and import it again.").arg(set);
    // a picture of each piece that the game can read
    QStringList files, missing;
    for (int piece : allPieces) {
        const QString file = fileIn(folder, piece);
        if (file.isEmpty())
            missing << fileName(piece);
        else if (loadArt(file).isNull())
            return QCoreApplication::translate("Pieces", "%1 is not a picture the game can read.").arg(QFileInfo(file).fileName());
        files << file;
    }
    if (!missing.isEmpty())
        return QCoreApplication::translate("Pieces", "Pictures missing: %1. A piece set is a folder with wp, wn, wb, wr, wq, wk, bp, bn, bb, br, bq and bk, "
                                                     "each as an SVG, PNG or WebP file.")
            .arg(missing.join(QStringLiteral(", ")));
    // copied into a new folder, which then takes the place of an earlier set of the name
    const QDir sets(importFolder(QStringLiteral("pieces")));
    if (!sets.mkpath(QStringLiteral(".")))
        return QCoreApplication::translate("Pieces", "The folder %1 could not be made.").arg(sets.path());
    QTemporaryDir copied(sets.filePath(QStringLiteral(".import-XXXXXX")));
    if (!copied.isValid())
        return QCoreApplication::translate("Pieces", "The folder %1 could not be made.").arg(sets.path());
    for (const QString &file : files)
        if (!QFile::copy(file, copied.filePath(QFileInfo(file).fileName())))
            return QCoreApplication::translate("Pieces", "%1 could not be copied.").arg(file);
    QDir(sets.filePath(set)).removeRecursively();
    if (!QDir().rename(copied.path(), sets.filePath(set)))
        return QCoreApplication::translate("Pieces", "The folder %1 could not be made.").arg(sets.filePath(set));
    copied.setAutoRemove(false);
    if (set == drawn().set)
        drawn() = Drawn{set, {}, {}};
    return {};
}

QImage pieceImage(const QString &set, int piece, int pixels)
{
    const Art art = loadArt(pieceFile(set, piece));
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
