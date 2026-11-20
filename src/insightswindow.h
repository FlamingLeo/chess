#pragma once

#include <QDialog>
#include <vector>

#include "history.h"

class QCheckBox;
class QLabel;
class QPushButton;
class QTableWidget;

// One number per game, oldest on the left: a dot for each, joined by a line, between `low` and `high`, with grid
// lines every `step` and their values. Without values it shows a text instead.
class TrendChart : public QWidget {
    Q_OBJECT

public:
    explicit TrendChart(const QString &emptyText, QWidget *parent = nullptr);

    void setValues(std::vector<double> values, double low, double high, double step);
    const std::vector<double> &values() const { return values_; }
    double low() const { return low_; }
    double high() const { return high_; }

    QSize sizeHint() const override { return {420, 170}; }
    QSize minimumSizeHint() const override { return {200, 110}; }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString emptyText_;
    std::vector<double> values_;
    double low_ = 0;
    double high_ = 100;
    double step_ = 25;
};

// The insights over the kept games, and the setting that keeps them ("keepGames"): the user's accuracy and estimated
// rating in each reviewed game; results by colour and by opening; mistakes by game phase and in time trouble; the
// kept games, each opened with a double-click.
class InsightsWindow : public QDialog {
    Q_OBJECT

public:
    explicit InsightsWindow(const chess::OpeningBook &book, QWidget *parent = nullptr);

    // reads the kept games again and shows them
    void reload();

signals:
    // a kept game double-clicked, by its file
    void gameChosen(const QString &path);

private:
    void deleteClicked();

    const chess::OpeningBook &book_;
    std::vector<KeptFile> games_;
    QCheckBox *keep_;
    QPushButton *delete_;
    QLabel *info_;
    TrendChart *accuracy_;
    TrendChart *rating_;
    QTableWidget *colours_;
    QTableWidget *openings_;
    QTableWidget *phases_;
    QTableWidget *trouble_;
    QTableWidget *list_;
};
