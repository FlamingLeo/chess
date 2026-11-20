#include "insightswindow.h"

#include <QCheckBox>
#include <QDir>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

using namespace chess;

namespace {

// a table that only shows, its first column taking the room left
QTableWidget *table(const char *name, const QStringList &headers)
{
    auto *t = new QTableWidget(0, int(headers.size()));
    t->setObjectName(name);
    t->setHorizontalHeaderLabels(headers);
    t->verticalHeader()->hide();
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    t->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    return t;
}

// rows of texts, the first `textColumns` columns left-aligned and the others right-aligned
void fill(QTableWidget *t, const std::vector<QStringList> &rows, int textColumns = 1)
{
    t->setRowCount(int(rows.size()));
    for (int r = 0; r < int(rows.size()); ++r)
        for (int c = 0; c < int(rows[r].size()); ++c) {
            auto *item = new QTableWidgetItem(rows[r][c]);
            item->setTextAlignment(Qt::AlignVCenter | (c < textColumns ? Qt::AlignLeft : Qt::AlignRight));
            t->setItem(r, c, item);
        }
}

// a table of a few rows as high as they are, without scrolling
void fitRows(QTableWidget *t)
{
    t->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    t->setFixedHeight(t->horizontalHeader()->sizeHint().height() + t->verticalHeader()->length() + 2 * t->frameWidth());
}

QString percent(double value, int decimals = 0)
{
    return QString::number(value, 'f', decimals) + '%';
}

QStringList results(const QString &name, const Results &r)
{
    return {name, QString::number(r.games), QString::number(r.wins), QString::number(r.draws), QString::number(r.losses),
            r.games ? percent(r.score()) : QString()};
}

QLabel *heading(const QString &text)
{
    auto *label = new QLabel(text);
    label->setWordWrap(true);
    QFont font = label->font();
    font.setBold(true);
    label->setFont(font);
    return label;
}

} // namespace

TrendChart::TrendChart(const QString &emptyText, QWidget *parent)
    : QWidget(parent),
      emptyText_(emptyText)
{
}

void TrendChart::setValues(std::vector<double> values, double low, double high, double step)
{
    values_ = std::move(values);
    low_ = low;
    high_ = high;
    step_ = step;
    update();
}

void TrendChart::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), palette().color(QPalette::Base));
    p.setPen(palette().color(QPalette::Mid));
    p.drawRect(rect().adjusted(0, 0, -1, -1));
    if (values_.empty()) {
        p.setPen(palette().color(QPalette::PlaceholderText));
        p.drawText(rect().adjusted(8, 8, -8, -8), Qt::AlignCenter | Qt::TextWordWrap, emptyText_);
        return;
    }
    // the grid lines and their values on the left
    const QFontMetrics metrics = fontMetrics();
    const int labelWidth = std::max(metrics.horizontalAdvance(QString::number(high_)), metrics.horizontalAdvance(QString::number(low_)));
    const QRectF plot = QRectF(rect()).adjusted(labelWidth + 14, metrics.height() / 2.0 + 6, -14, -metrics.height() / 2.0 - 6);
    const auto y = [&](double value) { return plot.bottom() - (value - low_) / (high_ - low_) * plot.height(); };
    for (double value = low_; value <= high_ + step_ / 2; value += step_) {
        p.setPen(QPen(QColor(128, 128, 128, 120), 1, Qt::DashLine));
        p.drawLine(QPointF(plot.left(), y(value)), QPointF(plot.right(), y(value)));
        p.setPen(palette().color(QPalette::Text));
        p.drawText(QRectF(4, y(value) - metrics.height(), labelWidth + 4, 2 * metrics.height()), Qt::AlignRight | Qt::AlignVCenter,
                   QString::number(value));
    }
    // the values, oldest on the left
    const int n = int(values_.size());
    const auto x = [&](int i) { return n == 1 ? plot.center().x() : plot.left() + plot.width() * i / (n - 1); };
    QPolygonF line;
    for (int i = 0; i < n; ++i)
        line << QPointF(x(i), y(std::clamp(values_[size_t(i)], low_, high_)));
    p.setRenderHint(QPainter::Antialiasing);
    const QColor colour = palette().color(QPalette::Highlight);
    p.setPen(QPen(colour, 2));
    p.drawPolyline(line);
    p.setBrush(colour);
    p.setPen(QPen(palette().color(QPalette::Base), 1));
    for (const QPointF &point : line)
        p.drawEllipse(point, 3.5, 3.5);
}

