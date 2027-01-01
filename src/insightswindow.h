#pragma once

#include <QDialog>
#include <optional>
#include <vector>

#include "history.h"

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

// The insights over the kept games (kept while the setting "keepGames" is on): the user's accuracy and estimated
// rating in each reviewed game; results by colour and by opening; mistakes by game phase, with puzzles of the phase
// with the most, and in time trouble; how often each finding of the reviews' summaries came up, with practice for the
// most frequent problem; the kept games, each opened with a double-click.
class InsightsWindow : public QDialog {
    Q_OBJECT

public:
    explicit InsightsWindow(const chess::OpeningBook &book, QWidget *parent = nullptr);

    // reads the kept games again and shows them
    void reload();
    // a finding's name, as the review's summary and the Summary tab show it
    static QString findingName(const chess::Finding &finding);

signals:
    // a kept game double-clicked, by its file
    void gameChosen(const QString &path);
    // puzzles of a phase asked for: 0 the opening, 1 the middlegame, 2 the endgame
    void phasePuzzles(int phase);
    // practice asked for a problem of the summaries
    void practise(const chess::Finding &finding);

private:
    void deleteClicked();

    const chess::OpeningBook &book_;
    std::vector<KeptFile> games_;
    QPushButton *delete_;
    QLabel *info_;
    TrendChart *accuracy_;
    QTableWidget *colours_;
    QTableWidget *openings_;
    QTableWidget *phases_;
    QPushButton *practisePhase_;
    int weakestPhase_ = -1; // the phase with the most mistakes, misses and blunders per move, if any
    QTableWidget *trouble_;
    QLabel *summaryInfo_;
    QTableWidget *good_;
    QTableWidget *work_;
    QPushButton *practiseFinding_;
    std::optional<chess::Finding> practised_; // the most frequent problem that has practice, if any
    QTableWidget *list_;
};
