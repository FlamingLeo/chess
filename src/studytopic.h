#pragma once

#include <QComboBox>
#include <QLabel>
#include <QObject>
#include <QResizeEvent>
#include <QStringList>
#include <QStyleOptionComboBox>
#include <QStylePainter>

#include "board.h"
#include "sounds.h"

class QFrame;
class QGroupBox;
class QWidget;

// What the status card shows: a colour for what is happening, a mark ("✓", "×", "½", "!" or "i") or else the king
// of the side it is about, a bold title and the lines under it.
enum class StatusTone { Neutral, Good, Busy, Bad, Draw };
struct StatusText {
    QString title;
    QStringList details = {};
    StatusTone tone = StatusTone::Neutral;
    QString mark = {};
    chess::Color king = chess::White;
};

// A label for a topic's notes, its words wrapped: at least as high as its text at its width, so that a low window
// never cuts the text.
class NoteLabel : public QLabel {
public:
    using QLabel::QLabel;
    QSize minimumSizeHint() const override { return {0, heightForWidth(width())}; }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        if (event->size().width() != event->oldSize().width())
            updateGeometry();
    }
};

// A list box for names with counts in brackets, such as "Fork (1 of 4)": where the current item's text is too wide for
// the closed box, the name is shortened with "…" and the bracketed part stays whole.
class CountChoice : public QComboBox {
public:
    using QComboBox::QComboBox;
    // the text the closed box shows of the current item
    QString shownText() const
    {
        QStyleOptionComboBox option;
        initStyleOption(&option);
        return fitted(option);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QStylePainter painter(this);
        painter.setPen(palette().color(QPalette::Text));
        QStyleOptionComboBox option;
        initStyleOption(&option);
        painter.drawComplexControl(QStyle::CC_ComboBox, option);
        option.currentText = fitted(option);
        painter.drawControl(QStyle::CE_ComboBoxLabel, option);
    }

private:
    QString fitted(const QStyleOptionComboBox &option) const
    {
        // room beside the icon, as the style draws the label
        const int room = style()->subControlRect(QStyle::CC_ComboBox, &option, QStyle::SC_ComboBoxEditField, this).width() - 2
                         - (option.currentIcon.isNull() ? 0 : option.iconSize.width() + 4);
        const QString &text = option.currentText;
        const QFontMetrics metrics = fontMetrics();
        if (metrics.horizontalAdvance(text) <= room)
            return text;
        const qsizetype cut = text.endsWith(')') ? text.lastIndexOf(QStringLiteral(" (")) : -1;
        if (cut < 0)
            return metrics.elidedText(text, Qt::ElideRight, room);
        const QString counts = text.mid(cut);
        return metrics.elidedText(text.left(cut), Qt::ElideRight, room - metrics.horizontalAdvance(counts)) + counts;
    }
};

// A topic of the Study mode besides the openings, such as the coordinates: its boxes in the side panel, and the board
// while it is chosen. The main window shows the boxes and the topic's status, styles the notes section as the other
// modes' sections, shows its buttons with the property "accent" in the highlight colour, makes its labels with the
// property "rowLabel" as wide as the label of the Topic list, and plays its sounds.
class StudyTopic : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    virtual QString name() const = 0;        // in the Topic list
    virtual QString chooseTitle() const = 0; // of the box with the Topic list, e.g. "Choose a drill"
    virtual QGroupBox *exerciseBox() const = 0; // over the box with the Topic list
    virtual QFrame *notesSection() const = 0;   // first in the exercise box, as high as its text
    virtual QWidget *chooser() const = 0;       // in the box with the Topic list, under it, as high as the openings'
    // under the status card, in the room over the boxes, which it takes where its vertical policy is Expanding; none
    // by default
    virtual QWidget *sheet() const { return nullptr; }
    // Chosen: the board is the topic's until stop(), which leaves it as it was before.
    virtual void start() = 0;
    virtual void stop() = 0;
    virtual StatusText status() const = 0;
    // What Settings > Reset progress… deletes of the topic, e.g. "Coordinates: the best scores", and deleting it.
    virtual QString progress() const = 0;
    virtual void forgetProgress() = 0;
    // A label for notes with moves, which the main window fills with notes() as it shows the notes of the openings;
    // none where the topic fills its notes itself. The notes are marked as in movetext.h.
    virtual QLabel *notesLabel() const { return nullptr; }
    virtual QString notes() const { return {}; }

signals:
    void changed();
    void sound(Sound sound);
};
