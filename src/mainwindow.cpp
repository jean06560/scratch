#include "mainwindow.h"

#include <QApplication>
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPlainTextDocumentLayout>
#include <QRegularExpression>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QPalette>
#include <QShortcut>
#include <QStyle>
#include <QTextBlock>
#include <QVBoxLayout>

namespace {
constexpr int kBaseFontPoints = 11;
constexpr int kDocumentMargin = 26;
}

MainWindow::MainWindow(Store &store, Theme &theme, FilePicker &picker, QWidget *parent)
    : QWidget(parent), m_store(store), m_theme(theme), m_picker(picker) {
    setObjectName("root");
    setAttribute(Qt::WA_StyledBackground);
    setWindowTitle("Scratch");
    resize(900, 620);

    m_tabs = new TabBar(this);
    m_editor = new Editor(this);
    m_editor->setFrameShape(QFrame::NoFrame);
    m_editor->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    m_editor->setCursorWidth(2);
    // Parking place for the editor while a note is deleted: the store frees a
    // closed note's document, which the editor must not still be showing.
    m_blank = new QTextDocument(this);
    m_blank->setDocumentLayout(new QPlainTextDocumentLayout(m_blank));

    // Cursor position, or the size of the selection, small and out of the way
    // at the right end of the tab row.
    m_status = new QLabel(this);
    m_status->setObjectName("status");

    auto *top = new QHBoxLayout;
    top->setContentsMargins(0, 0, 0, 0);
    top->setSpacing(0);
    top->addWidget(m_tabs, 1);
    top->addWidget(m_status);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(top);
    layout->addWidget(m_editor, 1);

    // Overlays float over the editor so showing them never moves the text.
    m_notice = new QLabel(this);
    m_notice->setObjectName("notice");
    m_notice->hide();
    m_noticeTimer.setSingleShot(true);
    connect(&m_noticeTimer, &QTimer::timeout, m_notice, &QLabel::hide);

    // Basic find: case-insensitive, plain text, wraps around.
    m_find = new QLineEdit(this);
    m_find->setObjectName("find");
    m_find->setPlaceholderText(tr("Find"));
    m_find->setClearButtonEnabled(false);
    m_find->setFixedWidth(240);
    m_find->hide();
    connect(m_find, &QLineEdit::textChanged, this, [this] { findNext(false, true); });
    connect(m_find, &QLineEdit::returnPressed, this, [this] { findNext(); });
    m_find->installEventFilter(this);

    m_help = new QFrame(this);
    m_help->setObjectName("help");
    m_helpText = new QLabel(m_help);
    m_helpText->setTextFormat(Qt::RichText);
    auto *helpLayout = new QVBoxLayout(m_help);
    helpLayout->setContentsMargins(22, 18, 22, 18);
    helpLayout->addWidget(m_helpText);
    m_help->hide();

    connect(m_tabs, &QTabBar::currentChanged, this, [this](int index) {
        if (m_rebuilding)
            return;
        m_store.setCurrent(index);
        showCurrent();
    });
    connect(m_tabs, &QTabBar::tabCloseRequested, this, [this](int index) { closeTab(index); });
    connect(m_tabs, &QTabBar::tabMoved, this, [this](int from, int to) {
        m_store.move(from, to);
        m_store.setCurrent(m_tabs->currentIndex());
    });
    connect(m_tabs, &TabBar::newTabRequested, this, &MainWindow::newNote);
    connect(m_editor, &Editor::zoomRequested, this, &MainWindow::zoom);
    connect(m_editor, &QPlainTextEdit::cursorPositionChanged, this, [this] {
        if (Note *note = currentNote())
            note->cursor = m_editor->textCursor().position();
        updateStatus();
    });
    connect(m_editor, &QPlainTextEdit::selectionChanged, this, &MainWindow::updateStatus);
    connect(&m_store, &Store::noteChanged, this, [this](Note *note) { refreshTab(m_store.notes().indexOf(note)); });
    connect(&m_theme, &Theme::changed, this, &MainWindow::applyTheme);
    connect(&m_picker, &FilePicker::picked, this, &MainWindow::onPicked);
    connect(&m_picker, &FilePicker::canceled, this, [this] { m_pending.active = false; });
    connect(&m_picker, &FilePicker::failed, this, [this](const QString &error) {
        m_pending.active = false;
        notify(tr("File dialog unavailable: %1").arg(error), true);
    });

    const auto shortcut = [this](const QKeySequence &keys, auto handler) {
        connect(new QShortcut(keys, this), &QShortcut::activated, this, handler);
    };
    shortcut(QKeySequence("Ctrl+N"), [this] { newNote(); });
    shortcut(QKeySequence("Ctrl+W"), [this] { closeTab(m_tabs->currentIndex()); });
    shortcut(QKeySequence("Ctrl+Shift+W"), [this] { closeTab(m_tabs->currentIndex(), false); });
    shortcut(QKeySequence("Ctrl+Shift+T"), [this] { restoreNote(); });
    shortcut(QKeySequence("Ctrl+S"), [this] { save(); });
    shortcut(QKeySequence("Ctrl+Shift+S"), [this] { saveAs(); });
    shortcut(QKeySequence("Ctrl+O"), [this] { openDialog(); });
    shortcut(QKeySequence("Ctrl+Tab"), [this] { cycle(1); });
    shortcut(QKeySequence("Ctrl+Shift+Tab"), [this] { cycle(-1); });
    shortcut(QKeySequence("Ctrl+PgDown"), [this] { cycle(1); });
    shortcut(QKeySequence("Ctrl+PgUp"), [this] { cycle(-1); });
    shortcut(QKeySequence("Ctrl+="), [this] { zoom(1); });
    shortcut(QKeySequence("Ctrl++"), [this] { zoom(1); });
    shortcut(QKeySequence("Ctrl+-"), [this] { zoom(-1); });
    shortcut(QKeySequence("Ctrl+0"), [this] { zoom(-m_store.zoom()); });
    shortcut(QKeySequence("F1"), [this] { toggleHelp(); });
    shortcut(QKeySequence("Ctrl+Shift+M"), [this] { toggleFont(); });
    shortcut(QKeySequence("Ctrl+F"), [this] { openFind(); });
    shortcut(QKeySequence("F3"), [this] { findNext(); });
    shortcut(QKeySequence("Shift+F3"), [this] { findNext(true); });
    shortcut(QKeySequence("Ctrl+/"), [this] { toggleHelp(); });
    shortcut(QKeySequence("Esc"), [this] {
        m_help->hide();
        m_notice->hide();
        if (m_find->isVisible())
            closeFind();  // cursor goes back to the text
    });
    for (int i = 1; i <= 9; ++i)
        shortcut(QKeySequence(QString("Alt+%1").arg(i)), [this, i] {
            if (i - 1 < m_tabs->count())
                m_tabs->setCurrentIndex(i - 1);
        });

    applyTheme();
    buildHelp();
    rebuildTabs();
}

