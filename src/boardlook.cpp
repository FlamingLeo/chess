#include "boardlook.h"

#include <QColorDialog>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>
#include <algorithm>

#include "board.h"
#include "boardview.h"
#include "pieces.h"

using namespace chess;

namespace {

// a folder's or file's name as shown: its words capitalised, as "3D Wood" for 3d_wood
QString shownName(const QString &name)
{
    QStringList words = name.split('_', Qt::SkipEmptyParts);
    for (QString &word : words)
        word = word[0].isDigit() ? word.toUpper() : word[0].toUpper() + word.mid(1);
    return words.join(' ');
}

QPixmap newPixmap(QSize size, qreal ratio)
{
    QPixmap pixmap(size * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);
    return pixmap;
}

// a set's white knight on a light square beside its black knight on a dark one
QPixmap setPicture(const QString &set, int square, qreal ratio)
{
    QPixmap pixmap = newPixmap(QSize(2 * square, square), ratio);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    for (Color side : {White, Black}) {
        const QRectF place(side * square, 0, square, square);
        painter.fillRect(place, side == White ? BoardView::lightSquares() : BoardView::darkSquares());
        // a taller image as high as the square, in its middle
        const QImage image = pieceImage(set, makePiece(side, Knight));
        const qreal wide = image.height() > image.width() ? square * qreal(image.width()) / image.height() : square;
        painter.drawImage(QRectF(place.center().x() - wide / 2, 0, wide, square), image);
    }
    return pixmap;
}

// four by four squares: of the colours, or the image's top left quarter
QPixmap boardPicture(const QColor &light, const QColor &dark, const QString &image, int size, qreal ratio)
{
    QPixmap pixmap = newPixmap(QSize(size, size), ratio);
    QPainter painter(&pixmap);
    if (!image.isEmpty()) {
        const QImage source(QStringLiteral(":/boards/%1.webp").arg(image));
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(QRectF(0, 0, size, size), source.copy(0, 0, source.width() / 2, source.height() / 2));
        return pixmap;
    }
    const qreal square = size / 4.0;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            painter.fillRect(QRectF(x * square, y * square, square, square), (x + y) % 2 ? dark : light);
    return pixmap;
}

// a list of pictures with their names under them, in rows
QListWidget *pictureList(const char *name, QSize icon)
{
    auto *list = new QListWidget;
    list->setObjectName(name);
    list->setViewMode(QListView::IconMode);
    list->setMovement(QListView::Static);
    list->setResizeMode(QListView::Adjust);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setIconSize(icon);
    return list;
}

// rows as wide as the widest name, and about two and a half of them showing
void fitGrid(QListWidget *list)
{
    int wide = list->iconSize().width();
    for (int i = 0; i < list->count(); ++i)
        wide = std::max(wide, list->fontMetrics().horizontalAdvance(list->item(i)->text()));
    const QSize grid(wide + 16, list->iconSize().height() + list->fontMetrics().height() + 14);
    list->setGridSize(grid);
    list->setMinimumHeight(grid.height() * 5 / 2 + 2 * list->frameWidth());
}

// the picture as it is also while selected, which the name shows
QIcon untinted(const QPixmap &pixmap)
{
    QIcon icon(pixmap);
    icon.addPixmap(pixmap, QIcon::Selected);
    return icon;
}

void select(QListWidget *list, QListWidgetItem *item)
{
    list->clearSelection();
    if (!item)
        return;
    list->setCurrentItem(item);
    item->setSelected(true);
    list->scrollToItem(item);
}

void saveColors()
{
    QSettings saved;
    saved.remove("boardImage");
    saved.setValue("lightSquares", BoardView::lightSquares().name());
    saved.setValue("darkSquares", BoardView::darkSquares().name());
}

} // namespace

void loadBoardLook()
{
    QSettings saved;
    const QString set = saved.value("pieceSet").toString();
    setPieceSet(pieceSets().contains(set) ? set : QStringLiteral("neo"));
    const auto color = [&saved](const char *key, const QColor &otherwise) {
        const QString name = saved.value(key).toString();
        return QColor::isValidColor(name) ? QColor(name) : otherwise;
    };
    const BoardView::Colors &first = BoardView::colorPresets()[0];
    BoardView::setBoardColors(color("lightSquares", first.light), color("darkSquares", first.dark));
    if (const QString image = saved.value("boardImage").toString(); !image.isEmpty())
        BoardView::setBoardImage(image);
}

