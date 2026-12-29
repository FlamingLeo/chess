#pragma once

#include <QObject>
#include <QStringList>

#include "board.h"
#include "sounds.h"

class QFrame;
class QGroupBox;
class QLabel;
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
    virtual QFrame *notesSection() const = 0;   // in the exercise box
    virtual QWidget *chooser() const = 0;       // in the box with the Topic list, under it
    // Chosen: the board is the topic's until stop(), which leaves it as it was before.
    virtual void start() = 0;
    virtual void stop() = 0;
    virtual StatusText status() const = 0;
    // A label for notes with moves, which the main window fills with notes() as it shows the notes of the openings;
    // none where the topic fills its notes itself. The notes are marked as in movetext.h.
    virtual QLabel *notesLabel() const { return nullptr; }
    virtual QString notes() const { return {}; }

signals:
    void changed();
    void sound(Sound sound);
};
