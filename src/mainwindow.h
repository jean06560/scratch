#pragma once

#include <QLabel>
#include <QLineEdit>
#include <QTimer>
#include <QWidget>

#include "editor.h"
#include "filepicker.h"
#include "store.h"
#include "tabbar.h"
#include "theme.h"

// The whole app: a tab bar over one editor that swaps documents.
class MainWindow : public QWidget {
    Q_OBJECT

public:
    MainWindow(Store &store, Theme &theme, FilePicker &picker, QWidget *parent = nullptr);

    void openPaths(const QStringList &paths);
protected:
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void applyTheme();
    void applyFont();
    QString uiFamily() const;
    void toggleFont();
    void prepare(QTextDocument *doc);
    void rebuildTabs();
    void refreshTab(int index);
    void showCurrent();
    void newNote();
    void closeTab(int index, bool keep = true);
    void updateStatus();
    void buildHelp();
    void restoreNote();
    void cycle(int step);
    void zoom(int steps);
    void save();
    void saveAs();
    void openDialog();
    void persist(Note *note, const QString &path);
    void onPicked(const QString &path);
    void notify(const QString &text, bool error = false);
    void toggleHelp();
    void openFind();
    void closeFind();
    void findNext(bool backward = false, bool fromStart = false);
    void placeOverlays();
    QString notesFolder() const;
    Note *currentNote() const;

    Store &m_store;
    Theme &m_theme;
    FilePicker &m_picker;
    TabBar *m_tabs;
    Editor *m_editor;
    QTextDocument *m_blank;
    QLabel *m_status;
    QLabel *m_notice;
    QLineEdit *m_find;
    QFrame *m_help;
    QLabel *m_helpText;
    QTimer m_noticeTimer;
    bool m_rebuilding = false;

    struct Pending {
        bool active = false;
        FilePicker::Mode mode = FilePicker::Open;
        QString noteId;
    } m_pending;
};