InsightsWindow::InsightsWindow(const OpeningBook &book, QWidget *parent)
    : QDialog(parent),
      book_(book)
{
    setWindowTitle(tr("Insights"));

    keep_ = new QCheckBox(tr("Keep finished games"));
    keep_->setObjectName("keepGames");
    keep_->setToolTip(tr("Keep each game you finish against the bot or Maia-3, with a move of yours after any book moves of a drill, "
                         "and its review once you review it, in %1")
                          .arg(QDir::toNativeSeparators(historyFolder())));
    connect(keep_, &QCheckBox::toggled, this, [this](bool on) {
        QSettings().setValue("keepGames", on);
        reload();
    });
    delete_ = new QPushButton(tr("Delete kept games…"));
    delete_->setObjectName("deleteKept");
    connect(delete_, &QPushButton::clicked, this, &InsightsWindow::deleteClicked);
    info_ = new QLabel;
    info_->setObjectName("historyInfo");
    info_->setWordWrap(true);

    accuracy_ = new TrendChart(tr("No reviewed games yet."));
    accuracy_->setObjectName("accuracyChart");
    rating_ = new TrendChart(tr("No estimates yet: they need Maia-3 and at least %1 of your moves in a game.").arg(ratingMinMoves));
    rating_->setObjectName("ratingChart");
    auto *progress = new QWidget;
    auto *progressLayout = new QVBoxLayout(progress);
    progressLayout->addWidget(heading(tr("Your accuracy in each reviewed game, oldest first")));
    progressLayout->addWidget(accuracy_, 1);
    progressLayout->addWidget(heading(tr("Your rating in each reviewed game, as Maia-3 estimates it")));
    progressLayout->addWidget(rating_, 1);

    const QStringList resultColumns = {tr("Games"), tr("Won"), tr("Drawn"), tr("Lost"), tr("Score")};
    colours_ = table("resultsByColour", QStringList{tr("Colour")} + resultColumns);
    openings_ = table("resultsByOpening", QStringList{tr("Opening"), tr("Colour")} + resultColumns);
    auto *results = new QWidget;
    auto *resultsLayout = new QVBoxLayout(results);
    resultsLayout->addWidget(heading(tr("By colour")));
    resultsLayout->addWidget(colours_);
    resultsLayout->addWidget(heading(tr("By opening, the last one named in each game, without its variation")));
    resultsLayout->addWidget(openings_, 1);

    phases_ = table("mistakesByPhase", {tr("Phase"), tr("Your moves"), tr("Accuracy"), tr("Inaccuracies"), tr("Mistakes"), tr("Misses"), tr("Blunders")});
    trouble_ = table("timeTrouble", {tr("Time left"), tr("Your moves"), tr("Blunders"), tr("Blunder rate")});
    auto *mistakes = new QWidget;
    auto *mistakesLayout = new QVBoxLayout(mistakes);
    mistakesLayout->addWidget(heading(tr("By game phase, in the reviewed games")));
    mistakesLayout->addWidget(phases_);
    mistakesLayout->addWidget(heading(tr("In time trouble, in the reviewed games with a clock: less than %1% of your time left after the "
                                         "move, counting the starting time and 40 increments, as lichess does")
                                          .arg(timeTroublePercent)));
    mistakesLayout->addWidget(trouble_);
    mistakesLayout->addStretch(1);

    list_ = table("keptGames", {tr("Played"), tr("Opponent"), tr("Colour"), tr("Result"), tr("Opening"), tr("Moves"), tr("Accuracy")});
    list_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    list_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    list_->setToolTip(tr("Double-click a game to open it, then review it to add it to the insights"));
    connect(list_, &QTableWidget::cellDoubleClicked, this, [this](int row) { emit gameChosen(list_->item(row, 0)->data(Qt::UserRole).toString()); });

    auto *tabs = new QTabWidget;
    tabs->setObjectName("insightsTabs");
    tabs->addTab(progress, tr("Progress"));
    tabs->addTab(results, tr("Results"));
    tabs->addTab(mistakes, tr("Mistakes"));
    tabs->addTab(list_, tr("Games"));

    auto *top = new QHBoxLayout;
    top->addWidget(keep_);
    top->addStretch(1);
    top->addWidget(delete_);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(top);
    layout->addWidget(info_);
    layout->addWidget(tabs, 1);
    resize(760, 600);
    reload();
}