Note *MainWindow::currentNote() const {
    const int i = m_store.current();
    return i >= 0 && i < m_store.notes().size() ? m_store.notes().at(i) : nullptr;
}

QString MainWindow::notesFolder() const { return QDir::homePath() + "/Notes"; }

void MainWindow::applyTheme() {
    const Palette &p = m_theme.palette();
    const int r = m_theme.radius(), small = qMin(4, r);

    QPalette pal;
    pal.setColor(QPalette::Window, p.background);
    pal.setColor(QPalette::WindowText, p.foreground);
    pal.setColor(QPalette::Base, p.background);
    pal.setColor(QPalette::AlternateBase, p.darkBackground);
    pal.setColor(QPalette::Text, p.foreground);
    pal.setColor(QPalette::Button, p.darkBackground);
    pal.setColor(QPalette::ButtonText, p.foreground);
    pal.setColor(QPalette::Highlight, p.selection);
    pal.setColor(QPalette::HighlightedText, p.brightForeground);
    pal.setColor(QPalette::ToolTipBase, p.darkBackground);
    pal.setColor(QPalette::ToolTipText, p.foreground);
    pal.setColor(QPalette::PlaceholderText, p.muted);
    qApp->setPalette(pal);

    const QString family = uiFamily();

    const auto c = [](const QColor &color) { return color.name(); };
    qApp->setStyleSheet(QString(R"(
        #root { background: %bg; }
        QTabBar, QMenu, QToolTip, #notice, #help QLabel { font-family: "%family"; font-size: 10pt; }
        #status { font-family: "%family"; font-size: 9pt; }
        QPlainTextEdit { background: %bg; color: %fg; border: none;
            selection-background-color: %sel; selection-color: %bright; }
        QTabBar { background: %dark; border: none; }
        #status { background: %dark; color: %muted; padding: 0 14px; }
        QTabBar::tab { background: transparent; color: %darkfg; border: none;
            border-bottom: 2px solid transparent; padding: 7px 2px 6px 14px;
            min-width: 80px; max-width: 200px;
            border-top-left-radius: %small; border-top-right-radius: %small; }
        QTabBar::tab:hover { background: %lighter; color: %fg; }
        QTabBar::tab:selected { background: %bg; color: %bright; border-bottom: 2px solid %accent; }
        QTabBar QToolButton { background: %dark; border: none; }
        QScrollBar:vertical { background: transparent; width: 10px; margin: 0; }
        QScrollBar::handle:vertical { background: %sel; min-height: 32px; border-radius: %small; margin: 1px 2px; }
        QScrollBar::handle:vertical:hover { background: %muted; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }
        QMenu { background: %dark; color: %fg; border: 1px solid %sel; border-radius: %r; padding: 4px; }
        QMenu::item { padding: 5px 22px; border-radius: %small; }
        QMenu::item:selected { background: %sel; color: %bright; }
        QMenu::item:disabled { color: %muted; }
        QMenu::separator { height: 1px; background: %sel; margin: 4px 8px; }
        QToolTip { background: %dark; color: %fg; border: 1px solid %sel; padding: 3px 6px; }
        #find { background: %dark; color: %fg; border: 1px solid %sel; border-radius: %small; padding: 4px 8px;
            selection-background-color: %sel; selection-color: %bright; font-family: "%family"; font-size: 10pt; }
        #find[nomatch="true"] { color: %red; border-color: %red; }
        #notice { background: %dark; color: %fg; border: 1px solid %sel; border-radius: %r; padding: 7px 14px; }
        #notice[error="true"] { color: %red; border-color: %red; }
        #help { background: %dark; border: 1px solid %sel; border-radius: %r; }
        #help QLabel { background: transparent; color: %fg; }
    )")
        .replace("%family", family).replace("%bg", c(p.background)).replace("%darkfg", c(p.darkForeground))
        .replace("%dark", c(p.darkBackground)).replace("%lighter", c(p.lighterBackground))
        .replace("%bright", c(p.brightForeground)).replace("%fg", c(p.foreground))
        .replace("%sel", c(p.selection)).replace("%muted", c(p.muted))
        .replace("%accent", c(p.accent)).replace("%red", c(p.red))
        .replace("%small", QString::number(small) + "px").replace("%r", QString::number(r) + "px"));
    qApp->setStyle(qApp->style());  // re-polish so a rounding change reaches every widget

    m_tabs->setColors(p.darkForeground, p.brightForeground);
    m_editor->setGutterColors(p.muted, p.foreground);
    applyFont();
}

