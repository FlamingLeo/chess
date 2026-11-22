#include "checklist.h"

#include <QAbstractItemView>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QStyleOptionComboBox>
#include <QStylePainter>

void CheckDelegate::initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const
{
    QStyledItemDelegate::initStyleOption(option, index);
    // Fusion outlines the box a little darker than the window's colour
    const QColor text = option->palette.color(QPalette::Text), base = option->palette.color(QPalette::Base);
    option->palette.setColor(QPalette::Window, QColor((text.red() + base.red()) / 2, (text.green() + base.green()) / 2, (text.blue() + base.blue()) / 2));
}

CheckList::CheckList(const QString &anyText, const QString &countText, QWidget *parent)
    : QComboBox(parent), anyText_(anyText), countText_(countText)
{
    // a list below the box that scrolls past 20 rows, with the boxes to tick, not a menu over it
    setMaxVisibleItems(20);
    setStyleSheet(QStringLiteral("QComboBox { combobox-popup: 0; }"));
    setItemDelegate(new CheckDelegate(this));
    if (!anyText_.isEmpty()) {
        addItem(anyText_, QString());
        setTicked(0, true);
    }
    // clicks and Space tick an entry here before the list would close
    view()->installEventFilter(this);
    view()->viewport()->installEventFilter(this);
}

void CheckList::addEntry(const QString &text, const QString &data, const QString &toolTip)
{
    addItem(text, data);
    setItemData(count() - 1, toolTip, Qt::ToolTipRole);
    setTicked(count() - 1, false);
}

bool CheckList::isTicked(int row) const
{
    return itemData(row, Qt::CheckStateRole).toInt() == Qt::Checked;
}

void CheckList::setTicked(int row, bool on)
{
    setItemData(row, on ? Qt::Checked : Qt::Unchecked, Qt::CheckStateRole);
}

QStringList CheckList::ticked() const
{
    QStringList data;
    for (int row = anyText_.isEmpty() ? 0 : 1; row < count(); ++row)
        if (isTicked(row))
            data << itemData(row).toString();
    return data;
}

void CheckList::tick(const QStringList &data)
{
    const int first = anyText_.isEmpty() ? 0 : 1;
    bool any = false;
    for (int row = first; row < count(); ++row) {
        setTicked(row, data.contains(itemData(row).toString()));
        any = any || isTicked(row);
    }
    if (first > 0)
        setTicked(0, !any);
    tickedAtOpen_ = ticked();
    ticksChanged();
}

void CheckList::toggle(int row)
{
    if (row < 0 || row >= count())
        return;
    const bool hasAny = !anyText_.isEmpty();
    if (hasAny && row == 0) {
        for (int other = 1; other < count(); ++other)
            setTicked(other, false);
        setTicked(0, true);
    } else {
        setTicked(row, !isTicked(row));
        const bool others = !ticked().isEmpty();
        if (hasAny)
            setTicked(0, !others);
        else if (!others)
            setTicked(row, true);
    }
    ticksChanged();
}

QString CheckList::shownText() const
{
    QStringList names;
    for (int row = anyText_.isEmpty() ? 0 : 1; row < count(); ++row)
        if (isTicked(row))
            names << itemText(row);
    if (names.isEmpty())
        return anyText_;
    const QString joined = names.join(QStringLiteral(", "));
    QStyleOptionComboBox option;
    initStyleOption(&option);
    const int width = style()->subControlRect(QStyle::CC_ComboBox, &option, QStyle::SC_ComboBoxEditField, this).width();
    return names.size() == 1 || fontMetrics().horizontalAdvance(joined) <= width ? joined : countText_.arg(names.size());
}

// the tooltip lists the ticked entries, one a line
void CheckList::ticksChanged()
{
    QStringList names;
    for (int row = anyText_.isEmpty() ? 0 : 1; row < count(); ++row)
        if (isTicked(row))
            names << itemText(row);
    setToolTip(names.join('\n'));
    update();
}

void CheckList::showPopup()
{
    tickedAtOpen_ = ticked();
    QComboBox::showPopup();
}

void CheckList::hidePopup()
{
    QComboBox::hidePopup();
    if (ticked() == tickedAtOpen_)
        return;
    tickedAtOpen_ = ticked();
    emit changed();
}

bool CheckList::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == view()->viewport() && (event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::MouseButtonDblClick)) {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton)
            return false;
        if (event->type() == QEvent::MouseButtonRelease)
            toggle(view()->indexAt(mouse->position().toPoint()).row());
        return true;
    }
    if (watched == view() && event->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Space) {
        toggle(view()->currentIndex().row());
        return true;
    }
    return QComboBox::eventFilter(watched, event);
}

// the box shows the ticks, cut short with "…" where too long
void CheckList::paintEvent(QPaintEvent *)
{
    QStylePainter painter(this);
    QStyleOptionComboBox option;
    initStyleOption(&option);
    painter.drawComplexControl(QStyle::CC_ComboBox, option);
    const QRect field = style()->subControlRect(QStyle::CC_ComboBox, &option, QStyle::SC_ComboBoxEditField, this);
    option.currentText = fontMetrics().elidedText(shownText(), Qt::ElideRight, field.width());
    option.currentIcon = {};
    painter.drawControl(QStyle::CE_ComboBoxLabel, option);
}
