#pragma once

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QTextDocument>
#include <QTimer>

// One tab. A note that was never saved lives only in the state directory; a
// saved one is linked to a .txt file and keeps its edits as a draft until the
// user saves again.
struct Note {
    QString id;
    QString path;       // linked .txt file, empty while never saved
    QString savedText;  // what the linked file held when last read or written
    QTextDocument *doc = nullptr;
    int cursor = 0;
    bool dirty = false;     // the draft file is out of date
    bool modified = false;  // linked, and the text differs from the file

    QString title() const;
};

// Everything the user types is kept on disk within a moment, and a closed tab
// goes to a trash instead of disappearing, so quitting or closing never
// destroys anything.
class Store : public QObject {
    Q_OBJECT

public:
    explicit Store(const QString &stateDirectory = {}, QObject *parent = nullptr);
    ~Store() override;

    const QList<Note *> &notes() const { return m_notes; }
    int current() const { return m_current; }
    void setCurrent(int index);
    int zoom() const { return m_zoom; }
    void setZoom(int zoom);
    bool proportional() const { return m_proportional; }
    void setProportional(bool on);
    int trashCount() const { return m_trash.size(); }

    Note *add(const QString &text = {}, int index = -1);
    // Returns the tab already showing `path`, or a new one linked to it.
    Note *open(const QString &path, QString *error);
    bool save(Note *note, const QString &path, QString *error);
    // True when the note's text went to the trash (empty unsaved notes don't).
    // `keep` false drops the text for good instead of trashing it.
    bool close(int index, bool keep = true);
    Note *restore();
    void move(int from, int to);
    void flush();

    static QString titleOf(const QTextDocument *doc);
    static QString fileNameFor(const Note *note);

signals:
    void noteChanged(Note *note);

private:
    struct Trashed {
        QString id, title, path;
        int cursor = 0, index = 0;
        qint64 closed = 0;
    };

    void load();
    void recoverDrafts();
    Note *makeNote(const QString &id, const QString &text, const QString &path, int cursor);
    void textChanged(Note *note);
    void refreshModified(Note *note);
    void touchSession();
    QString draftPath(const QString &id) const { return m_directory + "/drafts/" + id + ".txt"; }
    QString trashPath(const QString &id) const { return m_directory + "/trash/" + id + ".txt"; }
    static bool writeAtomically(const QString &path, const QByteArray &data, QString *error = nullptr);
    static bool readText(const QString &path, QString *text, QString *error);

    QString m_directory;
    QList<Note *> m_notes;
    QList<Trashed> m_trash;
    int m_current = 0;
    int m_zoom = 0;
    bool m_proportional = false;
    bool m_sessionDirty = false;
    QTimer m_timer;
};