// The system UI font when proportional is on, read each time so a change of
// the desktop default applies live; otherwise the system monospace font.
QString MainWindow::uiFamily() const {
    return m_store.proportional() ? QFontDatabase::systemFont(QFontDatabase::GeneralFont).family()
                                  : m_theme.fontFamily();
}

void MainWindow::applyFont() {
    // The proportional choice is the system UI font, read each time so a
    // change of the desktop default applies without restarting.
    QFont font(uiFamily());
    font.setStyleHint(m_store.proportional() ? QFont::SansSerif : QFont::Monospace);
    font.setPointSizeF(qBound(6, kBaseFontPoints + m_store.zoom(), 40));
    m_editor->setFont(font);
    if (m_editor->document())
        prepare(m_editor->document());
    m_editor->refreshGutter();
}

// Font, tab stops and margin are per document, so each is set when it is shown.
void MainWindow::prepare(QTextDocument *doc) {
    const QFont font = m_editor->font();
    doc->setDefaultFont(font);
    QTextOption option = doc->defaultTextOption();
    option.setTabStopDistance(QFontMetricsF(font).horizontalAdvance(QLatin1Char(' ')) * 4);
    doc->setDefaultTextOption(option);
    doc->setDocumentMargin(kDocumentMargin);
}

void MainWindow::toggleFont() {
    m_store.setProportional(!m_store.proportional());
    applyTheme();  // tabs and status follow the editor font
    notify(m_store.proportional() ? tr("Proportional font") : tr("Monospace font"));
}

void MainWindow::openFind() {
    const QString selected = m_editor->textCursor().selectedText();
    if (!selected.isEmpty() && !selected.contains(QChar::ParagraphSeparator))
        m_find->setText(selected);
    m_find->show();
    placeOverlays();
    m_find->raise();
    m_find->setFocus();
    m_find->selectAll();
}

void MainWindow::closeFind() {
    m_find->hide();
    m_editor->setFocus();
}

