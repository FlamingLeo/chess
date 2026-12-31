#include "helpwindow.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QListWidget>
#include <QTextBrowser>
#include <QUrl>

const std::vector<HelpPage> &helpPages()
{
    static const std::vector<HelpPage> pages = {
        {"getting-started.md", QT_TRANSLATE_NOOP("Help", "Getting started")},
        {"playing.md", QT_TRANSLATE_NOOP("Help", "Playing")},
        {"puzzles.md", QT_TRANSLATE_NOOP("Help", "Puzzles")},
        {"study.md", QT_TRANSLATE_NOOP("Help", "Study")},
        {"reviewing.md", QT_TRANSLATE_NOOP("Help", "Reviewing")},
        {"analysis.md", QT_TRANSLATE_NOOP("Help", "Analysis board")},
        {"insights.md", QT_TRANSLATE_NOOP("Help", "Insights")},
        {"settings.md", QT_TRANSLATE_NOOP("Help", "Settings")},
    };
    return pages;
}

HelpWindow::HelpWindow(QWidget *parent) : QDialog(parent)
{
    setObjectName("helpWindow");
    setWindowTitle(tr("Help"));

    // the pages
    topics_ = new QListWidget;
    topics_->setObjectName("helpTopics");
    for (const HelpPage &p : helpPages())
        topics_->addItem(QCoreApplication::translate("Help", p.title));
    topics_->setFixedWidth(topics_->sizeHintForColumn(0) + 2 * topics_->frameWidth() + 16);

    // the shown page
    page_ = new QTextBrowser;
    page_->setObjectName("helpPage");
    page_->setOpenExternalLinks(true);
    page_->document()->setIndentWidth(2 * page_->fontMetrics().horizontalAdvance('M'));

    auto *layout = new QHBoxLayout(this);
    layout->addWidget(topics_);
    layout->addWidget(page_, 1);
    resize(820, 640);

    connect(topics_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0 && page() != helpPages()[size_t(row)].file)
            showPage(helpPages()[size_t(row)].file);
    });
    // a link followed selects its page
    connect(page_, &QTextBrowser::sourceChanged, this, [this](const QUrl &url) {
        for (size_t i = 0; i < helpPages().size(); ++i)
            if (url.fileName() == helpPages()[i].file)
                topics_->setCurrentRow(int(i));
    });
}

void HelpWindow::showPage(const QString &file)
{
    page_->setSource(QUrl("qrc:/help/" + file), QTextDocument::MarkdownResource);
}

QString HelpWindow::page() const
{
    return page_->source().fileName();
}