void InsightsWindow::reload()
{
    games_ = readHistory(historyFolder());
    std::vector<KeptGame> games;
    for (const KeptFile &file : games_)
        games.push_back(file.game);
    const int reviewed = int(std::count_if(games.begin(), games.end(), [](const KeptGame &g) { return g.reviewed(); }));
    const bool keeping = QSettings().value("keepGames", false).toBool();
    {
        const QSignalBlocker blocker(keep_);
        keep_->setChecked(keeping);
    }
    QString info;
    if (games.empty())
        info = keeping ? tr("No games kept yet. Each game you finish against the bot or Maia-3 is kept here, with its review once you "
                            "review it.")
                       : tr("Finished games are not kept. Turn on Keep finished games to keep each game you finish against the bot or "
                            "Maia-3 here, with its review once you review it.");
    else
        info = (games.size() == 1 ? tr("1 game kept, %1 reviewed.").arg(reviewed) : tr("%1 games kept, %2 reviewed.").arg(games.size()).arg(reviewed)) +
               ' ' +
               tr("Accuracy, mistakes and time trouble come from the reviewed games: review a game when it ends, or double-click it "
                  "under Games to open it and review it.") +
               (keeping ? QString() : ' ' + tr("Keeping is off, so new games are not kept."));
    info_->setText(info);
    delete_->setEnabled(!QDir(historyFolder()).entryList({"*.json"}, QDir::Files).isEmpty());

    // accuracy and rating over time
    std::vector<double> accuracies, ratings;
    const std::vector<GamePoint> points = trend(games);
    for (const GamePoint &point : points) {
        if (point.accuracy)
            accuracies.push_back(*point.accuracy);
        if (point.rating)
            ratings.push_back(*point.rating);
    }
    accuracy_->setValues(accuracies, 0, 100, 25);
    if (ratings.empty()) {
        rating_->setValues({}, 0, 1, 1);
    } else {
        const auto [least, most] = std::minmax_element(ratings.begin(), ratings.end());
        const double low = std::floor((*least - 50) / 100) * 100, high = std::ceil((*most + 50) / 100) * 100;
        rating_->setValues(ratings, low, high, 100 * std::max(1.0, std::ceil((high - low) / 400)));
    }

    // results
    const auto byColour = resultsByColour(games);
    fill(colours_, {results(tr("White"), byColour[White]), results(tr("Black"), byColour[Black])});
    fitRows(colours_);
    std::vector<QStringList> rows;
    for (const OpeningResults &opening : resultsByOpening(games, book_)) {
        QStringList row = results(opening.opening.empty() ? tr("No opening name") : QString::fromStdString(opening.opening), opening.results);
        row.insert(1, opening.colour == White ? tr("White") : tr("Black"));
        rows.push_back(row);
    }
    fill(openings_, rows, 2);

    // mistakes
    const auto phases = mistakesByPhase(games);
    const QString phaseNames[] = {tr("Opening"), tr("Middlegame"), tr("Endgame")};
    rows.clear();
    for (size_t k = 0; k < phases.size(); ++k) {
        const PhaseMistakes &phase = phases[k];
        rows.push_back({phaseNames[k], QString::number(phase.moves), phase.accuracy ? QString::number(*phase.accuracy, 'f', 1) : QString(),
                        QString::number(phase.inaccuracies), QString::number(phase.mistakes), QString::number(phase.misses),
                        QString::number(phase.blunders)});
    }
    fill(phases_, rows);
    fitRows(phases_);
    const auto trouble = timeTrouble(games);
    const QString troubleNames[] = {tr("Under %1%").arg(timeTroublePercent), tr("%1% or more").arg(timeTroublePercent)};
    rows.clear();
    for (size_t k = 0; k < trouble.size(); ++k)
        rows.push_back({troubleNames[k], QString::number(trouble[k].moves), QString::number(trouble[k].blunders),
                        trouble[k].moves ? percent(100.0 * trouble[k].blunders / trouble[k].moves, 1) : QString()});
    fill(trouble_, rows);
    fitRows(trouble_);

    // the games, newest first
    rows.clear();
    for (size_t i = games.size(); i-- > 0;) {
        const KeptGame &game = games[i];
        const QString result = game.score == 1 ? tr("Won") : game.score == 0 ? tr("Lost") : tr("Drawn");
        rows.push_back({QString::fromStdString(game.played), QString::fromStdString(game.opponent), game.user == White ? tr("White") : tr("Black"),
                        result, QString::fromStdString(gameOpening(game, book_)), QString::number((game.moves.size() + 1) / 2),
                        points[i].accuracy ? QString::number(*points[i].accuracy, 'f', 1) : tr("Not reviewed")});
    }
    fill(list_, rows, 5);
    for (int row = 0; row < list_->rowCount(); ++row)
        list_->item(row, 0)->setData(Qt::UserRole, games_[games_.size() - 1 - size_t(row)].path);
}

void InsightsWindow::deleteClicked()
{
    const QDir folder(historyFolder());
    const QStringList files = folder.entryList({"*.json"}, QDir::Files);
    const QString question = files.size() == 1 ? tr("Delete the kept game? This cannot be undone.")
                                                : tr("Delete the %1 kept games? This cannot be undone.").arg(files.size());
    if (QMessageBox::question(this, tr("Delete kept games"), question) != QMessageBox::Yes)
        return;
    for (const QString &name : files)
        QFile::remove(folder.filePath(name));
    reload();
}
