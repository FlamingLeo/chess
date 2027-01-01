#include "insightswindow.h"

#include <QDir>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>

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

// a table no higher than its rows, scrolling where the room is less
void capRows(QTableWidget *t)
{
    t->setMaximumHeight(t->horizontalHeader()->sizeHint().height() + t->verticalHeader()->length() + 2 * t->frameWidth());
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

    delete_ = new QPushButton(tr("Delete kept games…"));
    delete_->setObjectName("deleteKept");
    connect(delete_, &QPushButton::clicked, this, &InsightsWindow::deleteClicked);
    info_ = new QLabel;
    info_->setObjectName("historyInfo");
    info_->setWordWrap(true);

    accuracy_ = new TrendChart(tr("No reviewed games yet."));
    accuracy_->setObjectName("accuracyChart");
    auto *progress = new QWidget;
    auto *progressLayout = new QVBoxLayout(progress);
    progressLayout->addWidget(heading(tr("Accuracy per reviewed game")));
    progressLayout->addWidget(accuracy_, 1);

    const QStringList resultColumns = {tr("Games"), tr("Won"), tr("Drawn"), tr("Lost"), tr("Score")};
    colours_ = table("resultsByColour", QStringList{tr("Colour")} + resultColumns);
    openings_ = table("resultsByOpening", QStringList{tr("Opening"), tr("Colour")} + resultColumns);
    auto *results = new QWidget;
    auto *resultsLayout = new QVBoxLayout(results);
    resultsLayout->addWidget(heading(tr("By colour")));
    resultsLayout->addWidget(colours_);
    resultsLayout->addWidget(heading(tr("By opening")));
    resultsLayout->addWidget(openings_, 1);

    phases_ = table("mistakesByPhase", {tr("Phase"), tr("Your moves"), tr("Accuracy"), tr("Inaccuracies"), tr("Mistakes"), tr("Misses"), tr("Blunders")});
    trouble_ = table("timeTrouble", {tr("Time left"), tr("Your moves"), tr("Blunders"), tr("Blunder rate")});
    practisePhase_ = new QPushButton;
    practisePhase_->setObjectName("practisePhase");
    practisePhase_->setToolTip(tr("Puzzles from the phase of your reviewed games with the most mistakes, misses and blunders per move"));
    connect(practisePhase_, &QPushButton::clicked, this, [this] { emit phasePuzzles(weakestPhase_); });
    auto *mistakes = new QWidget;
    auto *mistakesLayout = new QVBoxLayout(mistakes);
    mistakesLayout->addWidget(heading(tr("By game phase")));
    mistakesLayout->addWidget(phases_);
    mistakesLayout->addWidget(practisePhase_, 0, Qt::AlignRight);
    mistakesLayout->addWidget(heading(tr("In time trouble: under %1% of your time left")
                                          .arg(timeTroublePercent)));
    mistakesLayout->addWidget(trouble_);
    mistakesLayout->addStretch(1);

    summaryInfo_ = new QLabel;
    summaryInfo_->setObjectName("summaryInfo");
    summaryInfo_->setWordWrap(true);
    good_ = table("goodCounts", {tr("Went well"), tr("Games")});
    work_ = table("workCounts", {tr("To work on"), tr("Games")});
    practiseFinding_ = new QPushButton;
    practiseFinding_->setObjectName("practiseFinding");
    practiseFinding_->setToolTip(tr("Practice for the problem in the most of your reviewed games"));
    connect(practiseFinding_, &QPushButton::clicked, this, [this] {
        if (practised_)
            emit practise(*practised_);
    });
    auto *summaries = new QWidget;
    auto *summariesLayout = new QVBoxLayout(summaries);
    summariesLayout->addWidget(summaryInfo_);
    summariesLayout->addWidget(good_, 1);
    summariesLayout->addWidget(work_, 1);
    summariesLayout->addWidget(practiseFinding_, 0, Qt::AlignRight);
    summariesLayout->addStretch(0);

    list_ = table("keptGames", {tr("Played"), tr("Opponent"), tr("Colour"), tr("Result"), tr("Opening"), tr("Moves"), tr("Accuracy")});
    list_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    list_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    list_->setToolTip(tr("Double-click a game to open it"));
    connect(list_, &QTableWidget::cellDoubleClicked, this, [this](int row) { emit gameChosen(list_->item(row, 0)->data(Qt::UserRole).toString()); });

    auto *kept = new QWidget;
    auto *keptLayout = new QVBoxLayout(kept);
    keptLayout->addWidget(list_, 1);
    keptLayout->addWidget(delete_, 0, Qt::AlignRight);

    auto *tabs = new QTabWidget;
    tabs->setObjectName("insightsTabs");
    tabs->addTab(progress, tr("Progress"));
    tabs->addTab(results, tr("Results"));
    tabs->addTab(mistakes, tr("Mistakes"));
    tabs->addTab(summaries, tr("Summary"));
    tabs->addTab(kept, tr("Games"));

    auto *layout = new QVBoxLayout(this);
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
    QString info;
    if (games.empty())
        info = keeping ? tr("No games kept yet.")
                       : tr("Games are not kept. Turn on Keep finished games in the Settings menu.");
    else
        info = (games.size() == 1 ? tr("1 game kept, %1 reviewed.").arg(reviewed) : tr("%1 games kept, %2 reviewed.").arg(games.size()).arg(reviewed)) +
               ' ' +
               tr("Accuracy and mistakes are counted in reviewed games only.") +
               (keeping ? QString() : ' ' + tr("New games are not kept."));
    info_->setText(info);
    delete_->setEnabled(!QDir(historyFolder()).entryList({"*.json"}, QDir::Files).isEmpty());

    // accuracy over time
    std::vector<double> accuracies;
    const std::vector<GamePoint> points = trend(games);
    for (const GamePoint &point : points)
        if (point.accuracy)
            accuracies.push_back(*point.accuracy);
    accuracy_->setValues(accuracies, 0, 100, 25);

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
    // puzzles of the phase with the most mistakes, misses and blunders per move
    weakestPhase_ = weakestPhase(phases);
    static const char *practiseNames[] = {QT_TR_NOOP("Practise opening puzzles"), QT_TR_NOOP("Practise middlegame puzzles"),
                                          QT_TR_NOOP("Practise endgame puzzles")};
    practisePhase_->setText(weakestPhase_ < 0 ? tr("Practise puzzles of a phase") : tr(practiseNames[weakestPhase_]));
    practisePhase_->setEnabled(weakestPhase_ >= 0);
    const auto trouble = timeTrouble(games);
    const QString troubleNames[] = {tr("Under %1%").arg(timeTroublePercent), tr("%1% or more").arg(timeTroublePercent)};
    rows.clear();
    for (size_t k = 0; k < trouble.size(); ++k)
        rows.push_back({troubleNames[k], QString::number(trouble[k].moves), QString::number(trouble[k].blunders),
                        trouble[k].moves ? percent(100.0 * trouble[k].blunders / trouble[k].moves, 1) : QString()});
    fill(trouble_, rows);
    fitRows(trouble_);

    // how often each finding of the summaries came up, with practice for the most frequent problem that has any
    const FindingCounts counts = findingCounts(games);
    if (reviewed == 0)
        summaryInfo_->setText(tr("No reviewed games yet."));
    else if (counts.games < reviewed)
        summaryInfo_->setText(tr("%1 of the %2 reviewed games have a summary. A game reviewed again gets one.").arg(counts.games).arg(reviewed));
    else
        summaryInfo_->setText(counts.games == 1 ? tr("Counted in 1 reviewed game.") : tr("Counted in %1 reviewed games.").arg(counts.games));
    for (auto [table, found] : {std::pair(good_, &counts.good), std::pair(work_, &counts.work)}) {
        rows.clear();
        for (const FindingCount &count : *found)
            rows.push_back({findingName(count.finding), QString::number(count.games)});
        fill(table, rows);
        capRows(table);
    }
    const auto practicable = std::find_if(counts.work.begin(), counts.work.end(), [](const FindingCount &c) { return c.finding.kind != Finding::Kind::TimeTrouble; });
    practised_ = practicable == counts.work.end() ? std::nullopt : std::optional(practicable->finding);
    practiseFinding_->setText(practised_ ? tr("Practise: %1").arg(findingName(*practised_)) : tr("Practise the most frequent problem"));
    practiseFinding_->setEnabled(practised_.has_value());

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

QString InsightsWindow::findingName(const Finding &finding)
{
    using Kind = Finding::Kind;
    switch (finding.kind) {
    case Kind::HangsPiece:
        return tr("Hanging pieces");
    case Kind::MissesMate:
        return tr("Missed mates");
    case Kind::MissesWin:
        switch (finding.motif) {
        case Motif::Fork:
            return tr("Forks");
        case Motif::Pin:
            return tr("Pins");
        case Motif::Skewer:
            return tr("Skewers");
        case Motif::HangingPiece:
            return tr("Free pieces");
        case Motif::None:
            break;
        }
        return tr("Tactics");
    case Kind::AllowsMate:
        return tr("Mate threats");
    case Kind::AllowsWin:
        return tr("Threats");
    case Kind::LeavesCourse:
        return tr("Opening line");
    case Kind::LetsSlip:
    case Kind::Converts:
        return tr("Converting");
    case Kind::TimeTrouble:
        return tr("Time");
    case Kind::WeakPhase:
    case Kind::StrongPhase: {
        const QString phases[] = {tr("Opening"), tr("Middlegame"), tr("Endgame")};
        return phases[std::clamp(finding.phase, 0, 2)];
    }
    case Kind::Saves:
        return tr("Defending");
    case Kind::StrongMoves:
        return tr("Strong moves");
    case Kind::FindsMate:
        return tr("Finding mate");
    case Kind::NoneHung:
        return tr("Safe pieces");
    }
    return {};
}
