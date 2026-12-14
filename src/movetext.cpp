#include "movetext.h"

#include <QBuffer>
#include <QFontMetricsF>
#include <QHash>
#include <QImage>
#include <QPainter>
#include <algorithm>
#include <cmath>

#include "badges.h"
#include "moveline.h"
#include "pieces.h"

using chess::Label;

namespace {

// the marks around a move, and around a label's word after a character for the label
constexpr QChar moveStart(0xe000), moveEnd(0xe001), labelStart(0xe002), labelEnd(0xe003);
constexpr char16_t labelBase = 0xe010;

// the label a mark's character names, if it names one
std::optional<Label> markedLabel(QChar c)
{
    const int k = c.unicode() - labelBase;
    return k >= 0 && k < chess::labelCount ? std::optional(Label(k)) : std::nullopt;
}

bool hasPiece(const QString &moves)
{
    static const QString letters = QStringLiteral("NBRQK");
    return std::any_of(moves.begin(), moves.end(), [](QChar c) { return letters.contains(c); });
}

// a line of text's height in the font, which an image as high as it keeps
int lineHeight(const QFont &font)
{
    const QFontMetricsF metrics(font);
    return int(std::ceil(metrics.ascent()) + std::ceil(metrics.descent()));
}

// The moves drawn in the font as one image of a line's height, with piece images for their letters, as an <img>
// with the moves as its alt text; its foot on the line's, so its text's baseline is the line's
QString movesImage(const QString &moves, const QFont &font, const QColor &ink, qreal ratio)
{
    static QHash<QString, QString> cache;
    const QString key = moves + QChar(0) + font.key() + QChar(0) + ink.name() + QChar(0) + QString::number(ratio) + QChar(0) + chess::pieceSet();
    if (const auto it = cache.constFind(key); it != cache.cend())
        return *it;
    const QFontMetricsF metrics(font);
    const int height = lineHeight(font);
    const int width = int(std::ceil(drawPieceText(nullptr, font, moves, 0, {}, 0, height)));
    QImage image(QSize(width, height) * ratio, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    painter.setPen(ink);
    drawPieceText(&painter, font, moves, 0, QRectF(0, height - metrics.descent() - metrics.ascent(), width, metrics.height()), height / 2.0, height);
    painter.end();
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    const QString html = QStringLiteral("<img src=\"data:image/png;base64,%1\" width=\"%2\" height=\"%3\" alt=\"%4\" style=\"vertical-align: bottom\">")
                             .arg(QString::fromLatin1(png.toBase64()))
                             .arg(width)
                             .arg(height)
                             .arg(moves.toHtmlEscaped());
    if (cache.size() > 256)
        cache.clear();
    cache.insert(key, html);
    return html;
}

// the contrast of two colours, from 1 to 21, as the Web Content Accessibility Guidelines count it
double contrast(const QColor &a, const QColor &b)
{
    const auto luminance = [](const QColor &c) {
        const auto linear = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * linear(c.redF()) + 0.7152 * linear(c.greenF()) + 0.0722 * linear(c.blueF());
    };
    const double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

} // namespace

QColor readable(const QColor &color, const QColor &background, const QColor &text)
{
    for (int step = 0; step <= 20; ++step) {
        const auto channel = [step](int from, int to) { return from + (to - from) * step / 20; };
        const QColor mixed(channel(color.red(), text.red()), channel(color.green(), text.green()), channel(color.blue(), text.blue()));
        if (contrast(mixed, background) >= 4.5)
            return mixed;
    }
    return text;
}

QString markMove(const QString &move, std::optional<Label> label)
{
    return moveStart + (label ? QString(QChar(char16_t(labelBase + int(*label)))) : QString()) + move + moveEnd;
}

QString markLabel(Label label, const QString &word)
{
    return QString(labelStart) + QChar(char16_t(labelBase + int(label))) + word + labelEnd;
}

QString richText(const QString &marked, const TextLook &look)
{
    QString html, plain;
    const auto flush = [&] {
        html += plain.toHtmlEscaped().replace('\n', QStringLiteral("<br>"));
        plain.clear();
    };
    for (qsizetype i = 0; i < marked.size(); ++i) {
        if (marked[i] == moveStart) {
            flush();
            const qsizetype end = marked.indexOf(moveEnd, i);
            // the number with its move, in its label's colour
            const std::optional<Label> label = markedLabel(marked[i + 1]);
            const qsizetype from = label ? i + 2 : i + 1;
            const QString move = marked.mid(from, end - from).replace(' ', QChar(0xa0));
            const QColor ink = label ? readable(labelColor(*label), look.background, look.text) : look.text;
            QFont bold = look.font;
            bold.setBold(true);
            if (look.pieceIcons && hasPiece(move))
                html += movesImage(move, bold, ink, look.ratio);
            else if (label)
                html += QStringLiteral("<b><span style=\"color: %1\">%2</span></b>").arg(ink.name(), move.toHtmlEscaped());
            else
                html += QStringLiteral("<b>%1</b>").arg(move.toHtmlEscaped());
            i = end;
        } else if (marked[i] == labelStart) {
            flush();
            const Label label = *markedLabel(marked[i + 1]);
            const qsizetype end = marked.indexOf(labelEnd, i);
            html += QStringLiteral("<span style=\"color: %1\">%2</span>")
                        .arg(readable(labelColor(label), look.background, look.text).name(), marked.mid(i + 2, end - i - 2).toHtmlEscaped());
            i = end;
        } else {
            plain += marked[i];
        }
    }
    flush();
    return html;
}

QString movesText(const QString &moves, const TextLook &look)
{
    return look.pieceIcons && hasPiece(moves) ? movesImage(moves, look.font, look.text, look.ratio) : moves.toHtmlEscaped();
}

int movesWidth(const QString &moves, const TextLook &look)
{
    return look.pieceIcons && hasPiece(moves) ? int(std::ceil(drawPieceText(nullptr, look.font, moves, 0, {}, 0, lineHeight(look.font))))
                                              : QFontMetrics(look.font).horizontalAdvance(moves);
}
