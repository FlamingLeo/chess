#include "pieces.h"

#include <QImage>
#include <QPainter>
#include <algorithm>
#include <array>
#include <vector>

#include "board.h"

namespace chess {

namespace {

// the piece images from pieces/ in the program's resources, indexed by piece; in full colour, since the files
// have 15-colour palettes and scaling keeps the palette, dithering the edges
const std::array<QImage, 16> &images()
{
    static const std::array<QImage, 16> cache = [] {
        std::array<QImage, 16> out;
        for (Color c : {White, Black})
            for (int t = Pawn; t <= King; ++t)
                out[makePiece(c, PieceType(t))] = QImage(QString(":/pieces/%1%2.png").arg(c == White ? 'w' : 'b').arg("pnbrqk"[t - Pawn]))
                                                      .convertToFormat(QImage::Format_ARGB32_Premultiplied);
        return out;
    }();
    return cache;
}

QPixmap scaled(int piece, int pixels)
{
    return QPixmap::fromImage(images()[piece].scaled(pixels, pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
}

} // namespace

void drawPiece(QPainter &painter, const QRectF &square, int piece)
{
    // pieces appear at a few sizes at once (board, taken pieces, move list), so keep scaled pixmaps for the
    // sizes and screen scales used last
    struct Set {
        int pixels;
        qreal ratio;
        std::array<QPixmap, 16> pixmaps;
    };
    static std::vector<Set> cache; // most recently used first
    const qreal ratio = painter.device()->devicePixelRatioF();
    const int pixels = qRound(square.width() * ratio);
    if (pixels <= 0)
        return;
    auto it = std::find_if(cache.begin(), cache.end(), [pixels, ratio](const Set &s) { return s.pixels == pixels && s.ratio == ratio; });
    if (it == cache.end()) {
        if (cache.size() == 4)
            cache.pop_back();
        cache.insert(cache.begin(), {pixels, ratio, {}});
    } else {
        std::rotate(cache.begin(), it, it + 1);
    }
    QPixmap &pixmap = cache.front().pixmaps[piece];
    if (pixmap.isNull()) {
        pixmap = scaled(piece, pixels);
        pixmap.setDevicePixelRatio(ratio);
    }
    painter.drawPixmap(square.topLeft(), pixmap);
}

QPixmap piecePixmap(int piece, int size, qreal devicePixelRatio)
{
    QPixmap pixmap = scaled(piece, qRound(size * devicePixelRatio));
    pixmap.setDevicePixelRatio(devicePixelRatio);
    return pixmap;
}

} // namespace chess
