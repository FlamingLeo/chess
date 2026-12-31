#pragma once

#include <QDialog>
#include <vector>

class QListWidget;
class QTextBrowser;

// a help page: its file in :/help and its title in the Help menu and the window's list
struct HelpPage {
    const char *file;
    const char *title;
};
const std::vector<HelpPage> &helpPages();

// The Help window: the list of pages beside the shown page. Links to other pages open them in the window, web links
// open in the browser.
class HelpWindow : public QDialog {
    Q_OBJECT

public:
    explicit HelpWindow(QWidget *parent = nullptr);

    // Shows the page in `file`, e.g. "playing.md".
    void showPage(const QString &file);
    // the shown page's file
    QString page() const;

private:
    QListWidget *topics_;
    QTextBrowser *page_;
};
