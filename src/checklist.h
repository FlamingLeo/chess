#pragma once

#include <QComboBox>
#include <QStringList>
#include <QStyledItemDelegate>

// Draws the boxes to tick of a list's entries with an outline between the text's colour and the list's, so that an
// empty box shows on light and dark lists alike.
class CheckDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

protected:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override;
};

// A list box of entries with boxes to tick, which stays open while they are ticked and says it changed when it closes
// with other entries ticked. With an "any" text, the first entry stands for none ticked: ticking it clears the others,
// and it is ticked while none of them is. Without one, the last entry ticked stays ticked. The box shows the ticked
// entries' names, the "any" text for none, or how many are ticked where the names do not fit.
class CheckList : public QComboBox {
    Q_OBJECT

public:
    // `countText` says how many are ticked, as in "%1 themes"
    CheckList(const QString &anyText, const QString &countText, QWidget *parent = nullptr);
    // adds an entry, not ticked; `data` names it in ticked() and tick()
    void addEntry(const QString &text, const QString &data, const QString &toolTip);
    // the ticked entries' data, in their order, other than the "any" entry's
    QStringList ticked() const;
    // ticks the entries with these data and no others; the "any" entry if none of them
    void tick(const QStringList &data);
    // what the box shows
    QString shownText() const;

    void showPopup() override;
    void hidePopup() override;

signals:
    void changed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    bool isTicked(int row) const;
    void setTicked(int row, bool on);
    // as a click on the entry at `row`
    void toggle(int row);
    void ticksChanged();

    QString anyText_, countText_;
    QStringList tickedAtOpen_;
};