// fromStart re-searches from the start of the current match, so typing more
// letters keeps the match you are on instead of jumping to the next one.
void MainWindow::findNext(bool backward, bool fromStart) {
    const QString text = m_find->text();
    if (text.isEmpty()) {
        m_find->setProperty("nomatch", false);
        m_find->style()->polish(m_find);
        return;
    }
    QTextCursor cursor = m_editor->textCursor();
    if (fromStart)
        cursor.setPosition(cursor.selectionStart());
    QTextDocument *doc = m_editor->document();
    QTextDocument::FindFlags flags = backward ? QTextDocument::FindBackward : QTextDocument::FindFlags();
    QTextCursor hit = doc->find(text, cursor, flags);
    if (hit.isNull()) {  // wrap around
        QTextCursor edge(doc);
        edge.movePosition(backward ? QTextCursor::End : QTextCursor::Start);
        hit = doc->find(text, edge, flags);
    }
    if (!hit.isNull())
        m_editor->setTextCursor(hit);
    m_find->setProperty("nomatch", hit.isNull());
    m_find->style()->polish(m_find);
}

void MainWindow::zoom(int steps) {
    const int target = qBound(6 - kBaseFontPoints, m_store.zoom() + steps, 40 - kBaseFontPoints);
    m_store.setZoom(target);
    applyFont();
}

void MainWindow::rebuildTabs() {
    m_rebuilding = true;
    m_tabs->clearHover();
    while (m_tabs->count() > 0)
        m_tabs->removeTab(0);
    for (int i = 0; i < m_store.notes().size(); ++i) {
        m_tabs->addTab(QString());
        m_tabs->installButton(i);
        refreshTab(i);
    }
    m_tabs->setCurrentIndex(m_store.current());
    m_rebuilding = false;
    showCurrent();
}

void MainWindow::refreshTab(int index) {
    if (index < 0 || index >= m_tabs->count())
        return;
    const Note *note = m_store.notes().at(index);
    const QString title = note->title();
    // A lone & would be read as a mnemonic and underline the next letter.
    QString text = title.isEmpty() ? tr("New note") : title;
    m_tabs->setTabText(index, text.replace('&', "&&"));
    m_tabs->setTabToolTip(index, note->path.isEmpty() ? QString() : note->path);
    m_tabs->setModified(index, note->modified);
    if (QWidget *button = m_tabs->tabButton(index, QTabBar::RightSide))
        button->update();
}

void MainWindow::showCurrent() {
    Note *note = currentNote();
    if (!note)
        return;
    {
        QSignalBlocker blocker(m_editor);
        m_editor->setDocument(note->doc);
        prepare(note->doc);
        QTextCursor cursor(note->doc);
        cursor.setPosition(qBound(0, note->cursor, qMax(0, note->doc->characterCount() - 1)));
        m_editor->setTextCursor(cursor);
    }
    m_editor->refreshGutter();
    m_editor->ensureCursorVisible();
    m_editor->setFocus();
    updateStatus();
}

void MainWindow::updateStatus() {
    const QTextCursor cursor = m_editor->textCursor();
    if (cursor.hasSelection()) {
        const QString selected = cursor.selectedText();
        static const QRegularExpression space(R"(\s+)");
        const int words = selected.split(space, Qt::SkipEmptyParts).size();
        // Units stay as they are in every language; short, so the tabs keep the room.
        m_status->setText(QStringLiteral("%1 ch · %2 w").arg(selected.size()).arg(words));
    } else {
        m_status->setText(tr("Ln %1, Col %2").arg(cursor.blockNumber() + 1).arg(cursor.positionInBlock() + 1));
    }
}

void MainWindow::newNote() {
    m_store.add();
    rebuildTabs();
}

void MainWindow::closeTab(int index, bool keep) {
    if (index < 0)
        return;
    {
        QSignalBlocker blocker(m_editor);
        m_editor->setDocument(m_blank);
    }
    if (m_store.close(index, keep))
        notify(tr("Note closed. Ctrl+Shift+T brings it back."));
    rebuildTabs();
}

void MainWindow::restoreNote() {
    if (!m_store.restore()) {
        notify(tr("Nothing to restore."));
        return;
    }
    rebuildTabs();
}

void MainWindow::cycle(int step) {
    const int count = m_tabs->count();
    if (count > 1)
        m_tabs->setCurrentIndex((m_tabs->currentIndex() + step + count) % count);
}

void MainWindow::save() {
    Note *note = currentNote();
    if (!note)
        return;
    if (note->path.isEmpty())
        saveAs();
    else
        persist(note, note->path);
}

void MainWindow::saveAs() {
    Note *note = currentNote();
    if (!note || m_pending.active)
        return;
    QDir().mkpath(notesFolder());
    const bool linked = !note->path.isEmpty();
    m_pending = {true, FilePicker::Save, note->id};
    m_picker.pick(FilePicker::Save, tr("Save note"), linked ? QFileInfo(note->path).absolutePath() : notesFolder(),
                  linked ? QFileInfo(note->path).fileName() : Store::fileNameFor(note));
}