BoardLookDialog::BoardLookDialog(QWidget *parent) : QDialog(parent)
{
    setObjectName("boardLookDialog");
    setWindowTitle(tr("Board and pieces"));
    const qreal ratio = devicePixelRatioF();

    // the sets, then the presets and images
    sets_ = pictureList("pieceSets", QSize(72, 36));
    for (const QString &set : pieceSets()) {
        auto *item = new QListWidgetItem(untinted(setPicture(set, 36, ratio)), shownName(set), sets_);
        item->setData(Qt::UserRole, set);
    }
    fitGrid(sets_);
    boards_ = pictureList("boards", QSize(64, 64));
    for (const BoardView::Colors &preset : BoardView::colorPresets())
        new QListWidgetItem(untinted(boardPicture(preset.light, preset.dark, {}, 64, ratio)), QCoreApplication::translate("BoardView", preset.name), boards_);
    for (const QString &image : BoardView::boardImages()) {
        auto *item = new QListWidgetItem(untinted(boardPicture({}, {}, image, 64, ratio)), shownName(image), boards_);
        item->setData(Qt::UserRole, image);
    }
    fitGrid(boards_);

    // the colour buttons and Close
    const auto colorButton = [this](const char *name, const QString &text) {
        auto *button = new QPushButton(text);
        button->setObjectName(name);
        button->setIconSize(QSize(28, 16));
        return button;
    };
    light_ = colorButton("lightSquares", tr("Light squares"));
    dark_ = colorButton("darkSquares", tr("Dark squares"));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);

    auto *layout = new QVBoxLayout(this);
    const auto caption = [](const QString &text) {
        auto *label = new QLabel(text);
        QFont font = label->font();
        font.setBold(true);
        label->setFont(font);
        return label;
    };
    layout->addWidget(caption(tr("Pieces")));
    layout->addWidget(sets_, 1);
    layout->addSpacing(6);
    layout->addWidget(caption(tr("Board")));
    layout->addWidget(boards_, 1);
    auto *colors = new QHBoxLayout;
    colors->addWidget(light_);
    colors->addWidget(dark_);
    colors->addStretch(1);
    layout->addLayout(colors);
    layout->addWidget(buttons);
    resize(640, sizeHint().height());
    showChoices();

    connect(sets_, &QListWidget::itemSelectionChanged, this, [this] {
        const QList<QListWidgetItem *> chosen = sets_->selectedItems();
        if (chosen.isEmpty())
            return;
        const QString set = chosen[0]->data(Qt::UserRole).toString();
        setPieceSet(set);
        QSettings().setValue("pieceSet", set);
        emit changed();
    });
    connect(boards_, &QListWidget::itemSelectionChanged, this, [this] {
        const QList<QListWidgetItem *> chosen = boards_->selectedItems();
        if (chosen.isEmpty())
            return;
        if (const QString image = chosen[0]->data(Qt::UserRole).toString(); image.isEmpty()) {
            const BoardView::Colors &preset = BoardView::colorPresets()[boards_->row(chosen[0])];
            BoardView::setBoardColors(preset.light, preset.dark);
            saveColors();
        } else if (BoardView::setBoardImage(image)) {
            QSettings().setValue("boardImage", image);
        }
        showChoices();
        emit changed();
    });
    connect(light_, &QPushButton::clicked, this, [this] { chooseColor(true); });
    connect(dark_, &QPushButton::clicked, this, [this] { chooseColor(false); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
}

void BoardLookDialog::chooseColor(bool light)
{
    // Qt's own dialog, made without the platform's, which QColorDialog would otherwise make first and not use
    const bool noNative = QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QColorDialog dialog(light ? BoardView::lightSquares() : BoardView::darkSquares(), this);
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, noNative);
    dialog.setOptions(QColorDialog::DontUseNativeDialog);
    dialog.setWindowTitle(light ? tr("Light squares") : tr("Dark squares"));
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QColor chosen = dialog.selectedColor();
    BoardView::setBoardColors(light ? chosen : BoardView::lightSquares(), light ? BoardView::darkSquares() : chosen);
    saveColors();
    showChoices();
    emit changed();
}

void BoardLookDialog::showChoices()
{
    const QSignalBlocker blockSets(sets_), blockBoards(boards_);
    QListWidgetItem *set = nullptr, *board = nullptr;
    for (int i = 0; i < sets_->count(); ++i)
        if (sets_->item(i)->data(Qt::UserRole).toString() == pieceSet())
            set = sets_->item(i);
    select(sets_, set);
    const QString image = BoardView::boardImage();
    const std::vector<BoardView::Colors> &presets = BoardView::colorPresets();
    for (int i = 0; i < boards_->count(); ++i) {
        const QString itemImage = boards_->item(i)->data(Qt::UserRole).toString();
        if (image.isEmpty() ? i < int(presets.size()) && presets[i].light == BoardView::lightSquares() && presets[i].dark == BoardView::darkSquares()
                            : itemImage == image)
            board = boards_->item(i);
    }
    select(boards_, board);
    // the colours in swatches with a frame
    for (auto [button, color] : {std::pair{light_, BoardView::lightSquares()}, std::pair{dark_, BoardView::darkSquares()}}) {
        QPixmap swatch = newPixmap(button->iconSize(), devicePixelRatioF());
        QPainter painter(&swatch);
        painter.fillRect(QRectF(QPointF(0, 0), button->iconSize()), palette().color(QPalette::Mid));
        painter.fillRect(QRectF(QPointF(1, 1), button->iconSize() - QSize(2, 2)), color);
        painter.end();
        button->setIcon(QIcon(swatch));
    }
}