void MainWindow::openDialog() {
    if (m_pending.active)
        return;
    QDir().mkpath(notesFolder());
    m_pending = {true, FilePicker::Open, {}};
    m_picker.pick(FilePicker::Open, tr("Open note"), notesFolder(), {});
}

void MainWindow::onPicked(const QString &chosen) {
    const Pending pending = m_pending;
    m_pending.active = false;
    if (!pending.active)
        return;
    if (pending.mode == FilePicker::Open) {
        openPaths({chosen});
        return;
    }
    // The note may have been closed while the dialog was open.
    for (Note *note : m_store.notes()) {
        if (note->id == pending.noteId) {
            QString path = chosen;
            if (QFileInfo(path).suffix().isEmpty())
                path += ".txt";
            persist(note, path);
            return;
        }
    }
}

void MainWindow::persist(Note *note, const QString &path) {
    QString error;
    if (m_store.save(note, path, &error))
        notify(tr("Saved %1").arg(QFileInfo(path).fileName()));
    else
        notify(tr("Could not save %1: %2").arg(QFileInfo(path).fileName(), error), true);
}

void MainWindow::openPaths(const QStringList &paths) {
    for (const QString &path : paths) {
        QString error;
        if (!m_store.open(QFileInfo(path).absoluteFilePath(), &error))
            notify(tr("Could not open %1: %2").arg(QFileInfo(path).fileName(), error), true);
    }
    rebuildTabs();
}

void MainWindow::notify(const QString &text, bool error) {
    m_notice->setProperty("error", error);
    m_notice->style()->unpolish(m_notice);
    m_notice->style()->polish(m_notice);
    m_notice->setText(text);
    m_notice->adjustSize();
    placeOverlays();
    m_notice->show();
    m_notice->raise();
    m_noticeTimer.start(error ? 7000 : 3000);
}

void MainWindow::toggleHelp() {
    m_help->setVisible(!m_help->isVisible());
    placeOverlays();
    m_help->raise();
}

void MainWindow::placeOverlays() {
    m_help->adjustSize();
    m_help->move((width() - m_help->width()) / 2, (height() - m_help->height()) / 2);
    m_find->move(m_editor->x() + m_editor->width() - m_find->width() - 24, m_editor->y() + 10);
    m_notice->move((width() - m_notice->width()) / 2, height() - m_notice->height() - 20);
}

void MainWindow::buildHelp() {
    const QList<QPair<QString, QString>> rows{
        {"Ctrl+N", tr("New note")},
        {"Ctrl+W", tr("Close note")},
        {"Ctrl+Shift+W", tr("Close and delete for good")},
        {"Ctrl+Shift+T", tr("Reopen closed note")},
        {"Ctrl+S", tr("Save")},
        {"Ctrl+Shift+S", tr("Save as…")},
        {"Ctrl+O", tr("Open…")},
        {"Ctrl+Tab", tr("Next note")},
        {"Ctrl+Shift+Tab", tr("Previous note")},
        {"Alt+1…9", tr("Go to note")},
        {"Ctrl+ + / − / 0", tr("Zoom in / out / reset")},
        {"Ctrl+Shift+M", tr("Toggle monospace / proportional font")},
        {"Ctrl+F", tr("Find (Enter / Shift+Enter, F3, Esc)")},
        {"F1", tr("This help")},
    };
    QString html = "<table cellspacing='0' cellpadding='4'>";
    for (const auto &row : rows)
        html += QString("<tr><td style='padding-right:28px'><b>%1</b></td><td>%2</td></tr>")
                    .arg(row.first.toHtmlEscaped(), row.second.toHtmlEscaped());
    m_helpText->setText(html + "</table>");
    placeOverlays();
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
    if (watched == m_find && event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent *>(event);
        if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && (key->modifiers() & Qt::ShiftModifier)) {
            findNext(true);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void MainWindow::changeEvent(QEvent *event) {
    // Rounding can change with a config reload, so look again on focus.
    if (event->type() == QEvent::ActivationChange && isActiveWindow())
        m_theme.refreshRounding();
    if (event->type() == QEvent::ApplicationFontChange && m_store.proportional())
        applyTheme();
    QWidget::changeEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    placeOverlays();
}

void MainWindow::closeEvent(QCloseEvent *event) {
    // Nothing is lost on quit: drafts are already on disk, this only makes
    // the last keystrokes and the cursor position durable.
    m_store.flush();
    event->accept();
}
